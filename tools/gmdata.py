"""Reader for GameMaker data.win files (bytecode 17, GMS 2.3 .. 2022.x)."""
import struct


class Data:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.d = f.read()
        self.chunks = {}
        p = 8
        while p < len(self.d):
            n = self.d[p:p + 4].decode('latin1')
            s = self.u32(p + 4)
            self.chunks[n] = (p + 8, s)
            p += 8 + s

    def u8(self, o): return self.d[o]
    def u16(self, o): return struct.unpack_from('<H', self.d, o)[0]
    def i16(self, o): return struct.unpack_from('<h', self.d, o)[0]
    def u32(self, o): return struct.unpack_from('<I', self.d, o)[0]
    def i32(self, o): return struct.unpack_from('<i', self.d, o)[0]
    def f32(self, o): return struct.unpack_from('<f', self.d, o)[0]

    def s(self, o):
        if not o:
            return None
        return self.d[o:o + self.u32(o - 4)].decode('utf8', 'replace')

    def plist(self, o):
        n = self.u32(o)
        return list(struct.unpack_from('<%dI' % n, self.d, o + 4))

    # ---- strings
    def strings(self):
        o, _ = self.chunks['STRG']
        out = []
        for p in self.plist(o):
            out.append(self.d[p + 4:p + 4 + self.u32(p)])
        return out

    # ---- texture page items
    def tpag(self):
        o, _ = self.chunks['TPAG']
        self.tpag_index = {}
        out = []
        for i, p in enumerate(self.plist(o)):
            self.tpag_index[p] = i
            out.append(struct.unpack_from('<11H', self.d, p))
        return out

    # ---- sprites
    def sprites(self):
        o, _ = self.chunks['SPRT']
        out = []
        for p in self.plist(o):
            if not p:
                out.append(None)
                continue
            f = struct.unpack_from('<IIIiiiiIIIIIii', self.d, p)
            sp = dict(name=self.s(f[0]), w=f[1], h=f[2], ml=f[3], mr=f[4], mb=f[5], mt=f[6],
                      bboxmode=f[10], sepmasks=f[11], ox=f[12], oy=f[13], frames=[], masks=[],
                      speed=1.0, speedtype=1, type=0, nineslice=None, seq=0)
            q = p + 56
            if self.i32(q) == -1:
                ver = self.u32(q + 4)
                sp['type'] = self.u32(q + 8)
                sp['speed'] = self.f32(q + 12)
                sp['speedtype'] = self.u32(q + 16)
                q += 20
                if ver >= 2:
                    sp['seq'] = self.u32(q)
                    q += 4
                if ver >= 3:
                    ns = self.u32(q)
                    q += 4
                    if ns:
                        sp['nineslice'] = struct.unpack_from('<4iI5i', self.d, ns)
            if sp['type'] == 0:
                sp['frames'] = [self.tpag_index[x] for x in self.plist(q)]
                q += 4 + 4 * len(sp['frames'])
                n = self.u32(q)
                q += 4
                sz = ((sp['w'] + 7) // 8) * sp['h']
                for _ in range(n):
                    sp['masks'].append(self.d[q:q + sz])
                    q += sz
            out.append(sp)
        return out

    # ---- code
    def code(self):
        o, _ = self.chunks['CODE']
        out = []
        for p in self.plist(o):
            name, ln, nl, na, rel, off = struct.unpack_from('<IIHHiI', self.d, p)
            out.append(dict(name=self.s(name), len=ln, locals=nl, args=na & 0x7fff,
                            start=p + 12 + rel, off=off))
        return out

    def variables(self):
        o, s = self.chunks['VARI']
        out = []
        for q in range(o + 12, o + s - 19, 20):
            nm, it, vid, occ, first = struct.unpack_from('<IiiiI', self.d, q)
            out.append(dict(name=self.s(nm), inst=it, id=vid, occ=occ, first=first))
        return out

    def functions(self):
        o, _ = self.chunks['FUNC']
        out = []
        for i in range(self.u32(o)):
            nm, occ, first = struct.unpack_from('<IiI', self.d, o + 4 + 12 * i)
            out.append(dict(name=self.s(nm), occ=occ, first=first))
        return out

    def scripts(self):
        o, _ = self.chunks['SCPT']
        return [(self.s(self.u32(p)), self.i32(p + 4)) for p in self.plist(o)]

    def globs(self):
        o, _ = self.chunks['GLOB']
        return self.plist(o)

    # ---- objects
    def objects(self):
        o, _ = self.chunks['OBJT']
        ps = self.plist(o)
        # 'managed' field exists since 2022.5: detect through the vertex count / event list shape
        def try_parse(p, managed):
            f = [self.u32(p), self.i32(p + 4), self.u32(p + 8)]
            q = p + 12
            if managed:
                q += 4
            solid, depth, pers, parent, mask = struct.unpack_from('<IiIii', self.d, q)
            q += 20
            phys = struct.unpack_from('<IIIffIffIfII', self.d, q)
            q += 48 + 8 * phys[8]
            if phys[8] > 64:
                return None
            n = self.u32(q)
            if n not in (12, 13, 14, 15):
                return None
            evs = []
            for t, lp in enumerate(self.plist(q)):
                for ep in self.plist(lp):
                    sub = self.u32(ep)
                    acts = self.plist(ep + 4)
                    for a in acts:
                        evs.append((t, sub, self.i32(a + 32)))
            return dict(name=self.s(f[0]), sprite=f[1], visible=f[2], solid=solid, depth=depth,
                        persistent=pers, parent=parent, mask=mask, physics=phys[0], events=evs)
        for managed in (False, True):
            try:
                r = [try_parse(p, managed) for p in ps]
                if all(r):
                    self.managed = managed
                    return r
            except (struct.error, IndexError):
                pass
        raise ValueError('OBJT layout not recognised')
