"""data.win -> GAME.BIN : code, objects, rooms, paths, timelines, tables (everything that stays in RAM)."""
import struct
import sys
from gmdata import Data
import gmdis

BI = '''x y xprevious yprevious xstart ystart hspeed vspeed direction speed friction gravity gravity_direction
depth sprite_index image_index image_speed image_xscale image_yscale image_angle image_alpha image_blend image_number
sprite_width sprite_height mask_index visible solid persistent id object_index alarm
bbox_left bbox_right bbox_top bbox_bottom
path_index path_position path_positionprevious path_speed path_scale path_orientation path_endaction
timeline_index timeline_position timeline_speed timeline_running timeline_loop
room room_speed room_width room_height room_persistent instance_count os_type application_surface async_load
view_enabled view_visible view_camera view_xport view_yport view_wport view_hport
current_year current_month current_day current_hour current_minute current_second current_time
fps argument argument_count undefined'''.split()
BID = {n: i for i, n in enumerate(BI)}
OPN = '''PUSHI PUSHF PUSHS PUSHFN PUSHL PUSHG PUSHV PUSHB PUSHARG PUSHX PUSHST PUSHA PUSHAF
POPL POPG POPV POPB POPARG POPX POPST POPA AFGET AFSET
MUL DIV REM MOD ADD SUB AND OR XOR NEG NOT SHL SHR CMP BOOL TOINT
B BT BF PUSHENV POPENV POPENVX CALL CALLS DUP POPZ RET EXIT
CMPI CMPIBF CMPIBT ADDI'''.split()
OP = {n: i for i, n in enumerate(OPN)}
ARITH = {8: 'MUL', 9: 'DIV', 10: 'REM', 11: 'MOD', 12: 'ADD', 13: 'SUB', 14: 'AND', 15: 'OR', 16: 'XOR', 19: 'SHL', 20: 'SHR'}


def w(op, a=0, b=0):
    return OP[op] | (a & 255) << 8 | (b & 0xffff) << 16


