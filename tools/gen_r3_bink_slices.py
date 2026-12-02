#!/usr/bin/env python3
"""Generate project/r3_native_bink_slices.h from the lifted job-421 code.

The Bink motion-block kernels (r3_native_bink_mc.c, R3NJ_K_BINK_MC_ADD 0x7068 and
R3NJ_K_BINK_RES_ADD 0xDEC4) do the per-byte work (8x8 unaligned byte add) with
SIMD. The lifted blocks also spill address / mask values to the job's scratch
area and leave a few registers live; to stay byte-exact the kernels redo just
that part. This script takes the straight-line lifted block, keeps only the
statements the frame stores and the live-out registers depend on (a backward
slice), and emits them as C over a raw LS image. Data loads/stores (the
destination rows) are dropped: the SIMD code does them. A data load needed by
the slice is an error (its value would depend on the store order).

usage: gen_r3_bink_slices.py [lifted spu_recomp.c] [out .h]
Defaults: project/spu/igjob_00E0A480/spu_recomp.c, project/r3_native_bink_slices.h
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FN = 'igjob_00E0A480_spu_func_%08X'

# name, lifted function, first statement (regex; the block starts after it),
# frame base register, live-out registers, generated function name
BLOCKS = [
    dict(fn=FN % 0x7068, after=r'if \(SPU_H0\(S_89\) == 0\) \{ SPU_HOP\(ctx, 0x6F00,', fb=127,
         live=[68, 77, 78, 79, 0, 1, 122, 126, 127], out='bk_slice_7068',
         # concrete probe values: dst = r80 & ~1, src = r3, both stride r79
         probe=lambda D, S, Rd, Rs: {80: D | 1, 3: S, 114: S, 79: Rd, 127: 0x30000, 1: 0x3F000},
         frame=(0x30000, 0x32000),
         same_stride=True),
    dict(fn=FN % 0xDEC4, after=None, fb=1,
         live=[0, 1] + list(range(80, 128)), out='bk_slice_dec4',
         # dst = r80 stride r82, ref = r91 stride r83, residue bytes at r1+0x20
         probe=lambda D, S, Rd, Rs: {80: D, 91: S, 82: Rd, 83: Rs, 1: 0x3E000},
         frame=(0x3D000, 0x3F000),
         same_stride=False),
]

RE_DEF = re.compile(r'^ctx->gpr\[(\d+)\] = S_(\d+) = (.*);$')
RE_ST = re.compile(r'^spu_ls_write128\(ctx, (.*), S_(\d+)\);$')
RE_S = re.compile(r'\bS_(\d+)\b')


def body(src, fn):
    m = re.search(r'^void %s\(spu_context\* ctx\) \{\n(.*?)^\}' % fn, src, re.S | re.M)
    if not m:
        sys.exit('gen_r3_bink_slices: %s not found' % fn)
    return [l.strip() for l in m.group(1).split('\n')]


def frame_addr(addr, fb):
    m = re.match(r'^SPU_W0\(S_%d\) \+ (-?0x[0-9A-Fa-f]+)$' % fb, addr)
    return int(m.group(1), 16) if m else None




def probe(st, b, regs, D, S, Rd, Rs):
    """Run the block's address arithmetic on concrete inputs and classify
    every LS access: {stmt: ('frame', qaddr) | ('dst', byte) | ('ld', mask)}.
    Byte-insert masks (cbd/cbx) are tracked through shufb and frame spills so
    each data store is tied to the dst byte it writes; a data load records the
    set of dst bytes already stored (bit r*8+c)."""
    v = dict(regs)
    M = 0xFFFFFFFF
    flo, fhi = b['frame']
    fmem = {}

    def val(tok):
        tok = tok.strip()
        m = re.match(r'^S_(\d+)$', tok)
        if m:
            return v.get(int(m.group(1)))
        return int(tok, 0) & M

    def addr(a):
        tot = 0
        for p in [p.strip() for p in a.split(' + ')]:
            m = re.match(r'^SPU_W0\(S_(\d+)\)$', p)
            x = v.get(int(m.group(1))) if m else (int(p, 0) & M)
            if not isinstance(x, int):
                sys.exit('gen_r3_bink_slices: %s: unknown address %s' % (b['fn'], a))
            tot += x
        return tot & 0x3FFF0

    def byte_of(ba, base, R):
        for r in range(8):
            for c in range(8):
                if ((base + r * R + c) & 0x3FFFF) == ba:
                    return r * 8 + c
        return None

    def in_rows(A, base, R):
        return any(((base + r * R + c) & 0x3FFF0) == A for r in range(8) for c in range(8))

    cls = {}
    done = 0
    for i, (k, e, n, u, ld) in enumerate(st):
        if k == 'st' or ld:
            a = e if k == 'st' else re.match(r'^spu_ls_read128\(ctx, (.*)\)$', e).group(1)
            A = addr(a)
            if flo <= A < fhi:
                cls[i] = ('frame', A)
                if k == 'st':
                    fmem[A] = v.get(n)
                else:
                    v[n] = fmem.get(A)
                continue
            if k == 'st':
                x = v.get(n)
                if not (isinstance(x, tuple) and x[0] == 'val' and (x[1] & 0x3FFF0) == A):
                    sys.exit('gen_r3_bink_slices: %s: untracked data store: %s' % (b['fn'], e))
                bi = byte_of(x[1], D, Rd)
                if bi is None or done >> bi & 1:
                    sys.exit('gen_r3_bink_slices: %s: store not a fresh dst byte: %s' % (b['fn'], e))
                done |= 1 << bi
                cls[i] = ('dst', bi)
                continue
            if not (in_rows(A, D, Rd) or in_rows(A, S, Rs)):
                sys.exit('gen_r3_bink_slices: %s: load outside rows/frame: %s' % (b['fn'], e))
            cls[i] = ('ld', done)
            v[n] = None
            continue
        m = re.match(r'^spu_(\w+)\((.*)\)$', e)
        op, args = m.group(1), [x.strip() for x in m.group(2).split(',')]
        xs = [val(x) for x in args]
        r = None
        if op in ('il', 'ila') and isinstance(xs[0], int):
            r = xs[0]
        elif op in ('ai', 'a') and all(isinstance(x, int) for x in xs):
            r = (xs[0] + xs[1]) & M
        elif op == 'andi' and all(isinstance(x, int) for x in xs):
            r = xs[0] & xs[1]
        elif op == 'ori' and xs[1] == 0:
            r = xs[0]
        elif op in ('cbd', 'cbx') and all(isinstance(x, int) for x in xs):
            r = ('ins', (xs[0] + xs[1]) & 0x3FFFF)
        elif op == 'shufb' and isinstance(xs[2], tuple) and xs[2][0] == 'ins':
            r = ('val', xs[2][1])
        v[n] = r
    if done != (1 << 64) - 1:
        sys.exit('gen_r3_bink_slices: %s: data stores miss dst bytes (%016X)' % (b['fn'], done))
    return cls


def gen(src, b):
    lines = body(src, b['fn'])
    if b['after']:
        idx = [i for i, l in enumerate(lines) if re.search(b['after'], l)]
        if len(idx) != 1:
            sys.exit('gen_r3_bink_slices: start marker not unique in %s' % b['fn'])
        lines = lines[idx[0] + 1:]
    st = []   # (kind, text, defs, uses, extra)
    for l in lines:
        if not l or l.startswith('u128 S_') or l.startswith('/* branch hint') or l.startswith('loc_'):
            continue
        m = RE_DEF.match(l)
        if m:
            n = int(m.group(1))
            assert n == int(m.group(2)), l
            e = m.group(3)
            ld = 'spu_ls_read128' in e
            st.append(('def', e, n, set(int(x) for x in RE_S.findall(e)), ld))
            continue
        m = RE_ST.match(l)
        if m:
            st.append(('st', m.group(1), int(m.group(2)), set(int(x) for x in RE_S.findall(m.group(1))), None))
            continue
        if 'r3nj_blk_' in l:   # this tool's own gate/end hooks (hooked source)
            continue
        if l.startswith('if (') or l.startswith('{ SPU_HOP') or l.startswith('SPU_RET(') or l == '}':
            break
        sys.exit('gen_r3_bink_slices: unexpected statement in %s: %s' % (b['fn'], l))
    # concrete probes with two stride/alignment sets must agree
    cls = None
    for (D, S, Rd, Rs) in ((0x10002, 0x28005, 0x400, 0x400 if b['same_stride'] else 0x600),
                           (0x1000E, 0x2400B, 0x230, 0x230 if b['same_stride'] else 0x1A0)):
        c = probe(st, b, b['probe'](D, S, Rd, Rs), D, S, Rd, Rs)
        cc = dict((i, (x[0], x[1] if x[0] != 'frame' else None)) for i, x in c.items())
        if cls is not None and cc != cls:
            sys.exit('gen_r3_bink_slices: %s: probe results depend on the strides' % b['fn'])
        cls = cc
    # backward slice: frame stores and live-out registers; data stores dropped
    need = set(b['live'])
    keep = [False] * len(st)
    for i in range(len(st) - 1, -1, -1):
        k, e, n, u, ld = st[i]
        if k == 'st':
            if cls[i][0] != 'frame':
                continue
            keep[i] = True
            need |= u | {n}
        elif n in need:
            keep[i] = True
            need.discard(n)
            need |= u
    inputs = sorted(need)
    dloads = dict((i, cls[i][1]) for i in range(len(st)) if keep[i] and st[i][4] and cls[i][0] == 'ld')
    # emit
    defs = sorted(set(st[i][2] for i in range(len(st)) if keep[i] and st[i][0] == 'def'))
    outs = [r for r in b['live'] if r in defs]
    o = ['/* %s: slice of %s (%d of %d statements kept). */' % (b['out'], b['fn'], sum(keep), len(st)),
         'static inline void %s(uint8_t* ls, u128* gpr, const bk_fin* fin)' % b['out'], '{',
         '    (void)fin;']
    for r in sorted(set(inputs) | set(defs)):
        o.append('    u128 S_%d = gpr[%d];' % (r, r) if r in inputs else '    u128 S_%d;' % r)
    for i, (k, e, n, u, ld) in enumerate(st):
        if not keep[i]:
            continue
        if i in dloads and dloads[i]:
            e = e.replace('spu_ls_read128(ctx, ', 'bk_dload(ls, fin, 0x%016XULL, ' % dloads[i])
        e = e.replace('spu_ls_read128(ctx, ', 'bk_lsr(ls, ')
        if k == 'def':
            o.append('    S_%d = %s;' % (n, e))
        else:
            o.append('    bk_lsw(ls, %s, S_%d);' % (e, n))
    for r in outs:
        o.append('    gpr[%d] = S_%d;' % (r, r))
    o.append('    ' + ' '.join('(void)S_%d;' % r for r in sorted(set(inputs) | set(defs))))
    o.append('}')
    o.append('/* %s: inputs %s */' % (b['out'], ' '.join('r%d' % r for r in inputs)))
    return '\n'.join(o) + '\n', inputs, outs


def main():
    src_p = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'project', 'spu', 'igjob_00E0A480', 'spu_recomp.c')
    out_p = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, 'project', 'r3_native_bink_slices.h')
    src = open(src_p, encoding='utf-8', errors='replace').read()
    parts = ['/* Generated by tools/gen_r3_bink_slices.py from the lifted job-421 code -- do not edit.\n'
             ' * Bookkeeping half of the Bink motion-block kernels (r3_native_bink_mc.c): the frame spills and\n'
             ' * live-out registers of the lifted block, without its per-byte data path. */\n'
             '#pragma once\n']
    for b in BLOCKS:
        txt, ins, outs = gen(src, b)
        parts.append(txt)
        print('%s: inputs %s outputs %s' % (b['out'], ins, outs))
    open(out_p, 'w', newline='\n').write('\n'.join(parts))
    print('wrote', out_p)


if __name__ == '__main__':
    main()
