#!/usr/bin/env python3
"""R3 native renderer word oracle (NATIVE_RE.md section 14; the R3 copy of R2's tools\\diag\\word_oracle.py, 9.8 item 2).

R3 differences: R3_FIFO_DIFF / R3_NATIVE (project\\r3_fifodiff.cpp, r3_native.cpp write the same R2FD / R2NCS
formats); a run header ending in `unsupported` (the model met a path it does not cover, e.g. the 0x13 material of the
tie pre-pass) is SKIPPED, not judged.

Compares the per-draw descriptor records the native path builds (NCS, written by native-re's C++ emitter) with
the NV4097 words the game actually wrote for the same guest draw (R2_FIFO_DIFF capture, same frame, joined on
the fifodiff seq of the bucket callback and the draw index k inside it). A word mismatch fails before any pixel
is compared (native_oracle.py).

Usage:
    python tools\\diag\\word_oracle.py <fifodiff dir> [--ncs <dir>] [--frame F] [--early] [--out report.md]
    python tools\\diag\\word_oracle.py --selftest

Inputs
  <fifodiff dir>\\fifodiff_f<frame>.bin    R2_FIFO_DIFF container (project\\r2_fifodiff.cpp): REC_CB (seq, bucket),
                                          REC_FIFO (callback words; flags 1 early, 2 late = after the SPU index-trim
                                          patches), REC_FOLLOW (JUMP/CALL targets, spliced in at the jump word).
                                          The LATE copy is used by default (it is what RSX executed); --early uses
                                          the copy taken right after the callback returned.
  <ncs dir>\\ncs_f<frame>.txt              descriptor records (default: the fifodiff dir). Format (text, CRLF or LF):
      # R2NCS 1
      run seq S bucket 0xBB emitter 0xEEEEEEEE draws N [unsupported]
      d K tok tok ...
    tokens (all hex, no 0x):
      MMMM=VVVVVVVV          NV4097 register value the draw needs when its SET_BEGIN_END(prim) executes
      cN=X,Y,Z,W             transform constant c[N] (decimal N); '*' = component not checked
      draw=PP:I:F+C[,F+C..]  SET_BEGIN_END value, I indexed (DRAW_INDEX_ARRAY) / A arrays (DRAW_ARRAYS),
                             first+count per range (count = (word>>24)+1, first = word & 0xFFFFFF)
      draw=PP:I:?            deferred draw (index words patched later by the SPU, no 181C/1820 token): only the
                             primitive and the kind are judged, any F+C is accepted (section 9.8 2b)
      draw=PP:I:-            empty draw (LOD with index count 0): SET_BEGIN_END(PP) and END, no 0x1824 between
      clr=V                  CLEAR_REPORT_VALUE written before this draw (since the previous draw's end)
      rep=VVVVVVVV           GET_REPORT argument written after this draw (before the next SET_BEGIN_END)
      imm=MMMM:VVVVVVVV[,..] the NV4097 words written between SET_BEGIN_END(prim) and SET_BEGIN_END(0) other than
                             the draw words (immediate-mode vertices: 1C00.. / 1980.. / 1900.. ..), in FIFO order;
                             several imm= tokens concatenate. Those words are judged here, not as MMMM= state
      vpw=N:H                the vertex program in effect: N instructions (hex), H = FNV-1a 32 over its 4N
                             0x0B80-0x0BFC words (FIFO order, each word MSB first) written after the last
                             0x1E9C before the draw; 0x0B80-0x0BFC are then left out of cover for this draw
      unp=flags              the record flags change at this draw: the FP / texture writes they cause are not
                             predicted (slice 1), so coverage misses on 0x08E4, 0x1A00-0x1BFF, 0x1840-0x187C and 0x1D60 from this
                             draw on are UNPREDICTED, not failures
    `draws N` is the predicted count. A run whose FIFO range has fewer draws, all of which match, is TRUNC (the
    callback stopped early on a low FIFO reserve), not a failure. A closed gate is written as `draws 0`.

Checks per guest draw (first failure is reported, in this order):
  count   the run has as many draws as the FIFO range of that seq
  draw    primitive and index/array ranges
  state   every MMMM= / cN= token equals the FIFO register file at the draw (value + EA of the word that set it);
          a register the FIFO range never wrote before the draw is 'inherited' (not judged, counted);
          --strict-inherited makes an inherited register / c[N] token a failure instead (harness frames start
          from a reset image, so a word the model predicts but the guest range never wrote is a model fault)
  events  clr= / rep= lists equal
  cover   a register or c[N] whose FIFO value at draw K differs from draw 0 of the same run must be in draw K's
          tokens (the native path captures the run state once at draw 0, section 9.8 item 3, so an uncovered
          per-draw word would be drawn stale)
Exit 0 when every run matches, 1 otherwise.
"""
import argparse
import os
import re
import struct
import sys
import tempfile

MAGIC = 0x44463252
REC_CB, REC_ARGS, REC_BLOB, REC_FIFO, REC_JOB, REC_CBEND, REC_FOLLOW = 1, 2, 3, 4, 5, 6, 7
FIFO_EARLY, FIFO_LATE = 1, 2