class Conv:
    def __init__(self, path):
        g = self.g = Data(path)
        g.tpag()
        self.V, self.F, self.ST = g.variables(), g.functions(), g.strings()
        self.vr, self.fr = gmdis.resolve(g)
        self.code = g.code()
        self.codeidx = {c['name']: i for i, c in enumerate(self.code)}
        self.selfv, self.globv, self.nat, self.usedstr = {}, {}, {}, set()
        self.warn = {}

    def note(self, s):
        self.warn[s] = self.warn.get(s, 0) + 1

    def varclass(self, vi, inst):
        """-> (kind, index)  kind: 0 self custom, 1 builtin, 2 local, 3 global, 4 argument n"""
        v = self.V[vi]
        n = v['name']
        if n.startswith('argument') and n[8:].isdigit():
            return 4, int(n[8:])
        if n in BID and (v['id'] == -6 or v['inst'] == -6 or n == 'argument'):
            return 1, BID[n]
        if v['id'] == -6:
            self.note('unknown builtin var ' + n)
            return 1, BID['undefined']
        if v['inst'] == -7 or n in self.locarr:
            return 2, self.loc.setdefault(n, len(self.loc))
        if v['inst'] == -5 or inst == -5:
            return 3, self.globv.setdefault(n, len(self.globv))
        return 0, self.selfv.setdefault(n, len(self.selfv))

    def func(self, i):
        """-> (is_script, index)"""
        n = self.F[i]['name']
        if n in self.codeidx:
            return True, self.codeidx[n]
        return False, self.nat.setdefault(n, len(self.nat))

    def compile(self, start, end, name):
        self.loc = {}
        ins = list(gmdis.decode(self.g, start, end, self.vr, self.fr))
        # arrays take their scope from the stack; -7 there means a local, which only the names can tell apart here
        self.locarr = set()
        for k, i in enumerate(ins):
            if 'var' in i and i.get('ref') in (0, 0x10, 0x90):
                sc = [int(j['imm']) for j in ins[max(0, k - 10):k] if 'imm' in j and j['imm'] < 0]
                if sc and sc[-1] == -7:
                    self.locarr.add(self.V[i['var']]['name'])
        if self.locarr:
            print('local arrays in %s: %s' % (name, ', '.join(sorted(self.locarr))))
        out, at, fix = [], {}, []
        for k, i in enumerate(ins):
            at[i['a']] = len(out)
            op, t1, t2 = i['op'], i['t1'], i['t2']
            nx = ins[k + 1] if k + 1 < len(ins) else None
            nxop = nx['op'] if nx else None
            if op in (0xc0, 0xc1, 0xc2, 0xc3, 0x84):
                if 'str' in i:
                    self.usedstr.add(i['str'])
                    out.append(w('PUSHS', 0, i['str']))
                elif 'func' in i:
                    s, x = self.func(i['func'])
                    if not s:
                        self.note('push of native function ' + self.F[i['func']]['name'])
                    out.append(w('PUSHFN', 0, x))
                elif 'imm' in i:
                    m = i['imm']
                    if m == int(m) and -32768 <= m <= 32767:
                        out.append(w('PUSHI', 0, int(m)))
                    else:
                        out += [w('PUSHF'), struct.unpack('<I', struct.pack('<f', m))[0]]
                else:
                    self.access(out, i, True)
            elif op == 0x45:
                self.access(out, i, False)
            elif op == 7:
                if t2 == 4 and t1 != 4 or t1 == 4 and t2 != 4 and False:
                    pass
                # conv.<t1>.<t2>: from t1 to t2
                if t2 == 4 and t1 != 4:
                    if nxop not in (0xb7, 0xb8, 18):
                        out.append(w('BOOL'))
                elif t2 == 2 and t1 in (5, 0, 1):
                    if not (nxop == 0xff or (nx and nx.get('ref') in (0, 0x10, 0x90))):
                        out.append(w('TOINT'))
            elif op == 17:
                out.append(w('NEG'))
            elif op in ARITH:
                out.append(w(ARITH[op]))
            elif op == 18:
                if t1 != 4:
                    self.note('bitwise not')
                out.append(w('NOT'))
            elif op == 21:
                out.append(w('CMP', (i['lo'] >> 8) & 255))
            elif op == 0x86:
                key = (t1, i['lo'] & 0xffff)
                n = {(5, 0): 1, (2, 0): 1, (2, 4): 2}.get(key)
                if n is None:
                    self.note('dup form %r' % (key,))
                    n = 1
                out.append(w('DUP', n))
            elif op == 0x9c:
                out.append(w('RET'))
            elif op == 0x9d:
                out.append(w('EXIT'))
            elif op == 0x9e:
                out.append(w('POPZ'))
            elif op in (0xb6, 0xb7, 0xb8, 0xba, 0xbb):
                if 'drop' in i:
                    out.append(w('POPENVX'))
                else:
                    fix.append((len(out), i['to']))
                    out.append(w({0xb6: 'B', 0xb7: 'BT', 0xb8: 'BF', 0xba: 'PUSHENV', 0xbb: 'POPENV'}[op]))
            elif op == 0xd9:
                s, x = self.func(i['func'])
                out.append(w('CALLS' if s else 'CALL', i['lo'], x))
            elif op == 0xff:
                out.append(w({-2: 'AFGET', -3: 'AFSET'}[i['lo']]))
            else:
                raise ValueError('opcode %x in %s' % (op, name))
        at[end] = len(out)
        out.append(w('EXIT'))
        fix = [(p, at[t]) for p, t in fix]
        return self.fuse(out, fix, {t for _, t in fix}), len(self.loc)

    def access(self, out, i, push):
        inst, ref, t1 = i['lo'], i['ref'], i['t1']
        kind, x = self.varclass(i['var'], inst)
        early = 0 if push or t1 != 2 else 0x80   # value above the instance on the stack
        if ref == 0xa0:
            if kind == 4:
                out.append(w('PUSHARG' if push else 'POPARG', 0, x))
            elif kind == 2:
                out.append(w('PUSHL' if push else 'POPL', 0, x))
            elif kind == 3:
                out.append(w('PUSHG' if push else 'POPG', 0, x))
            elif inst in (-1, -6) or (kind == 1 and inst == -5):
                out.append(w(('PUSHB' if push else 'POPB') if kind == 1 else ('PUSHV' if push else 'POPV'), 0, x))
            else:
                out += [w('PUSHX' if push else 'POPX', kind, x), inst & 0xffffffff]
        elif ref == 0x80:
            out.append(w('PUSHST' if push else 'POPST', kind | early, x))
        elif ref == 0:
            out.append(w('PUSHA' if push else 'POPA', kind | early, x))
        elif ref in (0x10, 0x90):
            out.append(w('PUSHAF', kind | (0x40 if ref == 0x90 else 0), x))
        else:
            self.note('ref type %x' % ref)

    def fuse(self, out, fix, targets):
        """constant compare (+ branch) and constant add become one instruction; branch offsets are resolved here.
        Branch word: op | rel24 << 8, relative to the branch word. CMPIBx: the offset is the second word,
        relative to that second word."""
        two = {OP['PUSHF'], OP['PUSHX'], OP['POPX']}
        n, rem, m, p = len(out), {}, [], 0
        fixd = dict(fix)
        newfix = []
        while p < n:
            rem[p] = len(m)
            o = out[p] & 255
            if o == OP['PUSHI'] and p + 1 < n and (p + 1) not in targets:
                q = out[p + 1]
                v = out[p] >> 16
                v = v - 65536 if v & 0x8000 else v
                if q & 255 == OP['CMP']:
                    c = (q >> 8) & 255
                    if (p + 2) not in targets and (out[p + 2] & 255) in (OP['BF'], OP['BT']):
                        m.append(w('CMPIBF' if out[p + 2] & 255 == OP['BF'] else 'CMPIBT', c, v))
                        newfix.append((len(m), fixd[p + 2], True))
                        m.append(0)
                        p += 3
                    else:
                        m.append(w('CMPI', c, v))
                        p += 2
                    continue
                if q & 255 in (OP['ADD'], OP['SUB']) and v != -32768:
                    m.append(w('ADDI', 0, v if q & 255 == OP['ADD'] else -v))
                    p += 2
                    continue
            if p in fixd:
                newfix.append((len(m), fixd[p], False))
                m.append(out[p])
                p += 1
            elif o in two:
                m += out[p:p + 2]
                p += 2
            else:
                m.append(out[p])
                p += 1
        for pos, tgt, full in newfix:
            rel = rem[tgt] - pos
            if full:
                m[pos] = rel & 0xffffffff
            else:
                m[pos] = (m[pos] & 255) | (rel & 0xffffff) << 8
        return m


