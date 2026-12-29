"""Windows front end for the converters: pick the game folder and the memory stick, press Convert."""
import importlib.util
import os
import queue
import re
import shutil
import subprocess
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, scrolledtext, ttk

TOOLS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TOOLS)
WORK = os.path.join(ROOT, 'work')
PYTHON = sys.executable.replace('pythonw.exe', 'python.exe')
NOWINDOW = getattr(subprocess, 'CREATE_NO_WINDOW', 0)
RELABEL = (('A BUTTON', 'X BUTTON'), ('BOTÓN A', 'BOTÓN X'), ('BOTÃO A', 'BOTÃO X'), ('Aボタン', 'Xボタン'))


def find_ffmpeg():
    exe = shutil.which('ffmpeg')
    if exe:
        return exe
    for p in (os.path.join(ROOT, 'ffmpeg.exe'), os.path.join(TOOLS, 'bin', 'ffmpeg.exe')):
        if os.path.exists(p):
            return p
    try:
        import imageio_ffmpeg
        return imageio_ffmpeg.get_ffmpeg_exe()
    except Exception:
        return ''


def run(cmd, log, env):
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, cwd=ROOT,
                         creationflags=NOWINDOW, text=True, encoding='utf-8', errors='replace')
    for line in p.stdout:
        log(line.rstrip())
    if p.wait():
        raise RuntimeError('%s failed (exit code %d), see the log' % (os.path.basename(cmd[1]), p.returncode))


def black_background(b):
    """Line 6 of the game's settings is the side artwork; 13 is its "None" (black) choice."""
    lines = b.split(b'\n')
    if len(lines) > 5:
        lines[5] = b'13'
    return b'\n'.join(lines)


def copy_text(game, dst):
    """The game's text files, with the on-screen button names changed to the PSP's."""
    n = 0
    for sub in ('', 'BR', 'SP'):
        src = os.path.join(game, sub)
        if not os.path.isdir(src):
            continue
        out = os.path.join(dst, 'TEXT', sub)
        os.makedirs(out, exist_ok=True)
        for name in os.listdir(src):
            if name.lower().endswith('.csv'):
                with open(os.path.join(src, name), 'rb') as f:
                    b = f.read()
                text = b.decode('utf-8', 'surrogateescape')
                for a, c in RELABEL:
                    text = re.sub(a + r'(?![A-Za-zÀ-ÿ])', c, text)
                b = text.encode('utf-8', 'surrogateescape').replace(b'\r\n', b'\n')
                if not sub and name == 'UTconfigs.csv':
                    b = black_background(b)
                with open(os.path.join(out, name), 'wb') as f:
                    f.write(b)
                n += 1
    return n


def convert(game, card, eboot, ffmpeg, log, step):
    sys.path.insert(0, TOOLS)
    from gmdata import Data
    data = os.path.join(game, 'data.win')
    dst = os.path.join(card, 'PSP', 'GAME', 'FAITH')
    os.makedirs(dst, exist_ok=True)
    os.makedirs(WORK, exist_ok=True)
    # the caches are only valid for the data.win they were made from
    stamp = '%s %d %d' % (os.path.abspath(data), os.path.getsize(data), int(os.path.getmtime(data)))
    mark = os.path.join(WORK, 'source.txt')
    old = open(mark, encoding='utf-8').read() if os.path.exists(mark) else ''
    if old != stamp:
        for d in ('gfx', 'snd'):
            shutil.rmtree(os.path.join(WORK, d), ignore_errors=True)
        with open(mark, 'w', encoding='utf-8') as f:
            f.write(stamp)
    g = Data(data)
    pages = len(g.plist(g.chunks['TXTR'][0]))
    del g
    env = dict(os.environ, FFMPEG=ffmpeg, PYTHONIOENCODING='utf-8', PYTHONUNBUFFERED='1')

    def tool(name, *args):
        run([PYTHON, os.path.join(TOOLS, name)] + list(args), log, env)

    step('Converting game data')
    tool('conv_game.py', data, os.path.join(dst, 'GAME.BIN'), os.path.join(WORK, 'gen_ops.h'))
    step('Converting graphics (a few minutes)')
    tool('conv_gfx.py', data, dst, '0', str(pages))
    tool('conv_gfx.py', data, dst, 'merge')
    step('Converting sound (the longest step)')
    tool('conv_snd.py', game, dst, '0', '100000')
    tool('conv_snd.py', game, dst, 'merge')
    step('Copying text and the program')
    log('%d text files' % copy_text(game, dst))
    shutil.copy(eboot, os.path.join(dst, 'EBOOT.PBP'))
    step('Done')
    return dst