# NV4097 method offsets (rpcs3 Emu\RSX\gcm_enums.h)
NOP, CLEAR_REPORT, GET_REPORT, BEGIN_END = 0x0100, 0x17C8, 0x1800, 0x1808
DRAW_ARRAYS, INLINE_ARRAY, INDEX_ADDR, INDEX_DMA, DRAW_INDEX = 0x1814, 0x1818, 0x181C, 0x1820, 0x1824
TC_LOAD, TC_BASE, TC_END = 0x1EFC, 0x1F00, 0x1F80
VP_LOAD, VP_BASE, VP_END = 0x1E9C, 0x0B80, 0x0C00             # TRANSFORM_PROGRAM_LOAD, TRANSFORM_PROGRAM[32]
NAMES = {
    0x0304: 'SET_ALPHA_TEST_ENABLE', 0x0310: 'SET_BLEND_ENABLE', 0x0324: 'SET_COLOR_MASK', 0x0A6C: 'SET_DEPTH_FUNC',
    0x0A70: 'SET_DEPTH_MASK', 0x0A74: 'SET_DEPTH_TEST_ENABLE', 0x08E4: 'SET_SHADER_PROGRAM', 0x1738: 'SET_VERTEX_DATA_BASE_OFFSET',
    0x173C: 'SET_VERTEX_DATA_BASE_INDEX', 0x17C8: 'CLEAR_REPORT_VALUE', 0x1800: 'GET_REPORT', 0x1808: 'SET_BEGIN_END',
    0x1814: 'DRAW_ARRAYS', 0x1818: 'INLINE_ARRAY', 0x181C: 'SET_INDEX_ARRAY_ADDRESS', 0x1820: 'SET_INDEX_ARRAY_DMA',
    0x1824: 'DRAW_INDEX_ARRAY', 0x1828: 'SET_FRONT_POLYGON_MODE', 0x1830: 'SET_CULL_FACE', 0x1834: 'SET_FRONT_FACE',
    0x183C: 'SET_CULL_FACE_ENABLE', 0x1D8C: 'SET_ZSTENCIL_CLEAR_VALUE', 0x1E98: 'SET_RENDER_ENABLE',
    0x1EFC: 'SET_TRANSFORM_CONSTANT_LOAD', 0x1E9C: 'SET_TRANSFORM_PROGRAM_LOAD', 0x1EA0: 'SET_TRANSFORM_PROGRAM_START',
    0x1EF8: 'SET_TRANSFORM_TIMEOUT', 0x1FF0: 'SET_VERTEX_ATTRIB_INPUT_MASK', 0x1FF4: 'SET_VERTEX_ATTRIB_OUTPUT_MASK',
    0x1D60: 'SET_SHADER_CONTROL',
}
SKIP = {NOP, BEGIN_END, DRAW_ARRAYS, INLINE_ARRAY, DRAW_INDEX, CLEAR_REPORT, GET_REPORT}