class Blob:
    def __init__(self):
        self.b = bytearray()

    def add(self, data, align=4):
        while len(self.b) % align:
            self.b.append(0)
        o = len(self.b)
        self.b += data
        return o


def main(src, dst, hdr):
    c = Conv(src)
    g, d = c.g, c.g.d
    st = {}
    B = Blob()
    B.add(b'\0' * 512)
    sect = {}

    def table(name, rows):
        sect[name] = (B.add(b''.join(rows)), len(rows))

    names = Blob()
    names.add(b'\0')

    def nm(s):
        if s is None:
            return 0
        if s not in st:
            st[s] = names.add(s.encode('utf8') + b'\0', 1)
        return st[s]

    # code. A global script file and the function inside it share bytecode: compile each word once.
    # The parent starts with a branch over the function body; the child starts one word later and ends
    # at the parent's first branch target.
    words, rows = [], []
    for e in c.code:
        base = e['start']
        s0, s1 = base + e['off'], base + e['len']
        if e['off'] and g.u32(base) >> 24 == 0xb6:
            o = g.u32(base) & 0x7fffff
            s1 = base + 4 * o
        m, nl = c.compile(s0, s1, e['name'])
        rows.append(struct.pack('<IHHI', len(words), nl, e['args'], nm(e['name'])))
        words += m
    table('CODE', rows)
    sect['WORD'] = (B.add(struct.pack('<%dI' % len(words), *words)), len(words))

    # sprites (frame numbers are assigned here; conv_gfx.py writes the frame table into GFX.PAK)
    rows, fr, moff = [], 0, 0
    spr = g.sprites()
    for s in spr:
        rows.append(struct.pack('<IHHhhhhhhHBBfIIHH', nm(s['name']), s['w'], s['h'], s['ox'], s['oy'], s['ml'], s['mt'],
                                s['mr'], s['mb'], len(s['frames']), s['sepmasks'], s['speedtype'], s['speed'], fr, moff,
                                len(s['masks']), 0))
        fr += len(s['frames'])
        moff += sum(map(len, s['masks']))
    table('SPRT', rows)
    with open(dst.replace('GAME.BIN', 'MASK.PAK'), 'wb') as f:
        for s in spr:
            for m in s['masks']:
                f.write(m)

    # objects: events flattened over the parent chain
    obj = g.objects()
    own = []
    for o in obj:
        ev = {}
        for t, sub, code in o['events']:
            if (t, sub) in ev:
                c.note('several actions in one event')
            ev[(t, sub)] = code
        own.append(ev)
    evs, rows = [], []
    for i, o in enumerate(obj):
        ev, p, hops = {}, i, 0
        while p >= 0 and hops < 32:
            for k, v in own[p].items():
                ev.setdefault(k, v)
            p, hops = obj[p]['parent'], hops + 1
        first = len(evs)
        evs += [((t << 16 | s), v) for (t, s), v in sorted(ev.items())]
        rows.append(struct.pack('<IiiiiIHBBBBH', nm(o['name']), o['sprite'], o['depth'], o['parent'], o['mask'], first,
                                len(evs) - first, o['visible'], o['solid'], o['persistent'], o['physics'], 0))
    table('OBJT', rows)
    table('EVNT', [struct.pack('<II', *e) for e in evs])

    # rooms
    rooms, insts, layers, views, assets = [], [], [], [], []
    for p in g.plist(g.chunks['ROOM'][0]):
        f = struct.unpack_from('<IIIIIIIIiIIIII', d, p)
        imap = {}
        for k in g.plist(f[12]):
            r = struct.unpack_from('<iiiiifffiIfi', d, k)
            imap[r[3]] = r
        l0, i0, v0 = len(layers), len(insts), len(views)
        for l in g.plist(g.u32(p + 88)):
            n, lid, ty, dep, xo, yo, hs, vs, vis, ee, et, ep = struct.unpack_from('<IIIiffffIIII', d, l)
            q = l + 48 + 12 * ep
            if ep:
                c.note('layer effect properties')
            bg = (0, 0, -1, 0, 0, 0, 0, 0.0, 0.0, 0)
            if ty == 1:
                bg = struct.unpack_from('<IIiIIIIffI', d, q)
            elif ty == 2:
                for iid in g.plist(q):
                    r = imap.pop(iid, None)
                    if r:
                        insts.append(struct.pack('<iiiiiifffifIi', r[0], r[1], r[2], r[3], r[4], r[11], r[5], r[6], r[7],
                                                 r[8], r[10], r[9], dep))
            elif ty == 3:
                if g.u32(g.u32(q)):
                    c.note('legacy tiles in ' + g.s(f[0]))
                for a in g.plist(g.u32(q + 4)):
                    assets.append(struct.pack('<i', len(layers)) + d[a + 4:a + 44])
            layers.append(struct.pack('<IiiiffffBBBBiIffII', nm(g.s(n)), lid, ty, dep, xo, yo, hs, vs, vis, bool(bg[3]),
                                      bool(bg[4]), bool(bg[5]), bg[2], bg[6], bg[7], bg[8], bg[9], bg[0]))
        if imap:
            c.note('instances outside layers: %d' % len(imap))
        for v in g.plist(f[11]):
            views.append(d[v:v + 36])
        rooms.append(struct.pack('<IIIIIIiIIIIIII', nm(g.s(f[0])), f[2], f[3], f[4], f[5], f[6], f[8], f[9],
                                 i0, len(insts) - i0, l0, len(layers) - l0, v0, len(views) - v0))
    table('ROOM', rooms)
    table('INST', insts)
    table('LAYR', layers)
    table('VIEW', views)
    table('ASST', assets)

    # paths, timelines
    rows, pts = [], []
    for p in g.plist(g.chunks['PATH'][0]):
        n, sm, cl, pr, cnt = struct.unpack_from('<IIIII', d, p)
        rows.append(struct.pack('<IIIIII', nm(g.s(n)), sm, cl, pr, len(pts), cnt))
        pts += [d[p + 20 + 12 * k:p + 32 + 12 * k] for k in range(cnt)]
    table('PATH', rows)
    table('PPNT', pts)
    rows, mom = [], []
    for p in g.plist(g.chunks['TMLN'][0]):
        n, cnt = struct.unpack_from('<II', d, p)
        rows.append(struct.pack('<III', nm(g.s(n)), len(mom), cnt))
        for k in range(cnt):
            step, ev = struct.unpack_from('<II', d, p + 8 + 8 * k)
            mom.append(struct.pack('<Ii', step, g.i32(g.plist(ev)[0] + 32)))
    table('TMLN', rows)
    table('MOMT', mom)

    # misc tables
    table('SCPT', [struct.pack('<Ii', nm(n), x) for n, x in g.scripts()])
    table('GLOB', [struct.pack('<I', x) for x in g.globs()])
    table('SHDR', [struct.pack('<I', nm(g.s(g.u32(p)))) for p in g.plist(g.chunks['SHDR'][0])])
    table('AGRP', [struct.pack('<I', nm(g.s(g.u32(p)))) for p in g.plist(g.chunks['AGRP'][0])])
    table('SNDN', [struct.pack('<I', nm(g.s(g.u32(p)))) for p in g.plist(g.chunks['SOND'][0])])
    o = g.chunks['GEN8'][0]
    table('ORDR', [struct.pack('<I', g.u32(o + 132 + 4 * k)) for k in range(g.u32(o + 128))])
    table('STRG', [struct.pack('<I', nm(s.decode('utf8', 'replace')) if k in c.usedstr else 0) for k, s in enumerate(c.ST)])
    table('NATF', [struct.pack('<I', nm(n)) for n in c.nat])
    table('SELV', [struct.pack('<I', nm(n)) for n in c.selfv])
    table('GLBV', [struct.pack('<I', nm(n)) for n in c.globv])
    sect['NAME'] = (B.add(bytes(names.b)), len(names.b))
    h = b'GMP1' + struct.pack('<I', len(sect))
    for k, (o, n) in sect.items():
        h += k.encode() + struct.pack('<II', o, n)
    assert len(h) <= 512
    B.b[:len(h)] = h
    with open(dst, 'wb') as f:
        f.write(B.b)
    with open(hdr, 'w', newline='\n') as f:
        f.write('/* generated by tools/conv_game.py */\nenum {\n')
        f.write(''.join('  OP_%s,\n' % n for n in OPN) + '};\nenum {\n' + ''.join('  BI_%s,\n' % n for n in BI) + '};\n')
    print('GAME.BIN', len(B.b), {k: v[1] for k, v in sect.items()})
    print('self vars', len(c.selfv), 'globals', len(c.globv), 'natives', len(c.nat), 'frames', fr)
    nlm = [struct.unpack_from('<H', B.b, sect['CODE'][0] + 12 * i + 4)[0] for i in range(len(c.code))]
    print('max locals', max(nlm))
    glob_other = []
    for x in g.globs():
        q = [i for i in gmdis.decode(g, c.code[x]['start'], c.code[x]['start'] + c.code[x]['len'], c.vr, c.fr)]
        if q[0]['op'] != 0xb6:
            glob_other.append((c.code[x]['name'], c.code[x]['len']))
    print('global init that is not a plain function file:', glob_other)
    for k, v in sorted(c.warn.items()):
        print('NOTE', v, k)


if __name__ == '__main__':
    main(*sys.argv[1:4])