class App:
    def __init__(self, root):
        self.root, self.q, self.busy, self.steps = root, queue.Queue(), False, 0
        root.title('FAITH PSP Converter')
        root.minsize(640, 460)
        f = ttk.Frame(root, padding=12)
        f.pack(fill='both', expand=True)
        f.columnconfigure(1, weight=1)
        eboot = os.path.join(ROOT, 'EBOOT.PBP')
        if not os.path.exists(eboot):
            eboot = os.path.join(WORK, 'psp', 'EBOOT.PBP')
        rows = (('Game folder (with data.win)', 'game', '', 'dir'),
                ('PSP memory stick or output folder', 'card', '', 'dir'),
                ('ffmpeg.exe', 'ffmpeg', find_ffmpeg(), 'file'),
                ('EBOOT.PBP', 'eboot', eboot if os.path.exists(eboot) else '', 'file'))
        self.v = {}
        for r, (label, key, value, kind) in enumerate(rows):
            self.v[key] = tk.StringVar(value=value)
            ttk.Label(f, text=label).grid(row=r, column=0, sticky='w', pady=3)
            ttk.Entry(f, textvariable=self.v[key]).grid(row=r, column=1, sticky='ew', padx=6)
            ttk.Button(f, text='Browse...', command=lambda k=key, t=kind: self.browse(k, t)).grid(row=r, column=2)
        self.status = tk.StringVar(value='Choose your folders, then press Convert.')
        self.button = ttk.Button(f, text='Convert', command=self.start)
        self.button.grid(row=4, column=0, sticky='w', pady=(10, 4))
        ttk.Label(f, textvariable=self.status).grid(row=4, column=1, columnspan=2, sticky='w', pady=(10, 4))
        self.bar = ttk.Progressbar(f, maximum=5)
        self.bar.grid(row=5, column=0, columnspan=3, sticky='ew')
        self.text = scrolledtext.ScrolledText(f, height=14, state='disabled', font=('Consolas', 9))
        self.text.grid(row=6, column=0, columnspan=3, sticky='nsew', pady=8)
        f.rowconfigure(6, weight=1)
        root.protocol('WM_DELETE_WINDOW', self.close)
        self.poll()

    def browse(self, key, kind):
        p = filedialog.askdirectory() if kind == 'dir' else filedialog.askopenfilename()
        if p:
            self.v[key].set(os.path.normpath(p))

    def problem(self, a):
        missing = [m for m, mod in (('numpy', 'numpy'), ('Pillow', 'PIL')) if not importlib.util.find_spec(mod)]
        if missing:
            return 'Python packages missing. Run:\n\npip install ' + ' '.join(missing)
        if not os.path.isfile(os.path.join(a['game'], 'data.win')):
            return 'The game folder has no data.win.'
        if not os.path.isdir(a['card']):
            return 'Choose the memory stick or an output folder.'
        if not os.path.isfile(a['ffmpeg']):
            return 'ffmpeg.exe not found. Get it from https://ffmpeg.org/download.html and select it.'
        if not os.path.isfile(a['eboot']):
            return 'EBOOT.PBP not found. Download it from the release page and select it.'
        if shutil.disk_usage(a['card']).free < 320 << 20:
            return 'Less than 320 MB free at the output.'
        return None

    def start(self):
        a = {k: v.get().strip().strip('"') for k, v in self.v.items()}
        bad = self.problem(a)
        if bad:
            messagebox.showerror('Cannot convert yet', bad)
            return
        self.busy, self.steps = True, 0
        self.button['state'] = 'disabled'
        self.bar['value'] = 0

        def work():
            try:
                dst = convert(a['game'], a['card'], a['eboot'], a['ffmpeg'],
                              lambda s: self.q.put(('log', s)), lambda s: self.q.put(('step', s)))
                self.q.put(('done', dst))
            except Exception as e:
                self.q.put(('error', str(e)))
        threading.Thread(target=work, daemon=True).start()

    def write(self, s):
        self.text['state'] = 'normal'
        self.text.insert('end', s + '\n')
        self.text.see('end')
        self.text['state'] = 'disabled'

    def poll(self):
        while not self.q.empty():
            kind, s = self.q.get()
            if kind == 'log':
                self.write(s)
            elif kind == 'step':
                self.status.set(s)
                self.write('== ' + s)
                self.bar['value'] = 5 if s == 'Done' else self.steps
                self.steps += 1
            else:
                self.busy = False
                self.button['state'] = 'normal'
                if kind == 'done':
                    messagebox.showinfo('Finished', 'The game is ready in\n' + s + '\n\nEject the memory stick safely.')
                else:
                    self.status.set('Failed')
                    self.write(s)
                    messagebox.showerror('Conversion failed', s)
        self.root.after(100, self.poll)

    def close(self):
        if not self.busy or messagebox.askyesno('Quit', 'A conversion is running. Quit anyway?'):
            self.root.destroy()


def main():
    if len(sys.argv) == 6 and sys.argv[1] == '--cli':      # game card eboot ffmpeg, no window
        convert(*sys.argv[2:6], log=lambda s: print(s, flush=True), step=lambda s: print('==', s, flush=True))
        return
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == '__main__':
    main()
