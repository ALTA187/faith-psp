"""SOND/AUDO + audiogroup*.dat -> SND.PAK (IMA ADPCM blocks, streamed by the runtime).

Every sound: mono or stereo, at most 32000 Hz for stereo music and 22050 Hz for the rest.
Block = 256 bytes per channel: s16 predictor, u8 index, u8 0, then 252 bytes = 504 samples.
Stereo blocks are the two mono blocks one after the other.
usage: conv_snd.py gamedir outdir first last | conv_snd.py gamedir outdir merge
"""
import multiprocessing
import os
import pickle
import struct
import subprocess
import sys
from gmdata import Data
from pages import WORK, DISTRO

CACHE = os.path.join(WORK, 'snd')
FFMPEG = os.environ.get('FFMPEG', 'ffmpeg')
ENC = '/mnt/' + WORK[0].lower() + WORK[2:].replace('\\', '/') + '/imaenc'


def audo(g):
    o, _ = g.chunks['AUDO']
    return [(p + 4, g.u32(p)) for p in g.plist(o)]


def sounds(g):
    r = []
    for p in g.plist(g.chunks['SOND'][0]):
        n, fl, ty, fi, ef, vol, pit, gr, aid = struct.unpack_from('<IIIIIffii', g.d, p)
        r.append((g.s(n), vol, pit, gr, aid))
    return r


def init(gamedir):
    global G, L, GR
    G = Data(gamedir + '/data.win')
    L = sounds(G)
    GR = {0: (G, audo(G))}


def blob(gamedir, gr, aid):
    if gr not in GR:
        g = Data(gamedir + '/audiogroup%d.dat' % gr)
        GR[gr] = (g, audo(g))
    g, t = GR[gr]
    o, n = t[aid]
    return g.d[o:o + n]


def job(a):
    gamedir, i = a
    out = os.path.join(CACHE, '%04d.pkl' % i)
    if os.path.exists(out):
        return i
    name, vol, pit, gr, aid = L[i]
    r = dict(n=0, ch=1, rate=22050, data=b'')
    if aid >= 0:
        b = blob(gamedir, gr, aid)
        if b[:4] == b'OggS':
            ch, sr = b[39], struct.unpack_from('<I', b, 40)[0]
        else:
            ch, sr = struct.unpack_from('<HI', b, 22)
        ch = min(ch, 2)
        rate = min(sr, 32000 if ch == 2 else 22050)
        pcm = subprocess.run([FFMPEG, '-v', 'error', '-i', '-', '-f', 's16le', '-ac', str(ch), '-ar', str(rate), '-'],
                             input=b, stdout=subprocess.PIPE, check=True).stdout
        n = len(pcm) // (2 * ch)
        r = dict(n=n, ch=ch, rate=rate, data=pcm[:n * 2 * ch])
    with open(out + '.tmp', 'wb') as f:
        pickle.dump(r, f)
    os.replace(out + '.tmp', out)
    return i


def encode(batch):
    """PCM -> ADPCM for many sounds with one process"""
    items = []
    for i in batch:
        out = os.path.join(CACHE, '%04d.ima' % i)
        if not os.path.exists(out):
            with open(os.path.join(CACHE, '%04d.pkl' % i), 'rb') as f:
                items.append((out, pickle.load(f)))
    if not items:
        return 0
    inp = b''.join(struct.pack('<II', r['ch'], r['n']) + r['data'] for _, r in items)
    o = subprocess.run(['wsl.exe', '-d', DISTRO, '--', ENC], input=inp, stdout=subprocess.PIPE, check=True).stdout
    p = 0
    for out, r in items:
        blocks = (r['n'] + 503) // 504 * r['ch'] * 256
        with open(out, 'wb') as f:
            f.write(o[p:p + blocks])
        p += blocks
        # keep only the header of the PCM cache: it is large
        with open(out[:-3] + 'pkl', 'wb') as f:
            pickle.dump(dict(r, data=b''), f)
    assert p == len(o)
    return len(items)


def main():
    gamedir, outdir = sys.argv[1:3]
    os.makedirs(CACHE, exist_ok=True)
    init(gamedir)
    if sys.argv[3] == 'merge':
        off = 16 + 28 * len(L)            # 28 = one table entry below
        tab, body = b'', []
        for i, (name, vol, pit, gr, aid) in enumerate(L):
            with open(os.path.join(CACHE, '%04d.pkl' % i), 'rb') as f:
                r = pickle.load(f)
            with open(os.path.join(CACHE, '%04d.ima' % i), 'rb') as f:
                b = f.read()
            tab += struct.pack('<IIIIHHff', off, len(b), r['n'], r['rate'], r['ch'], gr, vol, pit)
            body.append(b)
            off += len(b)
        with open(os.path.join(outdir, 'SND.PAK'), 'wb') as f:
            f.write(b'SND1' + struct.pack('<III', len(L), 504, 256) + tab)
            for b in body:
                f.write(b)
        print('SND.PAK', off, 'bytes', len(L), 'sounds')
        return
    a, b = int(sys.argv[3]), min(int(sys.argv[4]), len(L))
    with multiprocessing.Pool(6, init, (gamedir,)) as p:
        for k in range(a, b, 90):
            ids = list(range(k, min(k + 90, b)))
            todo = [i for i in ids if not os.path.exists(os.path.join(CACHE, '%04d.ima' % i))]
            p.map(job, [(gamedir, i) for i in todo], chunksize=4)
            p.map(encode, [ids[j::3] for j in range(3)])
            print('done', ids[-1], flush=True)


if __name__ == '__main__':
    main()