def mname(m):
    if 0x1680 <= m < 0x16C0: return 'SET_VERTEX_DATA_ARRAY_OFFSET[%d]' % ((m - 0x1680) // 4)
    if 0x1740 <= m < 0x1780: return 'SET_VERTEX_DATA_ARRAY_FORMAT[%d]' % ((m - 0x1740) // 4)
    if 0x1A00 <= m < 0x1C00: return 'SET_TEXTURE[%d]+0x%02X' % ((m - 0x1A00) // 0x20, (m - 0x1A00) % 0x20)
    if 0x0B00 <= m < 0x0B40: return 'SET_TEXTURE_CONTROL2[%d]' % ((m - 0x0B00) // 4)      # gcm_enums.h:650-652
    if 0x0B40 <= m < 0x0B80: return 'SET_TEX_COORD_CONTROL[%d]' % ((m - 0x0B40) // 4)
    if VP_BASE <= m < VP_END: return 'SET_TRANSFORM_PROGRAM[%d]' % ((m - VP_BASE) // 4)
    if 0x1840 <= m < 0x1880: return 'SET_TEXTURE_CONTROL3[%d]' % ((m - 0x1840) // 4)
    return NAMES.get(m, 'NV4097+0x%04X' % m)


def be32(b, o): return struct.unpack_from('>I', b, o)[0]
def is_jump(v): return (v & 0xE0000003) == 0x20000000 or (v & 3) == 1
def is_call(v): return (v & 3) == 2
def is_ret(v): return (v & 0xFFFF0003) == 0x00020000


# ---------------------------------------------------------------- FIFO side
def read_frames(d):
    """{frame: {seq: {'bucket', 'early', 'late', 'put0', 'follows': {flags: {jump ea: bytes}}}}}"""
    out = {}
    for n in sorted(os.listdir(d)):
        m = re.match(r'^fifodiff_f(\d+)\.bin$', n)
        if not m:
            continue
        raw = open(os.path.join(d, n), 'rb').read()
        magic, _ver, frame, _r30, _dump = struct.unpack_from('<5I', raw, 0)
        if magic != MAGIC:
            raise ValueError(f'{n}: not an R2FD file')
        cbs = out.setdefault(frame, {})
        o = 20
        while o + 8 <= len(raw):
            t, ln = struct.unpack_from('<2I', raw, o)
            p = raw[o + 8:o + 8 + ln]
            o += 8 + ln
            if t == REC_CB:
                _kind, bucket, _opd, func, _r3, _r4, put0, seq = struct.unpack_from('<8I', p)
                cbs[seq] = {'bucket': bucket, 'func': func, 'put0': put0, 'early': None, 'late': None, 'follows': {}}
            elif t == REC_FIFO:
                put0, _put1, flags, _bucket, seq, _ = struct.unpack_from('<6I', p)
                if seq in cbs and not flags & 0x80:
                    cbs[seq]['late' if flags & FIFO_LATE else 'early'] = p[24:]
            elif t == REC_FOLLOW:
                jea, _tio, _tea, flags, _bucket, seq = struct.unpack_from('<6I', p)
                if seq in cbs:
                    cbs[seq]['follows'].setdefault(flags & 3, {})[jea] = p[24:]
    return out


def packets(data, base, follows, depth=0, missing=None):
    """yield (ea of the data word, method, value); JUMP/CALL targets spliced in at the jump word.
    One level deep, as RPCS3 executes CALL (a single return address, RSXFIFO.cpp): a target block ends at its
    RETURN or at a JUMP (r2_fifodiff.cpp walk() stops its copy there too); a CALL inside it is not followed.
    A top-level JUMP/CALL with no REC_FOLLOW record (unmapped / unreadable target) is appended to `missing`."""
    n = len(data) // 4
    i = 0
    while i < n:
        v = be32(data, 4 * i)
        if is_jump(v) or is_call(v) or is_ret(v):
            if depth:
                if not is_call(v):
                    return
            elif not is_ret(v):
                t = follows.get(base + 4 * i)
                if t is not None:
                    yield from packets(t, 0x80000000 | (base + 4 * i), follows, 1)   # ea of a spliced word: tagged jump ea
                elif missing is not None:
                    missing.append(base + 4 * i)
            i += 1
            continue
        cnt, m, ni = (v >> 18) & 0x7FF, v & 0xFFFC, v & 0x40000000
        for j in range(min(cnt, n - i - 1)):
            yield base + 4 * (i + 1 + j) if depth == 0 else base, (m if ni else m + 4 * j), be32(data, 4 * (i + 1 + j))
        i += 1 + cnt


class FifoDraw:
    __slots__ = ('regs', 'consts', 'prim', 'kind', 'ranges', 'clr', 'rep', 'ea', 'vp', 'imm')

    def __init__(self, regs, consts, prim, ea, vp=None):
        self.regs, self.consts, self.prim, self.ea = regs, consts, prim, ea
        self.kind, self.ranges, self.clr, self.rep = '-', [], [], []
        self.imm = []       # [(method, value, ea)] written inside SET_BEGIN_END(prim) .. SET_BEGIN_END(0)
        self.vp = vp        # [(value, ea)] of the 0x0B80-0x0BFC words after the last 0x1E9C, None = no 0x1E9C in the range


def fnv1a32_words(words):
    """FNV-1a 32 over 32-bit words, each as 4 bytes most-significant first (NATIVE_RE 9.8 2b vpw)"""
    h = 0x811C9DC5
    for v in words:
        for b in v.to_bytes(4, 'big'):
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def fifo_draws(cb, late=True):
    """walk one callback range -> (list of FifoDraw, copy used)"""
    which = 'late' if late and cb['late'] is not None else 'early'
    data = cb[which] or b''
    follows = cb['follows'].get(FIFO_LATE if which == 'late' else FIFO_EARLY, {})
    regs, consts, load, vp = {}, {}, 0, None
    draws, cur, clr, inside = [], None, [], False
    cb['unfollowed'] = []
    for ea, m, v in packets(data, cb['put0'], follows, missing=cb['unfollowed']):
        if m >= 0x2000:                              # other subchannels (not NV4097)
            continue
        if m == TC_LOAD:
            load = v
            regs[m] = (v, ea)
            continue
        if TC_BASE <= m < TC_END:
            w = load * 4 + (m - TC_BASE) // 4           # rpcs3 nv4097.cpp set_transform_constant::compute_write_range
            if w < 468 * 4:
                c = consts.setdefault(w // 4, [None, None, None, None])
                c[w % 4] = (v, ea)
            continue
        if m == VP_LOAD:
            vp = []
        elif VP_BASE <= m < VP_END and vp is not None:
            vp.append((v, ea))
        if m == BEGIN_END:
            inside = bool(v)
            if v:
                cur = FifoDraw(dict(regs), {k: list(c) for k, c in consts.items()}, v, ea, None if vp is None else list(vp))
                cur.clr, clr = clr, []
                draws.append(cur)
            continue
        if m == CLEAR_REPORT:
            clr.append(v)
            continue
        if m == GET_REPORT:
            if draws:
                draws[-1].rep.append(v)
            continue
        if m in (DRAW_INDEX, DRAW_ARRAYS):
            if cur is not None and draws and draws[-1] is cur:
                cur.kind = 'I' if m == DRAW_INDEX else 'A'
                cur.ranges.append((v & 0xFFFFFF, (v >> 24) + 1))
            continue
        if m == INLINE_ARRAY:
            if draws:
                draws[-1].kind = 'L'
            continue
        if inside and m != NOP and cur is not None:
            cur.imm.append((m, v, ea))                # immediate vertex data: judged per draw by imm=, not as state
            continue
        regs[m] = (v, ea)
    return draws, which


# ---------------------------------------------------------------- NCS side
TOK_REG = re.compile(r'^([0-9A-Fa-f]{1,4})=([0-9A-Fa-f]{1,8})$')
TOK_C = re.compile(r'^c(\d+)=([0-9A-Fa-f*]+),([0-9A-Fa-f*]+),([0-9A-Fa-f*]+),([0-9A-Fa-f*]+)$')
TOK_DRAW = re.compile(r'^draw=([0-9A-Fa-f]+):([IAL]):?(.*)$')
# registers the slice-1 flag-change writes may touch (0x1840-0x187C TEXTURE_CONTROL3: 00A92CDC, every SET_TEXTURE)
# 0x0B40-0x0B64 TEX_COORD_CONTROL is not here: it is part of the FP key and always tokened (8334c03), a miss FAILs
UNP_SET = ({0x08E4, 0x1D60}, (0x1A00, 0x1C00), (0x1840, 0x1880))
TOK_VPW = re.compile(r'^vpw=([0-9A-Fa-f]+):([0-9A-Fa-f]{1,8})$')
TOK_IMM = re.compile(r'^imm=([0-9A-Fa-f]{1,4}:[0-9A-Fa-f]{1,8}(?:,[0-9A-Fa-f]{1,4}:[0-9A-Fa-f]{1,8})*)$')


def unpredicted_reg(m):
    return m in UNP_SET[0] or any(a <= m < b for a, b in UNP_SET[1:])


def read_ncs(path):
    """-> {seq: {'bucket', 'emitter', 'draws': N, 'd': {k: tokens}}}"""
    runs, cur = {}, None
    with open(path, encoding='utf-8', errors='replace') as f:
        for ln, line in enumerate(f, 1):
            t = line.split()
            if not t or t[0].startswith('#'):
                continue
            if t[0] == 'run':
                kv = dict(zip(t[1::2], t[2::2]))
                cur = runs[int(kv['seq'])] = {'bucket': kv.get('bucket', '?'), 'emitter': kv.get('emitter', '?'),
                                              'draws': int(kv.get('draws', -1)), 'd': {},
                                              'unsupported': 'unsupported' in t[1:]}
            elif t[0] == 'd' and cur is not None:
                cur['d'][int(t[1])] = parse_tokens(t[2:], f'{path}:{ln}')
    return runs


def parse_tokens(toks, where):
    out = {'regs': {}, 'consts': {}, 'draw': None, 'clr': [], 'rep': [], 'unp': False, 'vpw': None, 'imm': None}
    for tok in toks:
        if tok.startswith('unp='):
            out['unp'] = True
        elif tok.startswith('vpw='):
            m = TOK_VPW.match(tok)
            if not m:
                raise ValueError(f'{where}: bad token {tok}')
            out['vpw'] = (int(m.group(1), 16), int(m.group(2), 16))
        elif tok.startswith('imm='):
            m = TOK_IMM.match(tok)
            if not m:
                raise ValueError(f'{where}: bad token {tok}')
            out['imm'] = (out['imm'] or []) + [tuple(int(x, 16) for x in p.split(':')) for p in m.group(1).split(',')]
        elif tok.startswith('clr='):
            out['clr'].append(int(tok[4:], 16))
        elif tok.startswith('rep='):
            out['rep'].append(int(tok[4:], 16))
        elif tok.startswith('draw='):
            m = TOK_DRAW.match(tok)
            if not m:
                raise ValueError(f'{where}: bad token {tok}')
            rr = None if m.group(3) == '?' else [] if m.group(3) == '-' else [tuple(int(x, 16) for x in r.split('+')) for r in m.group(3).split(',') if r]
            out['draw'] = (int(m.group(1), 16), m.group(2), rr)
        elif TOK_C.match(tok):
            m = TOK_C.match(tok)
            out['consts'][int(m.group(1))] = [None if x == '*' else int(x, 16) for x in m.groups()[1:]]
        elif TOK_REG.match(tok):
            m = TOK_REG.match(tok)
            out['regs'][int(m.group(1), 16)] = int(m.group(2), 16)
        else:
            raise ValueError(f'{where}: bad token {tok}')
    return out


# ---------------------------------------------------------------- compare
def ea_s(ea):
    return f'call/jump target via EA 0x{ea & 0x7FFFFFFF:08X}' if ea & 0x80000000 else f'EA 0x{ea:08X}'


STRICT_INHERITED = False   # --strict-inherited


def check_draw(k, nd, fd, f0, late=True, unp=False):
    """first failure of guest draw k as text, the number of inherited (unjudged) tokens and of UNPREDICTED
    coverage misses (unp: a draw at or before k of this run carried unp=flags)"""
    inherited = 0
    if nd is None:
        return 'draw: no descriptor record for this draw', 0, 0
    deferred = False
    if nd['draw'] is not None:
        prim, kind, rr = nd['draw']
        deferred = rr is None
        if prim != fd.prim:
            return f'draw: SET_BEGIN_END ncs {prim:X}, fifo {fd.prim:X} ({ea_s(fd.ea)})', 0, 0
        if deferred:
            # the early copy holds zero-reserved index words; only the late copy is judged (count only)
            if late and kind != fd.kind:
                return f'draw: deferred draw kind ncs {kind}, fifo {fd.kind}', 0, 0
        elif rr == [] and not fd.ranges and fd.kind == '-':
            pass                                     # draw=PP:I:- (LOD with index count 0): BEGIN / END only
        elif kind != fd.kind or rr != fd.ranges:
            fr = ','.join(f'{a:X}+{b:X}' for a, b in fd.ranges)
            nr = ','.join(f'{a:X}+{b:X}' for a, b in rr)
            return f'draw: ranges ncs {kind}:{nr}, fifo {fd.kind}:{fr}', 0, 0
    for m, v in nd['regs'].items():
        got = fd.regs.get(m)
        if got is None:
            if STRICT_INHERITED:
                return (f'state: 0x{m:04X} {mname(m)}: ncs {v:08X}, fifo never wrote it (--strict-inherited)', inherited, 0)
            inherited += 1
        elif got[0] != v:
            return (f'state: 0x{m:04X} {mname(m)}: ncs {v:08X}, fifo {got[0]:08X} ({ea_s(got[1])})', inherited, 0)
    for c, vec in nd['consts'].items():
        got = fd.consts.get(c, [None] * 4)
        for i, v in enumerate(vec):
            if v is None:
                continue
            if got[i] is None:
                if STRICT_INHERITED:
                    return (f'state: c[{c}].{"xyzw"[i]}: ncs {v:08X}, fifo never wrote it (--strict-inherited)', inherited, 0)
                inherited += 1
            elif got[i][0] != v:
                return (f'state: c[{c}].{"xyzw"[i]}: ncs {v:08X}, fifo {got[i][0]:08X} ({ea_s(got[i][1])})', inherited, 0)
    if nd['vpw'] is not None:
        n, h = nd['vpw']
        if fd.vp is None:
            inherited += 1                           # no TRANSFORM_PROGRAM_LOAD in the range: the upload is outside it
        else:
            words = [x[0] for x in fd.vp]
            where = f' ({ea_s(fd.vp[0][1])}..)' if fd.vp else ''
            if len(words) != 4 * n:
                return f'vp: ncs {n:X} instructions, fifo {len(words) / 4:g} (0x0B80 words after the last 0x1E9C){where}', inherited, 0
            if fnv1a32_words(words) != h:
                return f'vp: FNV-1a ncs {h:08X}, fifo {fnv1a32_words(words):08X} over {n:X} instructions{where}', inherited, 0
    if fd.imm or nd['imm'] is not None:
        got, want = [(m, v) for m, v, _ in fd.imm], nd['imm'] or []
        if nd['imm'] is None:
            return (f'imm: {len(got)} words inside SET_BEGIN_END ({ea_s(fd.imm[0][2])}..) but the descriptor has no '
                    f'imm token', inherited, 0)
        for i in range(max(len(got), len(want))):
            g = got[i] if i < len(got) else None
            n_ = want[i] if i < len(want) else None
            if g != n_:
                gs = f'{mname(g[0])}={g[1]:08X} ({ea_s(fd.imm[i][2])})' if g else 'none'
                ns = f'{mname(n_[0])}={n_[1]:08X}' if n_ else 'none'
                return f'imm: word {i} of {len(got)}: ncs {ns}, fifo {gs}', inherited, 0
    if nd['clr'] != fd.clr:
        return f'events: CLEAR_REPORT_VALUE ncs {nd["clr"]}, fifo {fd.clr}', inherited, 0
    if nd['rep'] != fd.rep:
        return ('events: GET_REPORT ncs ' + ','.join(f'{x:08X}' for x in nd['rep']) +
                ', fifo ' + ','.join(f'{x:08X}' for x in fd.rep)), inherited, 0
    unpred = 0
    if f0 is not None and f0 is fd:
        # draw 0: every register / constant the run wrote before it must be described (or be UNPREDICTED)
        for m in sorted(fd.regs):
            if m in SKIP or m == TC_LOAD or m in nd['regs']:
                continue
            if deferred and m in (INDEX_ADDR, INDEX_DMA):
                continue
            if nd['vpw'] is not None and (VP_BASE <= m < VP_END or m == VP_LOAD):
                continue
            if unp and unpredicted_reg(m):
                unpred += 1
                continue
            return (f'cover: 0x{m:04X} {mname(m)} is written before draw 0 ({fd.regs[m][0]:08X}, {ea_s(fd.regs[m][1])}) '
                    f'but the descriptor has no token for it', inherited, unpred)
        for c in sorted(fd.consts):
            for i in range(4):
                b = fd.consts[c][i]
                if b is not None and c not in nd['consts']:             # '*' components count as described
                    return (f'cover: c[{c}].{"xyzw"[i]} is written before draw 0 ({b[0]:08X}, {ea_s(b[1])}) '
                            f'but the descriptor has no token for it', inherited, unpred)
    if f0 is not None and f0 is not fd:
        for m in sorted(set(fd.regs) | set(f0.regs)):
            if m in SKIP or m == TC_LOAD or m in nd['regs']:
                continue
            if deferred and m in (INDEX_ADDR, INDEX_DMA):
                continue
            if nd['vpw'] is not None and VP_BASE <= m < VP_END:
                continue                             # the program words are judged by vpw
            a, b = f0.regs.get(m), fd.regs.get(m)
            if (a and a[0]) != (b and b[0]):
                if unp and unpredicted_reg(m):
                    unpred += 1
                    continue
                return (f'cover: 0x{m:04X} {mname(m)} changes inside the run (draw 0 {f"{a[0]:08X}" if a else "unset"}, here '
                        f'{b[0]:08X}, {ea_s(b[1])}) but the descriptor has no token for it', inherited, unpred)
        for c in sorted(set(fd.consts) | set(f0.consts)):
            a, b = f0.consts.get(c, [None] * 4), fd.consts.get(c, [None] * 4)
            for i in range(4):
                va, vb = a[i] and a[i][0], b[i] and b[i][0]
                if va != vb and (c not in nd['consts'] or nd['consts'][c][i] is None):
                    return (f'cover: c[{c}].{"xyzw"[i]} changes inside the run (draw 0 '
                            f'{f"{va:08X}" if va is not None else "unset"}, '
                            f'here {vb:08X}, {ea_s(b[i][1])}) but the descriptor has no token for it', inherited, unpred)
    return None, inherited, unpred


def check(fdir, ncs_dir=None, frame=None, late=True, out=None):
    frames = read_frames(fdir)
    ncs_dir = ncs_dir or fdir
    lines = [f'# Word oracle report: {fdir}', '']
    bad_total, first = 0, None
    judged, trunc, unp_total, skipped = 0, 0, 0, 0
    for fr in sorted(frames):
        if frame is not None and fr != frame:
            continue
        p = os.path.join(ncs_dir, f'ncs_f{fr:06d}.txt')
        if not os.path.isfile(p):
            lines.append(f'Frame {fr}: no {os.path.basename(p)} (no descriptor records), skipped.')
            continue
        runs = read_ncs(p)
        lines += [f'## Frame {fr}', '', '| seq | bucket | emitter | draws ncs/fifo | copy | inherited | result |',
                  '|---|---|---|---|---|---|---|']
        for seq in sorted(runs):
            r = runs[seq]
            cb = frames[fr].get(seq)
            if cb is None:
                lines.append(f'| {seq} | {r["bucket"]} | {r["emitter"]} | {r["draws"]}/- | - | - | FAIL: no fifodiff callback with this seq |')
                bad_total += 1
                first = first or (fr, seq, None, 'no fifodiff callback')
                continue
            if r.get('unsupported'):
                skipped += 1
                lines.append(f'| {seq} | {r["bucket"]} | {r["emitter"]} | -/- | - | - | SKIP (unsupported by the model) |')
                continue
            fds, which = fifo_draws(cb, late)
            n = len(r['d']) if r['draws'] < 0 else r['draws']
            res, inh, unp_n, unp = None, 0, 0, False
            if n < len(fds):
                res = (n, f'count: descriptor run has {n} draws, FIFO range {len(fds)}')
            for k in range(min(n, len(fds))):
                nd = r['d'].get(k)
                unp = unp or bool(nd and nd['unp'])
                msg, i, u = check_draw(k, nd, fds[k], fds[0], which == 'late', unp)
                inh += i
                unp_n += u
                judged += 1
                if msg:
                    res = (k, msg)
                    break
            tag = f' ({unp_n} UNPREDICTED cover)' if unp_n else ''
            if cb['unfollowed']:
                # capture loss, not a native-path fault: the target's words are absent, so its state reads inherited
                tag += (f' (WARN {len(cb["unfollowed"])} JUMP/CALL without a follow record, first at EA '
                        f'0x{cb["unfollowed"][0]:08X}: its words are missing)')
            if res:
                bad_total += 1
                lines.append(f'| {seq} | {r["bucket"]} | {r["emitter"]} | {n}/{len(fds)} | {which} | {inh} | '
                             f'FAIL draw {res[0]}: {res[1]}{tag} |')
                first = first or (fr, seq, res[0], res[1])
            elif len(fds) < n:
                trunc += 1
                lines.append(f'| {seq} | {r["bucket"]} | {r["emitter"]} | {n}/{len(fds)} | {which} | {inh} | '
                             f'TRUNC (callback stopped after {len(fds)} of {n} predicted draws; all present draws match){tag} |')
            else:
                lines.append(f'| {seq} | {r["bucket"]} | {r["emitter"]} | {n}/{len(fds)} | {which} | {inh} | '
                             f'{"ok (gate closed)" if n == 0 else "ok"}{tag} |')
            unp_total += unp_n
        lines.append('')
    extra = (f' SKIPPED runs: {skipped}.' if skipped else '') + (f' TRUNC runs: {trunc}.' if trunc else '') + (f' UNPREDICTED cover misses: {unp_total}.' if unp_total else '')
    if first is None:
        lines.append(f'Result: all runs match ({judged} draws judged).{extra}')
    else:
        fr, seq, k, msg = first
        lines.append(f'Result: {bad_total} run(s) differ. First: frame {fr} seq {seq} draw {k}: {msg}. '
                     f'native_oracle.py joins the same (seq, draw {k}) to the pixel dumps.{extra}')
    text = '\n'.join(lines) + '\n'
    if out:
        with open(out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    sys.stdout.write(text)
    return 0 if first is None else 1


# ---------------------------------------------------------------- selftest
def hdr(m, n, ni=False): return (n << 18) | m | (0x40000000 if ni else 0)


def selftest():
    import contextlib
    import io

    def w(*words): return struct.pack('>%dI' % len(words), *words)

    def rec(t, head, tail=b''):
        p = struct.pack('<%dI' % len(head), *head) + tail
        return struct.pack('<2I', t, len(p)) + p

    put0, seq, frame = 0x00400000, 7, 9
    # callback: per-run state, then 3 draws: c[25..27] + 0x1738 + FRONT_FACE, CLEAR_REPORT, draw, GET_REPORT.
    # draw 2 reaches its c[25] through a CALL (spliced follow record).
    body = w(hdr(0x0A70, 1), 1, hdr(0x1EFC, 1), 20, hdr(0x1F00, 4), 0x40000000, 0x40000000, 0x40000000, 0x3F800000)
    calls = {}
    for k in range(3):
        if k < 2:
            body += w(hdr(0x1EFC, 13), 25) + w(*[0x3F800000 + 0x100 * k + i for i in range(12)])
        else:
            jea = put0 + len(body)
            body += w(0x00010002)                                       # CALL (target words in a follow record)
            calls[jea] = w(hdr(0x1EFC, 13), 25) + w(*[0x3F800000 + 0x100 * k + i for i in range(12)]) + w(0x00020000)
            calls[jea] += w(hdr(0x1D8C, 1), 0xBAD)                      # past the RETURN: never executed
        if k == 1:
            body += w(hdr(0x1A08, 1), 0x00012345)                     # a texture write from a flags change
            body += w(hdr(0x0100, 1), 0)                                # NOP: never tokened, not in cover
        body += w(hdr(0x1738, 1), 0x1000 * k, hdr(0x1834, 1), 0x0901 if k != 1 else 0x0900, hdr(0x17C8, 1), 1,
                  hdr(0x1808, 1), 5, hdr(0x1824, 1), (0x0F << 24) | (0x30 * k), hdr(0x1808, 1), 0,
                  hdr(0x1800, 1), 0x01001000 + 0x10 * k)
    late = bytearray(body)
    # the SPU index-trim patch lands after the callback: draw 1's count goes 0x10 -> 0x0C in the late copy
    i = body.index(w(hdr(0x1824, 1), (0x0F << 24) | 0x30)) + 4
    late[i:i + 4] = w((0x0B << 24) | 0x30)
    raw = struct.pack('<5I', MAGIC, 1, frame, 0, 0x100)
    raw += rec(REC_CB, [2, 2, 0x00DC0000, 0x0066B024, 0, 3, put0, seq])
    for flags, data in ((FIFO_EARLY, body), (FIFO_LATE, bytes(late))):
        raw += rec(REC_FIFO, [put0, put0 + len(data), flags, 2, seq, 0], data)
        for jea, t in calls.items():
            raw += rec(REC_FOLLOW, [jea, 0x1234, 0x0C001234, flags, 2, seq], t)
    # seq 8: a callback whose gate was closed (state only, no draw)
    raw += rec(REC_CB, [2, 2, 0x00DC0000, 0x0066B024, 0, 0, put0 + 0x1000, 8])
    for flags in (FIFO_EARLY, FIFO_LATE):
        raw += rec(REC_FIFO, [put0 + 0x1000, put0 + 0x1008, flags, 2, 8, 0], w(hdr(0x0A70, 1), 1))

    # seq 9: two vertex-program uploads (2 instructions, then 1) through 0x1E9C + 0x0B80 bursts, a draw after each
    vp1 = [0x40001C6C, 0x0040000D, 0x8106C083, 0x6041FF80, 0x401F9C6C, 0x0040030D, 0x8106C083, 0x6041FF81]
    vp2 = [0x401F9C6C, 0x01D0300D, 0x8106C0C3, 0x60403F81]
    b9 = (w(hdr(0x1E9C, 1), 0, hdr(0x0B80, 8), *vp1, hdr(0x1808, 1), 5, hdr(0x1824, 1), 0x0F000000, hdr(0x1808, 1), 0) +
          w(hdr(0x1E9C, 1), 0, hdr(0x0B80, 4), *vp2, hdr(0x1808, 1), 5, hdr(0x1824, 1), 0x0F000000, hdr(0x1808, 1), 0))
    raw += rec(REC_CB, [2, 2, 0x00DC0000, 0x0066B024, 0, 2, put0 + 0x2000, 9])
    for flags in (FIFO_EARLY, FIFO_LATE):
        raw += rec(REC_FIFO, [put0 + 0x2000, put0 + 0x2000 + len(b9), flags, 2, 9, 0], b9)

    def ncs_line(k, **over):
        c = [','.join(f'{0x3F800000 + 0x100 * k + 4 * r + i:08X}' for i in range(4)) for r in range(3)]
        cnt = 0x0C if k == 1 else 0x10
        t = {'c25': f'c25={c[0]}', 'c26': f'c26={c[1]}', 'c27': f'c27={c[2]}', '1738': f'1738={0x1000 * k:08X}',
             '1834': f'1834={0x0901 if k != 1 else 0x0900:08X}',
             'draw': f'draw=5:I:{0x30 * k:X}+{cnt:X}', 'clr': 'clr=1', 'rep': f'rep={0x01001000 + 0x10 * k:08X}',
             'a70': '0A70=00000001', 'c20': 'c20=40000000,*,*,3F800000', 'unp': 'unp=flags' if k == 1 else ''}
        t.update(over)
        return f'd {k} ' + ' '.join(v for v in t.values() if v)

    def run_case(lines, late_=True, draws=None, extra=''):
        with tempfile.TemporaryDirectory(dir=os.getcwd()) as d:
            with open(os.path.join(d, f'fifodiff_f{frame:06d}.bin'), 'wb') as f:
                f.write(raw)
            with open(os.path.join(d, f'ncs_f{frame:06d}.txt'), 'w', newline='\r\n') as f:
                f.write('# R2NCS 1\nrun seq 7 bucket 0x02 emitter 0x00664B54 draws %d\n'
                        % (len(lines) if draws is None else draws))
                f.write('\n'.join(lines) + '\n' + extra)
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = check(d, late=late_)
            return rc, buf.getvalue()

    good = [ncs_line(k) for k in range(3)]
    rc, t = run_case(good)
    assert rc == 0 and 'all runs match (3 draws judged)' in t and '| late |' in t, t
    # the early copy has the unpatched count: the descriptor (built for what RSX executes) fails against it
    rc, t = run_case(good, late_=False)
    assert rc == 1 and 'FAIL draw 1: draw: ranges ncs I:30+C, fifo I:30+10' in t, t
    # a wrong c[25].y on draw 1
    bad = list(good)
    bad[1] = ncs_line(1, c25='c25=3F800100,DEADBEEF,3F800102,3F800103')
    rc, t = run_case(bad)
    assert 'FAIL draw 1: state: c[25].y: ncs DEADBEEF, fifo 3F800101 (EA 0x' in t, t
    # a wrong c[25].x on draw 2, whose constants came through the CALL target
    bad = list(good)
    bad[2] = ncs_line(2, c25='c25=00000000,*,*,*')
    rc, t = run_case(bad)
    assert 'state: c[25].x: ncs 00000000, fifo 3F800200 (call/jump target via EA 0x' in t, t
    # a wrong vertex base offset names the register
    bad = list(good)
    bad[2] = ncs_line(2, **{'1738': '1738=00002004'})
    rc, t = run_case(bad)
    assert 'FAIL draw 2: state: 0x1738 SET_VERTEX_DATA_BASE_OFFSET: ncs 00002004, fifo 00002000' in t, t
    # FRONT_FACE changes at draw 1 but the descriptor leaves it out -> coverage failure
    rc, t = run_case([ncs_line(k, **{'1834': ''}) for k in range(3)])
    assert 'FAIL draw 0: cover: 0x1834 SET_FRONT_FACE is written before draw 0' in t, t   # draw-0 completeness fires first
    rc, t = run_case([ncs_line(0)] + [ncs_line(k, c27='') for k in (1, 2)])
    assert 'FAIL draw 1: cover: c[27].x changes inside the run (draw 0 3F800008, here 3F800108' in t, t
    # report argument and draw-count mismatches
    bad = list(good)
    bad[0] = ncs_line(0, rep='rep=01001008')
    rc, t = run_case(bad)
    assert 'FAIL draw 0: events: GET_REPORT ncs 01001008, fifo 01001000' in t, t
    rc, t = run_case(good[:2])
    assert 'count: descriptor run has 2 draws, FIFO range 3' in t, t
    # a token for a register the range never wrote is inherited, not judged
    rc, t = run_case([ncs_line(k, x='0A6C=00000203') for k in range(3)])
    assert rc == 0 and '| 3 | ok (2 UNPREDICTED cover) |' in t, t
    global STRICT_INHERITED   # ... and with --strict-inherited a failure
    STRICT_INHERITED = True
    try:
        rc, t = run_case([ncs_line(k, x='0A6C=00000203') for k in range(3)])
    finally:
        STRICT_INHERITED = False
    assert rc == 1 and 'FAIL draw 0: state: 0x0A6C' in t and 'fifo never wrote it (--strict-inherited)' in t, t
    # 2b (1) TRUNC: 4 predicted, the callback stopped after 3 matching draws
    rc, t = run_case(good + [ncs_line(3)], draws=4)
    assert rc == 0 and 'TRUNC (callback stopped after 3 of 4 predicted draws' in t and 'TRUNC runs: 1' in t, t
    bad = list(good)
    bad[1] = ncs_line(1, **{'1738': '1738=00000000'})
    rc, t = run_case(bad + [ncs_line(3)], draws=4)
    assert rc == 1 and 'FAIL draw 1: state: 0x1738' in t, t
    # 2b (2) deferred draw: any F+C, judged in the late copy (and not failed by the early copy's unpatched count)
    dl = list(good)
    dl[1] = ncs_line(1, draw='draw=05:I:?')
    rc, t = run_case(dl)
    assert rc == 0 and 'all runs match' in t, t
    rc, t = run_case(dl, late_=False)
    assert rc == 0, t
    rc, t = run_case([dl[0], ncs_line(1, draw='draw=05:A:?'), dl[2]])
    assert 'FAIL draw 1: draw: deferred draw kind ncs A, fifo I' in t, t
    # 2b (3) unp=flags: the texture word that changes at draw 1 is UNPREDICTED (draws 1 and 2), without it a failure
    rc, t = run_case(good)
    assert rc == 0 and '| ok (2 UNPREDICTED cover) |' in t, t
    rc, t = run_case([ncs_line(k, unp='') for k in range(3)])
    assert 'FAIL draw 1: cover: 0x1A08 SET_TEXTURE[0]+0x08 changes inside the run' in t, t
    # 2b (4) a closed gate: draws 0 and no FIFO draw
    rc, t = run_case(good, extra='run seq 8 bucket 0x02 emitter 0x00664B54 draws 0\n')
    assert rc == 0 and '| 8 | 0x02 | 0x00664B54 | 0/0 | late | 0 | ok (gate closed) |' in t, t
    rc, t = run_case(good, extra='run seq 8 bucket 0x02 emitter 0x00664B54 draws 1\nd 0 draw=5:I:0+10\n')
    assert rc == 0 and 'TRUNC (callback stopped after 0 of 1' in t, t
    # 2b: TEXTURE_CONTROL3 (0x1840-0x187C) is UNPREDICTED; an empty LOD draw is draw=PP:I:-
    assert unpredicted_reg(0x1840) and unpredicted_reg(0x187C) and not unpredicted_reg(0x1880)
    assert mname(0x187C) == 'SET_TEXTURE_CONTROL3[15]'
    rc, t = run_case([ncs_line(0, draw='draw=5:I:-'), ncs_line(1), ncs_line(2)])
    assert 'FAIL draw 0: draw: ranges ncs I:, fifo I:0+10' in t, t
    nd = parse_tokens(['draw=5:I:-'], 'selftest')
    assert check_draw(0, nd, FifoDraw({}, {}, 5, 0), None)[0] is None
    assert 'SET_BEGIN_END ncs 5, fifo 6' in check_draw(0, nd, FifoDraw({}, {}, 6, 0), None)[0]
    # 8334c03 vpw: count + FNV-1a of the last upload; 0x0B80 words are not cover failures on a vpw draw
    def fnv_bytes(bs):
        h = 0x811C9DC5
        for b in bs:
            h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
        return h
    assert fnv_bytes(b'a') == 0xE40C292C                          # published FNV-1a 32 test vector
    assert fnv1a32_words([]) == 0x811C9DC5 and fnv1a32_words([0x61626364]) == fnv_bytes(b'abcd')   # MSB first
    v1, v2 = f'vpw=2:{fnv1a32_words(vp1):08X}', f'vpw=1:{fnv1a32_words(vp2):08X}'
    d9 = 'run seq 9 bucket 0x02 emitter 0x00664B54 draws 2\nd 0 draw=5:I:0+10 %s\nd 1 draw=5:I:0+10 %s\n'
    rc, t = run_case(good, extra=d9 % (v1, v2))
    assert rc == 0 and '| 9 | 0x02 | 0x00664B54 | 2/2 | late | 0 | ok' in t, t
    rc, t = run_case(good, extra=d9 % (v1, v1))
    assert rc == 1 and 'FAIL draw 1: vp: ncs 2 instructions, fifo 1 (0x0B80 words after the last 0x1E9C)' in t, t
    rc, t = run_case(good, extra=d9 % (v1, 'vpw=1:00000000'))
    assert rc == 1 and f'FAIL draw 1: vp: FNV-1a ncs 00000000, fifo {fnv1a32_words(vp2):08X} over 1 instructions' in t, t
    rc, t = run_case(good, extra=d9 % (v1, ''))
    assert rc == 1 and 'FAIL draw 1: cover: 0x0B80 SET_TRANSFORM_PROGRAM[0] changes inside the run' in t, t
    assert mname(0x0B44) == 'SET_TEX_COORD_CONTROL[1]' and mname(0x0B00) == 'SET_TEXTURE_CONTROL2[0]'
    assert not unpredicted_reg(0x0B40) and not unpredicted_reg(0x0B64)
    # CALL/RETURN one level deep (dd85228 ask): the target ends at RETURN or JUMP, a nested CALL is not followed,
    # and a CALL with no follow record is reported, not silently read as inherited
    tgt = w(hdr(0x0A70, 1), 1, 0x00020002, hdr(0x0A74, 1), 1, 0x20000000, hdr(0x0A6C, 1), 0x203)
    miss = []
    got = [(m, v) for _, m, v in packets(w(0x00010002, hdr(0x1834, 1), 0x901, 0x00020002), 0x1000, {0x1000: tgt}, missing=miss)]
    assert got == [(0x0A70, 1), (0x0A74, 1), (0x1834, 0x901)] and miss == [0x100C], (got, miss)
    rc, t = run_case(good + ['run seq 8 bucket 0x02 emitter 0x00664B54 draws 0'])
    assert rc == 0 and 'WARN' not in t, t
    # immediate-mode quads (r2-logic-fixer's 0x1A ask): every word between BEGIN(8) and END is judged in order,
    # the last quad included; the vertex words are not MMMM= state
    def q(k): return [0x1C10, 0x3F800000 + k, 0x1984, 0x00010000 + k]
    b10 = b''
    for qd in range(2):
        b10 += w(hdr(0x1808, 1), 8)
        for k in range(4):
            a = q(4 * qd + k)
            b10 += w(hdr(a[0], 1), a[1], hdr(a[2], 1), a[3])
        b10 += w(hdr(0x1808, 1), 0)
    raw10 = rec(REC_CB, [2, 2, 0x00DC0000, 0x0066B024, 0, 1, put0 + 0x3000, 10])
    for flags in (FIFO_EARLY, FIFO_LATE):
        raw10 += rec(REC_FIFO, [put0 + 0x3000, put0 + 0x3000 + len(b10), flags, 2, 10, 0], b10)
    raw += raw10

    def imm(qd, bad=-1):
        return 'imm=' + ','.join(f'{q(i)[j]:X}:{q(i)[j + 1] ^ (1 if i == bad and j else 0):08X}'
                                 for i in range(4 * qd, 4 * qd + 4) for j in (0, 2))
    d10 = 'run seq 10 bucket 0x1A emitter 0x00779E00 draws 2\nd 0 draw=8:A:- %s\nd 1 draw=8:A:- %s\n'
    fd10 = fifo_draws({'late': b10, 'early': b10, 'put0': put0, 'follows': {}})[0]
    assert len(fd10) == 2 and fd10[0].kind == '-' and len(fd10[1].imm) == 8 and 0x1C10 not in fd10[1].regs
    rc, t = run_case(good, extra=d10 % (imm(0), imm(1)))
    assert rc == 0 and '| 10 | 0x1A | 0x00779E00 | 2/2 | late | 0 | ok' in t, t
    rc, t = run_case(good, extra=d10 % (imm(0), imm(1, bad=7)))
    assert rc == 1 and 'FAIL draw 1: imm: word 7 of 8: ncs NV4097+0x1984=00010006, fifo NV4097+0x1984=00010007' in t, t
    rc, t = run_case(good, extra=d10 % (imm(0), ''))
    assert rc == 1 and 'FAIL draw 1: imm: 8 words inside SET_BEGIN_END' in t, t
    rc, t = run_case(good, extra=d10 % (imm(0), imm(1) + ' ' + imm(1)))
    assert rc == 1 and 'FAIL draw 1: imm: word 8 of 8: ncs NV4097+0x1C10=3F800004, fifo none' in t, t
    print('selftest ok')
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('fifodiff', nargs='?', help='R2_FIFO_DIFF directory (fifodiff_f<frame>.bin)')
    ap.add_argument('--ncs', help='directory of ncs_f<frame>.txt (default: the fifodiff directory)')
    ap.add_argument('--frame', type=int, help='only this frame')
    ap.add_argument('--early', action='store_true', help='compare with the copy taken before the SPU patches')
    ap.add_argument('--out', help='also write the report here')
    ap.add_argument('--selftest', action='store_true')
    ap.add_argument('--strict-inherited', action='store_true',
                    help='a token for a register / constant the FIFO range never wrote fails (harness: reset image)')
    a = ap.parse_args()
    global STRICT_INHERITED
    STRICT_INHERITED = a.strict_inherited
    if a.selftest:
        return selftest()
    if not a.fifodiff:
        ap.error('fifodiff directory required')
    return check(a.fifodiff, a.ncs, a.frame, not a.early, a.out)


if __name__ == '__main__':
    sys.exit(main())
