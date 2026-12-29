"""Texture pages -> GFX.PAK (one deflated, swizzled, paletted GE texture per sprite frame) + FONT.BIN.

usage: conv_gfx.py data.win outdir [first last]   convert pages first..last-1 into work/gfx (resumable)
       conv_gfx.py data.win outdir merge          write GFX.PAK and FONT.BIN
"""
import multiprocessing
import os
import pickle
import struct
import sys
import zlib
import numpy as np
from PIL import Image
from gmdata import Data
from pages import page, WORK

S = 272 / 1080.0
CACHE = os.path.join(WORK, 'gfx')


def swizzle(a):
    """a: (h, bytes) uint8, bytes % 16 == 0, h % 8 == 0"""
    h, wb = a.shape
    return a.reshape(h // 8, 8, wb // 16, 16).transpose(0, 2, 1, 3).tobytes()


def pack_tex(rgba):
    """rgba (h,w,4) uint8 -> dict(fmt, w, h, bw, bh, data)"""
    h, w = rgba.shape[:2]
    a = rgba.copy()
    a[a[:, :, 3] == 0] = 0
    px = a.reshape(-1, 4).copy().view('<u4').ravel()
    pal, idx = np.unique(px, return_inverse=True)
    if len(pal) > 256:
        im = Image.fromarray(a, 'RGBA').quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
        q = np.array(im.convert('RGBA'))
        q[q[:, :, 3] == 0] = 0
        pal, idx = np.unique(q.reshape(-1, 4).copy().view('<u4').ravel(), return_inverse=True)
    idx = idx.reshape(h, w).astype(np.uint8)
    t4 = len(pal) <= 16
    al = 32 if t4 else 16
    bw, bh = (w + al - 1) // al * al, (h + 7) // 8 * 8
    full = np.zeros((bh, bw), np.uint8)
    full[:h, :w] = idx
    full[:h, w:] = idx[:, -1:]          # repeat the edge so bilinear filtering does not bleed
    full[h:] = full[h - 1]
    if t4:
        full = full[:, 0::2] | full[:, 1::2] << 4
    p = np.zeros(16 if t4 else 256, '<u4')
    p[:len(pal)] = pal
    raw = p.tobytes() + swizzle(full)
    return dict(fmt=0 if t4 else 1, w=w, h=h, bw=bw, bh=bh, raw=len(raw), data=zlib.compress(raw, 9)[2:-4])


def premul_resize(im, size, box=None):
    return np.array(im.convert('RGBa').resize(size, Image.BOX, box=box).convert('RGBA'))


def native(a, k, ox, oy):
    """a is pixel art enlarged k times (grid starts at the sprite's 0,0): return the original pixels or None"""
    h, w = a.shape[:2]
    x0, y0 = int(np.floor(ox / k + 1e-6)), int(np.floor(oy / k + 1e-6))
    x1, y1 = int(np.ceil((ox + w) / k - 1e-6)), int(np.ceil((oy + h) / k - 1e-6))
    cx = np.clip(((np.arange(x0, x1) + .5) * k - ox).astype(int), 0, w - 1)
    cy = np.clip(((np.arange(y0, y1) + .5) * k - oy).astype(int), 0, h - 1)
    s = a[cy][:, cx]
    ix = np.clip(((np.arange(w) + ox + .5) / k).astype(int) - x0, 0, len(cx) - 1)
    iy = np.clip(((np.arange(h) + oy + .5) / k).astype(int) - y0, 0, len(cy) - 1)
    r = s[iy][:, ix]
    q = a.astype(int)
    bad = (np.abs(r.astype(int) - q).max(axis=2) > 24).sum()
    # measured against the outlines, not the area: a small drawing on a large plain sheet is no pixel art of this grid
    edge = (np.abs(q[1:] - q[:-1]).max(axis=2) > 24).sum() + (np.abs(q[:, 1:] - q[:, :-1]).max(axis=2) > 24).sum()
    return (s, x0 * k, y0 * k) if bad < 0.012 * h * w and bad <= 0.05 * edge else None


def convert(img, t):
    """t: texture page item. returns the packed texture with its placement in sprite units"""
    sx, sy, sw, sh, tx, ty, tw, th, bw, bh, _ = t
    im = img.crop((sx, sy, sx + max(sw, 1), sy + max(sh, 1)))
    a = np.array(im)
    a[a[:, :, 3] == 0] = 0
    how = 'raw'
    ux, uy = tw / max(sw, 1), th / max(sh, 1)       # sprite units per page pixel (pages may be scaled down)
    x, y = float(tx), float(ty)
    if max(sw, sh) > 300:
        for k in (6.75, 6, 5, 4, 3, 2):
            r = native(a, k, tx, ty)
            if r and max(r[0].shape[:2]) <= 512:
                a, x, y = r[0], r[1], r[2]
                ux = uy = k
                how = 'native%g' % k
                break
        else:
            f = S if bw >= 900 or bh >= 700 else 0.5
            if max(sw, sh) > 512 or f == S:
                nw, nh = max(1, int(np.ceil(sw * f))), max(1, int(np.ceil(sh * f)))
                nw, nh = min(nw, 512), min(nh, 512)
                a = premul_resize(im, (nw, nh))
                ux, uy = tw / nw, th / nh
                how = 'scaled'
    e = pack_tex(a)
    e.update(x=x, y=y, ux=ux, uy=uy, how=how)
    return e


G = None


def init(path):
    global G
    G = Data(path)
    G.items = G.tpag()
    G.used = sorted({f for s in G.sprites() for f in s['frames']})


def job(pg):
    out = os.path.join(CACHE, '%03d.pkl' % pg)
    if os.path.exists(out):
        return pg, 0
    items = [i for i in G.used if G.items[i][10] == pg]
    res = {}
    if items:
        img = page(G, pg)
        for i in items:
            res[i] = convert(img, G.items[i])
    with open(out + '.tmp', 'wb') as f:
        pickle.dump(res, f)
    os.replace(out + '.tmp', out)
    return pg, len(res)


def fonts(g, outdir):
    """every glyph is resampled once to its size on the PSP screen, so text is drawn 1:1"""
    d, tex, blob, heads = g.d, [], b'', []
    for p in g.plist(g.chunks['FONT'][0]):
        t = g.items[g.tpag_index[g.u32(p + 28)]]
        img = page(g, t[10]).crop((t[0], t[1], t[0] + t[2], t[1] + t[3]))
        gl = [struct.unpack_from('<HHHHHhh', d, q) for q in g.plist(p + 52)]
        gl.sort()
        size = 512 if len(gl) > 300 else 256
        pages = [np.zeros((size, size), np.uint8)]
        x = y = rowh = 0
        rows, first = b'', len(tex)
        for ch, gx, gy, gw, gh, sh, of in gl:
            nw, nh = max(1, int(np.ceil(gw * S))), max(1, int(np.ceil(gh * S)))
            if x + nw + 1 > size:
                x, y, rowh = 0, y + rowh + 1, 0
            if y + nh > size:
                pages.append(np.zeros((size, size), np.uint8))
                x = y = rowh = 0
            if gw and gh:
                al = img.crop((gx, gy, gx + gw, gy + gh)).getchannel('A')
                pad = Image.new('L', (int(np.ceil(nw / S)) + 1, int(np.ceil(nh / S)) + 1))
                pad.paste(al, (0, 0))
                c = np.array(pad.resize((nw, nh), Image.BOX, box=(0, 0, nw / S, nh / S)))
                pages[-1][y:y + nh, x:x + nw] = np.clip(c.astype(float) * 1.35, 0, 255)
            rows += struct.pack('<HHHBBhhHH', ch, x, y, nw, nh, sh, of, len(pages) - 1, 0)
            x += nw + 1
            rowh = max(rowh, nh)
        for a in pages:
            rgba = np.full((size, size, 4), 255, np.uint8)
            rgba[:, :, 3] = np.round(a / 17.0).astype(np.uint8) * 17
            h = max(1, int(np.nonzero(a.any(axis=1))[0].max()) + 1)
            e = pack_tex(rgba[:h])
            e.update(x=0., y=0., ux=1., uy=1., how='font')
            tex.append(e)
        heads.append((max(v[4] for v in gl), len(gl), len(blob), first))
        blob += rows
        print('font', g.s(g.u32(p)), len(gl), 'glyphs', len(pages), 'pages')
    with open(os.path.join(outdir, 'FONT.BIN'), 'wb') as f:
        f.write(b'FNT1' + struct.pack('<I', len(heads)))
        for hh, n, o, first in heads:
            f.write(struct.pack('<IIII', hh, n, o + 8 + 16 * len(heads), first))
        f.write(blob)
    return tex


def merge(path, outdir):
    init(path)
    g = G
    e = {}
    for n in range(len(g.plist(g.chunks['TXTR'][0]))):
        with open(os.path.join(CACHE, '%03d.pkl' % n), 'rb') as f:
            e.update(pickle.load(f))
    frames = [f for s in g.sprites() for f in s['frames']]
    ft = fonts(g, outdir)
    total = len(frames) + len(ft)
    off = 16 + 40 * total
    tab, body, place, how = b'', [], {}, {}

    def emit(key, t):
        nonlocal tab, off
        if key not in place:
            place[key] = off
            body.append(t['data'])
            off += len(t['data'])
            how[t['how']] = how.get(t['how'], 0) + 1
        tab += struct.pack('<IIIHHHHI4f', place[key], len(t['data']), t['raw'], t['w'], t['h'], t['bw'], t['bh'], t['fmt'],
                           t['x'], t['y'], t['ux'], t['uy'])
    for f in frames:
        emit(f, e[f])
    for i, t in enumerate(ft):
        emit(-1 - i, t)
    with open(os.path.join(outdir, 'GFX.PAK'), 'wb') as f:
        f.write(b'GFX1' + struct.pack('<III', total, len(frames), 0) + tab)
        for b in body:
            f.write(b)
    big = sorted(((t['raw'], i) for i, t in e.items()), reverse=True)[:3]
    print('GFX.PAK', off, 'bytes', total, 'frames', how, 'T8', sum(t['fmt'] for t in e.values()), 'largest', big)


if __name__ == '__main__':
    src, outdir = sys.argv[1:3]
    os.makedirs(CACHE, exist_ok=True)
    if sys.argv[3] == 'merge':
        merge(src, outdir)
    else:
        a, b = int(sys.argv[3]), int(sys.argv[4])
        with multiprocessing.Pool(5, init, (src,)) as p:
            for pg, n in p.imap_unordered(job, range(a, b)):
                print(pg, n, flush=True)
