/*
 * R3_NATIVE: the RT-subsystem pass of bucket 0x19 (NATIVE_RE §16e; tmp\audit\native\r3\R3_BUCKET_MAP.md, R2 0xC
 * 00660678's twin). 00BAE198 (OPD 0x00EF7BA8) = 00778978(view 0x012C80A0, records, n).
 *
 * Records (appended by 007782D8 / 00775AF8 through 006C14E0): +4 the mesh (stride 0x40, (+0x27 & 7) == 0), +8 the
 * object slot S: S+4 the instance, S+8 the RT entry (its mask +0xD0..0xDC selected the slot).
 * Prologue: 1834 = 0x900, 0324 / 0370 = 0, 0A70 = 1, 0308 / 030C = {0x206, [view+0x92C]}, 0A68 = 1,
 * 1D8C = 0xFFFFFFFF. Per record (the room stop of the moby pre-pass first: ([0x012D70A4] & ~0xF) -
 * align16(put) < 0x8000 stops the loop):
 *   on an RT entry change (the cache starts at 0): 00B7DA10(gctx, entry+0x124) the surface (0200-021C, 022C,
 *   0280-028C, 02B8, 1D88, 1D7C = 0xFFFF0000 | (AA bits of +0xC != 0), 0194 / 0198, 018C, 01B4 / 01B8); the viewport
 *   from the u16 size w = entry+0xF0, h = +0xF2 (lvlx / vsrw 16; vslw [0x00778958]; vcfux, vmaddfp
 *   x [0x0077895C] + -0, vxor [0x00778960]): 0A00 / 0A04 = w / h << 16, 0394 = 0, 0398 = 1.0, 0A20 = w k, 0A24 = h k,
 *   0A28 / 0A2C = 0, 0A30 = w k, 0A34 = h k ^ sign, 0A38 = 1.0, 0A3C = 0; 08C0 / 08C4 = w / h << 16; 1D94 = 1 (CLEAR
 *   depth); c[8..11] = the rows of the transpose of the 4x4 at entry+0 (007C0C60, 007BB440, 00BAA69C); 0A78 / 0A7C:
 *   t = clamp(fmuls([entry+0xBC], [0x00778964]), [0x00778968] (fsel), [0x00778970] (fsub / frsp / fsel)),
 *   0A78 = fmadds(t, [view+0x928] - [view+0x924], [view+0x924]), 0A7C = 2 fmadds(t, [view+0x920] - [view+0x91C],
 *   [view+0x91C]);
 *   1680-1694 when the location bit [inst+0x14] >> 31 changes;
 *   183C = (mat+0x23 & 2) == 0 every record (mat = [0x012B6500] + 0x80 u16 mesh+8);
 *   on a change of a = (mat+0x21 == 0): a = 0 -> FP [0x00FCABA0], 0304 = 1, VP base 0x9E; a = 1 -> FP [0x00FCAA74],
 *   0304 = 0, VP base 0x9A (00B79884);
 *   a = 0 and a material change: unit 0 = [mat] (inline 1A00 / 1840 against the gcm context's unit-0 cache);
 *   on a change of (mesh+0xD, VP base): formats ([0x00CF5884] / [0x00CF5880], mask 3 >> a, when mesh+0xD == 0, else
 *   [0x00CF588C] / [0x00CF5888], mask 0xF >> a) (007E6AD8), VP [0x00FE8400 + 4 (base + mesh+0xD)] (00B79CCC);
 *   007CEB20(mesh, inst, mesh+0xF - 1, no swap, skin -1, ctx 0) (moby::Leaf).
 * The restore after the loop (00B7DA10(0x012B25B0), the view [[rec0+8]+0xC] viewport / c[8..11], 0A68 / 1D8C / 1834
 * / 183C / 0324 / 0370 / 0304 / 1738, arrays >= 3 off) follows the last draw: not judged, not modelled.
 * Unsupported (not judged): an undecided room, a mesh with LOD byte +0xF == 0, the moby leaf's own cases (SPU-filled
 * bones, an unreadable cached segment, a segment build near the room threshold).
 * RE: tmp\audit\native\r3\d778978.txt (capstone), rt\dec_19.c (00775AF8), rt\dB7DA10.txt, rt\dBAA69C.txt,
 * moby\d_b440.txt / d_0c60.txt.
 */
/*
 * Bucket 0x1A (NATIVE_RE §16f): 00BAE1C8 (OPD 0x00EF7BB0) = 00779E00(view 0x012C80A0, records, n), the screen-space
 * RT composite. Gate 0073F9A8(0x100): nothing unless [0x012B1FDC] & 2 and !([0x012B1FE0] & 0x100).
 * S = [[rec0+8]+0x10] (read before the n check). Prologue: 0310 / 0304 / 0A70 / 0A74 / 1FEC = 0 (00B7EFBC); the
 * surface 00B7DA10(0x012B2754); the viewport 00B7DBD8(1.0, 0.0, [S+0x48], x [S+0x20], y [S+0x24], w [S+0x30],
 * h [S+0x34]): 0A00 / 0A04 = w / h << 16 | x / y, 0394 / 0398 = 0 / z, 0A20 / 0A24 = x / y + (w / h * 0.5 + -0)
 * (vmaddfp, vaddfp), 0A28 = 0, 0A2C = 0, 0A30 = w k, 0A34 = h k ^ [0x00B7DBD4], 0A38 = (z - 0) * 1, 0A3C = 0; the
 * scissor 08C0 / 08C4 = w / h << 16 | x / y (00B7DD68); c6 = {w k2, h k2, w k2, h k2} (00BAAE00, k2 [0x001AC5B8]);
 * formats(0, 0, 0); VP [0x00FE8800]; c32..34 = the identity's rows (007C1828, 00BAE0E4); unit 0 = 0x012B2974 with
 * MSAA (([0x012B25BC] >> 12) & 0xF), else 0x012B2954; c28 = 0 (00BAAB78); 1D90 = 0xFFFFFF, 1D94 = 0xF0; the FP
 * constant patches of [0x00FCABE8 / EC / F0] (memory only); 0380 = 1 when [view+0x938] == 0; 1ABC = ~0, 0310 = 1,
 * 0314 / 0318 = 0x10001, 0320 = 0x80078007.
 * The quad mapping (00BAE0C8: a = (f4 - f3) / (f2 - f1), b = -(f1 a - f3)): t1 / t2 = tanf([S+0x10] / [S+0x14] * 0.5)
 * (the guest's 00B6CDE8, run lifted on a copy), {a0, b0} = [0, w] -> [t1 k + t1, t1 k - t1] (k [S+0x160]),
 * {a1, b1} = [0, h] -> [t2, -t2], {a2, b2} = [0, w] -> [x, x + w], {a3, b3} = [0, h] -> [y, y + h].
 * Per record (e = [rec+4]): byte view+0x93C: 1FD8 = 1, 1D6C = 0x4A0, 1D70 = 0; [view+0x938] and MSAA: area u16
 * e+0xE4 * e+0xE6 > [view+0x930] -> the stencil mask 00779740(clear) (an indexed draw) and 032C / 034C / 0348 = 0,
 * 0330 / 0350 = {0x201, 0, 0xFF}, 033C / 035C = 0x1E00 x3, VP [0x00FE8800]; else 0328 / 0348 = 0. FP [0x00FCABE8]
 * ([0x012B5210]: [0x00FCABEC]; e+0xF7: [0x00FCABF0]); its constants (memory only); unit 5 = e+0x104; FP; then one
 * immediate quad: 1714 x3 = 0, BEGIN QUADS, 4 x {1C10..1C1C = {fx a0 + b0, fy a1 + b1, fx a2 + b2, fy a3 + b3}
 * (vmaddfp), 1980 = fy << 16 | fx, 1984 = 0x10000} at (x0, y0), (x0, y1), (x1, y1), (x1, y0), fx / fy = the u16
 * (e+0xE0 / +0xE2 (+ e+0xE4 / +0xE6) - [S+0x20] / [S+0x24]), END. The vertex words are imm= words of the draw (Ncs::imm,
 * judged in order by word_oracle_r3).
 * The restore after the loop (0077AC5C..) follows the last draw: not modelled.
 * RE: tmp\audit\native\r3\rt1a\d779E00x.txt (lvlx / lvrx decoded), d00779740.txt, d00B7DBD8.txt, d00BAAE00.txt,
 * d00BAE0C8.txt, d00BAB4F4.txt, d0073F9A8.txt.
 */
/*
 * Bucket 0x1C (NATIVE_RE §16g): OPD 0x00EF7BA0 = 0077AED0(records, n) directly (no thunk, no gate, n unused), the full-RT
 * copy quad. S = [[rec0+8]+0x10], view = 0x012C80A0. 1FEC / 0310 / 0304 / 0A70 / 0A74 / 1FEC = 0; the surface of
 * view+0x940 inline (00B7DA10's words); the viewport inline (lvlx S+0x20 / 24 / 30 / 34, vslw [0x00410C10],
 * vmaddfp 0.5 [0x00410C14] + -0, vxor [0x00410C18]): 0A00 / 0A04 = w / h << 16 | x / y, 0394 = 0, 0398 = z [S+0x48],
 * 0A20 / 0A24 = x / y + w / h * 0.5, 0A28 / 0A2C = 0, 0A30 = w * 0.5, 0A34 = -(h * 0.5), 0A38 = z, 0A3C = 0; the scissor
 * 08C0 / 08C4 = w / h << 16 | x / y; c6 = {w / 2, h / 2, w / 2, h / 2}; (006E5780 is a no-op) c28 = 0; VP [0x00FE8800];
 * formats(0, 0, 0); unit 0 = [view+0x9C8] (inline 1A00 / 1840 against the context's unit-0 cache gctx+0x1C); FP
 * [0x00FCABF4]; 1714 x3 = 0, BEGIN QUADS, 4 x {1C10..1C1C = {0, 0, fx, fy}, 1980 = fy << 16 | fx (u16), 1984 =
 * 0x10000} at (x, y), (x, y + h), (x + w, y + h), (x + w, y), END (imm= words). After it (not judged: the callback's last draw):
 * 0A70 = 1, 0A74 = 1, the surface 0x012B25B0, the same viewport again, 1FEC = 1, 1FD8 = 1, [view+0x9C8] =
 * view+0x994 (memory only). RE: tmp\audit\native\r3\rt1c\d77AED0.txt.
 */
/*
 * Bucket 0x12 (NATIVE_RE §16h): OPD 0x00EF7B90 = 00774700(records, n) directly, the RT downsample / edge-fill pass.
 * S = [[rec0+8]+0x10], G = 0x012C5DB0, P = the pool 0x012B2160, K = 0x007746C8 (floats), z = [S+0x48].
 * Memory only before any word: the projection globals 0x012C6084..90 and the quad mapping 0x012C6044..6060
 * (t1 / t2 = tanf([S+0x10] / [S+0x14] * 0.5) (00B6CDE8, run lifted on a copy): [6054] = (-t1 - t1) / w, [6058] = t1,
 * [605C] = (-t2 - t2) / h, [6060] = t2; [6044] = (x + w - x) * r (r = vrefp(w) and 3 vnmsubfp / vmaddfp Newton steps
 * against 2.0), [6048] = x, [604C] / [6050] the same for h / y).
 * The pool check: need = w h + ([G+4] ? (w h >> 4) + 0x80 : 0) + ([G+0x38] ? w h + 0x80 : 0) + 0x80 against
 * max([P+4] - ([P+8] + [P+0xC]), 0) (u32): too big -> no words. Then 0310 / 0304 / 0A70 / 0A74 = 0; c28 = {0, 0,
 * [6044] / 4, [604C] / 4} with MSAA (([0x012B25BC] >> 12) & 0xF), else 0; VP [0x00FE8800]; formats(0, 0, 0).
 * 007703D0 (x != 0 only): FP [0x00FCAA74]; two edge strips of width x (left at 0, right at w + x): viewport (0A00 /
 * 0A04, 0394 / 0398 = 0 / z, 0A20..0A3C), scissor 08C0 / 08C4, c6 (left only), 1714 = 0 and an immediate TRIANGLE
 * {1C00..1C0C} = {0, -h, 0, 1}, {0, h, 0, 1}, {2x, h, 0, 1} (sext16 x / h).
 * [G+4] != 0: the downsample chain 00771D68 / 007727B8: unsupported (not judged).
 * 00771380(S, [G+0x170], 0x012B2934 copy, 0x012B2854 copy with [2] | 0x1000 & ~0xF00000, [5] = 0x0101 formats, 0, w,
 * 0, h): the surface [G+0x170]; viewport / scissor / c6 for (0, 0, w, h); unit 0 = 0x012B2934 (against the context
 * cache), unit 1 = the 0x012B2854 copy, unit 2 = 0x012C5D90 (cached), 1A7C = 0, unit 3 = the 0x012B2934 copy (inline
 * 1A00 + 0x20 u (7 words) / 1840 + 4 u; units 1 / 3 always, their caches -> 0); FP [0x00FCAA40 + 4 ([G+8] + 0x5D)];
 * 0076FC98: 1714 = 0, an immediate QUAD {1C10..1C1C} = {A0 u + B0, A1 v + B1, A2 u + B2, A3 v + B3}, 1980 = v << 16 |
 * u, 1984 = 0x10000 at (0, 0), (0, h), (w, h), (w, 0).
 * [G+0x38] != 0: 00773910: c28 = 0, VP, unit 0 = [G+0x170]+0x54 with [5] = 0x0202 formats (00B9C340, cache -> 0);
 * 007403A4(w, h, fmt 3, P) a pool texture (16-aligned w / h, pitch 64-aligned, 128-aligned start; no room: EA 0)
 * and its surface (00B7DA10 of the stack block); viewport / scissor / c6 for (0, 0, w, h); FP [0x00FCABDC]; a QUAD
 * {0, 0, X, Y} at (x, y), (x, y + h), (x + w, y + h), (x + w, y), 1980 the u16 corner, 1984 = 0x10000; 1FD8 = 1;
 * unit 0 = the pool texture; the surface [G+0x174]; viewport / scissor / c6 at (x, y, w, h); FP [0x00FCABE0]; a QUAD
 * {0, 0, X, Y} at (0, 0), (0, h), (w, h), (w, 0). [G+0x84] = [G+0x174] (or [G+0x170] without 0x38) + 0x54 (memory).
 * After the last draw (not judged): 0A70 / 0A74 = 1, 0310 = 0, the surface 0x012B25B0, the viewport (x, y, w, h),
 * c6; the S+0x180 matrix and the rectangle into G (memory).
 * RE: tmp\audit\native\r3\rt12\d774700.txt, d007703D0.txt, d00771380.txt, d0076FC98.txt, d00773910.txt,
 * d007403A4.txt, d00B9C340.txt, d00BAAB78.txt.
 */
/*
 * Bucket 0x11 (NATIVE_RE §16j): OPD 0x00EF7A88 = 00738BC0(records, n) directly (n unused), the full-screen resolve quad.
 * obj = [rec0+4]; K = 0x00738BA4 (+0 / +4 the FP vector constants, +8 k = 0.5, +0xC -0.5, +0x10 the shift 16, +0x14 the
 * sign mask). Gate: [0x012B1F60] != 0 -> no words. 1D70 = 0; (006E5780 is a no-op) the FP-constant vector
 * {((b - a) / -(a b)) [K], [K+4] / a, [K+4] / b, 1.0} (a / b = [obj+0] / [obj+4]) patched into slot 6 of FPs
 * [0x00FCAA40 + 0x70] / [0x00FCAA40 + 0x1F8] when their [fp+0x14] > 5 (memory only); FP [0x00FCAA40 + 0x1F8] (00B79884);
 * the surface inline from 0x012B2800 (00B7DA10's words of 0x012B27FC); formats(0, 0, 0); VP [0x00FE8420]; the viewport
 * inline (lvlx / lvrx obj+0x20 / 24 / 30 / 34 = x / y / w / h, vcfux, vmaddfp k + -0): 0A00 / 0A04 = w / h << 16 | x / y,
 * 0394 = 0, 0398 = 1.0, 0A20 / 0A24 = x / y + w / h k, 0A28 / 0A2C = 0, 0A30 = w k, 0A34 = h k ^ sign, 0A38 = 1.0,
 * 0A3C = 0; c6 = {w k, h k, w k, h k}; the scissor 08C0 / 08C4 = the 0A00 / 0A04 words; 0A74 / 0A70 / 0310 = 0,
 * 0324 = 0x01010101, 0370 = 0xFFF0; unit 1 = 0x012B2954 inline (1A20..1A38, 1844; always, the cache gctx+0x20 -> 0);
 * 1714 x3 = 0, BEGIN QUADS, 4 x {1510..1518 = {X, Y, X2}, 1500..1508 = {u, v, 0}} at (x0, y0), (x0, y1), (x1, y1),
 * (x1, y0), END (imm= words). With MSAA (([0x012B25BC] >> 12) & 0xF): x' = x << 1, w' = w << 1, c23 = k, c24 = [K+0xC];
 * else x' = x, w' = w, c23 = c24 = 0: X(x0) = x' + c24, X2(x0) = x' + c23, X(x1) = X(x0) + w', X2(x1) = (w' + x') + c23,
 * Y(y0) = y, Y(y1) = (h + y) (u32 adds, vcfux), u / v = 0 or w / h (unscaled). After it (not judged): 0A74 / 0A70 = 1,
 * the surface 0x012B26AC, the same viewport. RE: tmp\audit\native\r3\fl\d00738BC0.txt.
 */
#include "r3_native_moby.h"
#include <cmath>
#include <intrin.h>

void func_00B6CDE8(ppu_context* ctx);   /* f1 = tanf(f1) */
extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
inline double du(uint32_t hi, uint32_t lo) { const uint64_t u = (uint64_t)hi << 32 | lo; double d; memcpy(&d, &u, 8); return d; }

enum : uint32_t { RT_VIEW = 0x012C80A0u, RT_K = 0x00778958u };

/* 00B7DA10(gctx, S): the render surface; rd(off) = the u32 at S + off */
template <class Rd> void surface_rd(Ncs& s, Rd rd)
{
    static const uint8_t r200[8] = {0x04, 0x08, 0x0C, 0x10, 0x20, 0x40, 0x24, 0x14};
    for (uint32_t j = 0; j < 8; j++) s.reg[0x0200 + 4 * j] = rd(r200[j]);
    s.reg[0x022C] = rd(0x44);
    s.reg[0x0280] = rd(0x18); s.reg[0x0284] = rd(0x1C);
    s.reg[0x0288] = rd(0x28); s.reg[0x028C] = rd(0x2C);
    s.reg[0x02B8] = rd(0x4C);
    s.reg[0x1D88] = rd(0x50);
    s.reg[0x1D7C] = 0xFFFF0000u | (((rd(0xC) >> 12) & 0xF) != 0 ? 1u : 0u);
    s.reg[0x0194] = rd(0x30); s.reg[0x0198] = rd(0x48);
    s.reg[0x018C] = rd(0x34);
    s.reg[0x01B4] = rd(0x38); s.reg[0x01B8] = rd(0x3C);
}
void surface(Ncs& s, uint32_t S) { surface_rd(s, [S](uint32_t o) { return ld32(S + o); }); }

/* the per-entry block of 00778978 (0077909C..00779304) */
void entry_setup(Ncs& s, uint32_t e)
{
    surface(s, e + 0x124);
    const uint32_t sh = ld32(RT_K) & 31, w = ld16(e + 0xF0), h = ld16(e + 0xF2);
    const float k = fu(ld32(RT_K + 4));
    s.reg[0x0A00] = w << sh;
    s.reg[0x0A04] = h << sh;
    s.reg[0x0394] = 0;
    s.reg[0x0398] = 0x3F800000u;
    const float sw = (float)w * k, sy = (float)h * k;   /* vcfux exact for u16, vmaddfp + -0: one rounding */
    s.reg[0x0A20] = uf(sw);
    s.reg[0x0A24] = uf(sy);
    s.reg[0x0A28] = 0;
    s.reg[0x0A2C] = 0;
    s.reg[0x0A30] = uf(sw);
    s.reg[0x0A34] = uf(sy) ^ ld32(RT_K + 8);
    s.reg[0x0A38] = 0x3F800000u;
    s.reg[0x0A3C] = 0;
    s.reg[0x08C0] = w << 16;
    s.reg[0x08C4] = h << 16;
    s.reg[0x1D94] = 1;
    for (uint32_t j = 0; j < 4; j++) s.cst(8 + j, ld32(e + 4 * j), ld32(e + 0x10 + 4 * j), ld32(e + 0x20 + 4 * j), ld32(e + 0x30 + 4 * j));
    /* polygon offset: fmuls, fsel(t, t, f30), frsp, fsel(frsp(t - f29), f29, t), fsubs, fmadds, fadds */
    const double f30 = du(ld32(RT_K + 0x10), ld32(RT_K + 0x14)), f29 = du(ld32(RT_K + 0x18), ld32(RT_K + 0x1C));
    float t = fu(ld32(e + 0xBC)) * fu(ld32(RT_K + 0xC));
    t = t >= 0.0f ? t : (float)f30;
    t = (float)((double)t - f29) >= 0.0f ? (float)f29 : t;
    const float a0 = fu(ld32(RT_VIEW + 0x91C)), a1 = fu(ld32(RT_VIEW + 0x920)), b0 = fu(ld32(RT_VIEW + 0x924)), b1 = fu(ld32(RT_VIEW + 0x928));
    const float fa = std::fmaf(t, a1 - a0, a0), fb = std::fmaf(t, b1 - b0, b0);
    s.reg[0x0A78] = uf(fb);
    s.reg[0x0A7C] = uf(fa + fa);
}

uint32_t vp_bytes(uint32_t p) { return p ? 0x600u + 16u * ld16(p) + 0x20u * ld16(p + 0x16) : 0x600u; }

} // namespace

bool rt_shadow_19(ppu_context* /*ctx*/, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    s.reg[0x1834] = 0x900;
    s.reg[0x0324] = 0; s.reg[0x0370] = 0;
    s.reg[0x0A70] = 1;
    s.reg[0x0308] = 0x206; s.reg[0x030C] = ld32(RT_VIEW + 0x92C);
    s.reg[0x0A68] = 1;
    s.reg[0x1D8C] = 0xFFFFFFFFu;
    if (!n) return true;
    moby::Leaf L(s);
    if (!L.start()) { s.unsupported = true; return false; }
    L.worst = 0x400;
    const uint32_t mats = ld32(0x012B6500u);
    uint32_t prev_entry = 0, prev_loc = ~0u, prev_a = ~0u, prev_mat = ~0u, prev_md = ~0u, prev_base = ~0u, base = ~0u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, S = ld32(rec + 8), entry = ld32(S + 8), inst = ld32(S + 4);
        const uint32_t mesh = ld32(rec + 4), matid = ld16(mesh + 8), mat = mats + matid * 0x80, md = ld8(mesh + 0xD);
        const uint32_t a = ld8(mat + 0x21) == 0 ? 1u : 0u;
        const uint32_t fpv = ld32(a ? 0x00FCAA74u : 0x00FCABA0u);
        L.worst += 0x800 + 0x40 + 0x200;
        if (a != prev_a || md != prev_md) L.worst += 0x100 + vp_bytes(ld32(0x00FE8400u + 4 * ((a ? 0x9Au : 0x9Eu) + md)));
        if (a != prev_a && (ld32(fpv + 0x14) != 0 || ld32(fpv + 0xC) == 0)) L.slack += 0x4000;   /* FP ring copy */
        const int room = L.room_ok();
        if (room == 0) return true;
        if (room < 0) { s.unsupported = true; return false; }
        if (entry != prev_entry) {
            prev_entry = entry;
            entry_setup(s, entry);
        }
        const uint32_t loc = ld32(inst + 0x14) >> 31;
        if (loc != prev_loc) {
            prev_loc = loc;
            const uint32_t b = loc << 31;
            s.reg[0x1680] = b; s.reg[0x1684] = b + 8; s.reg[0x1688] = b + 0xC;
            s.reg[0x168C] = b + 0x10; s.reg[0x1690] = b + 0x14; s.reg[0x1694] = b + 0x18;
        }
        s.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0 ? 1u : 0u;
        if (a != prev_a) {
            prev_a = a;
            s.fp(fpv);
            s.reg[0x0304] = a ? 0u : 1u;
            base = a ? 0x9Au : 0x9Eu;
        }
        if (!a && matid != prev_mat) {
            prev_mat = matid;
            s.texture(0, ld32(mat));
        }
        if (md != prev_md || base != prev_base) {
            prev_md = md;
            prev_base = base;
            if (md == 0) s.formats(ld32(0x00CF5884u), ld32(0x00CF5880u), 3u >> a);
            else s.formats(ld32(0x00CF588Cu), ld32(0x00CF5888u), 0xFu >> a);
            s.vp(ld32(0x00FE8400u + 4 * (base + md)));
        }
        const uint32_t lb = ld8(mesh + 0xF);
        if (!lb) { s.unsupported = true; return false; }
        if (!L.ceb20(mesh, inst, lb - 1, false, -1)) { s.unsupported = true; return false; }
    }
    return true;
}

namespace {

enum : uint32_t { RT1A_FPS = 0x00FCAA40u, RT1A_VP = 0x00FE8800u };

/* 00779740(view, _, e, clear): the stencil mask of the record's rectangle */
void rt1a_stencil(Ncs& s, uint32_t view, uint32_t e, bool clr)
{
    s.reg[0x0A74] = 1; s.reg[0x183C] = 0; s.reg[0x0324] = 0; s.reg[0x0370] = 0;
    s.reg[0x032C] = 0xFF; s.reg[0x034C] = 0xFF;
    const uint32_t x = ld16(e + 0xE0), y = ld16(e + 0xE2), w = ld16(e + 0xE4), h = ld16(e + 0xE6);
    const bool same = w == ld16(e + 0xEC) && h == ld16(e + 0xEE);
    if (clr) {
        if (!same) {
            const uint32_t x4 = x & 0xFFFC, y4 = y & 0xFFFC;
            s.reg[0x08C0] = ((((x + w + 3) & 0xFFFC) - x4) << 16 & 0xFFFC0000u) | x4;
            s.reg[0x08C4] = ((((y + h + 3) & 0xFFFC) - y4) << 16 & 0xFFFC0000u) | y4;
        }
        s.reg[0x1D94] = 2;
    }
    s.reg[0x0328] = 1; s.reg[0x0348] = 1;
    s.reg[0x0330] = 0x207; s.reg[0x0334] = 0; s.reg[0x0338] = 0xFF;
    s.reg[0x0350] = 0x207; s.reg[0x0354] = 0; s.reg[0x0358] = 0xFF;
    s.vp(ld32(0x00FE843Cu));
    s.fp(ld32(0x00FCABF8u));
    s.formats(ld32(0x00CF582Cu), ld32(0x00CF5828u), 0xFFFFFFFFu);
    const bool mid = fu(ld32(e + 0xF8)) < fu(ld32(0x001AB8C8u)) || same || ld8(view + 0x93D) != 0;
    s.reg[0x033C] = 0x1E00; s.reg[0x0340] = mid ? 0x8507u : 0x1E00u; s.reg[0x0344] = mid ? 0x1E00u : 0x8507u;
    s.reg[0x035C] = 0x1E00; s.reg[0x0360] = mid ? 0x8508u : 0x1E00u; s.reg[0x0364] = mid ? 0x1E00u : 0x8508u;
    const uint32_t ib = ld32(0x012B34ACu);
    s.reg[0x181C] = ib & 0x1FFFFFFFu;
    s.reg[0x1820] = ib >> 31 | 0x10u;
    s.reg[0x1680] = ld32(e + 0x100);
    s.reg[0x1714] = 0;
    s.draw(0, ((ld32(0x012B34A4u) - 1) & 0xFF) + 1, false);   /* one 1824 word: first 0, count ((n - 1) << 24) */
    if (clr && !same) {
        s.reg[0x08C0] = (uint32_t)ld16(e + 0xEC) << 16 | ld16(e + 0xE8);
        s.reg[0x08C4] = (uint32_t)ld16(e + 0xEE) << 16 | ld16(e + 0xEA);
    }
    s.va_mask &= (uint16_t)~1u;
    s.reg[0x1740] = 2;
    s.reg[0x0A74] = 0; s.reg[0x183C] = 1; s.reg[0x0324] = 0x01010101u; s.reg[0x0370] = 0xFFF0;
}

float guest_tanf(ppu_context* ctx, float x)
{
    ppu_context c = *ctx;
    c.gpr[1] = ((uint32_t)ctx->gpr[1] - 0x400) & ~0xFu;
    c.fpr[1] = x;
    func_00B6CDE8(&c);
    while (g_trampoline_fn) { void (*t)(void*) = g_trampoline_fn; g_trampoline_fn = 0; t(&c); }
    return (float)c.fpr[1];
}

/* 00BAE0C8: the line through (f1, f3) and (f2, f4) */
void lin(float f1, float f2, float f3, float f4, float& a, float& b)
{
    a = (f4 - f3) / (f2 - f1);
    b = -std::fmaf(f1, a, -f3);
}

} // namespace

bool rt_shadow_1a(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    const uint32_t view = RT_VIEW;
    if ((ld32(0x012B1FE0u) & 0x100) || (ld32(0x012B1FDCu) & 2) == 0) return true;   /* 0073F9A8(0x100) */
    const uint32_t S = ld32(ld32(recs + 8) + 0x10);
    s.reg[0x0310] = 0; s.reg[0x0304] = 0; s.reg[0x0A70] = 0; s.reg[0x0A74] = 0; s.reg[0x1FEC] = 0;
    surface(s, 0x012B2754u);
    const uint32_t x = ld32(S + 0x20), y = ld32(S + 0x24), w = ld32(S + 0x30), h = ld32(S + 0x34);
    const float z = fu(ld32(S + 0x48)), k = fu(ld32(0x00B7DBD0u));
    s.reg[0x0A00] = w << 16 | x; s.reg[0x0A04] = h << 16 | y;
    s.reg[0x0394] = 0; s.reg[0x0398] = uf(z);
    const float wk = std::fmaf((float)w, k, -0.0f), hk = std::fmaf((float)h, k, -0.0f);
    s.reg[0x0A20] = uf((float)x + wk); s.reg[0x0A24] = uf((float)y + hk);
    s.reg[0x0A28] = 0; s.reg[0x0A2C] = 0;
    s.reg[0x0A30] = uf(wk); s.reg[0x0A34] = uf(hk) ^ ld32(0x00B7DBD4u);
    s.reg[0x0A38] = uf((z - 0.0f) * 1.0f); s.reg[0x0A3C] = 0;
    s.reg[0x08C0] = w << 16 | x; s.reg[0x08C4] = h << 16 | y;
    {
        const float k2 = fu(ld32(0x001AC5B8u)), a = std::fmaf((float)w, k2, -0.0f), b = std::fmaf((float)h, k2, -0.0f);
        s.cst(6, uf(a + 0.0f), uf(b + 0.0f), uf(a), uf(b));
    }
    const uint32_t aa = (ld32(0x012B25BCu) >> 12) & 0xF;
    const float half = fu(ld32(0x00779DECu));
    const float t1 = guest_tanf(ctx, fu(ld32(S + 0x10)) * half), t2 = guest_tanf(ctx, fu(ld32(S + 0x14)) * half);
    const float fw = (float)(double)w, fh = (float)(double)h, fx = (float)(double)x, fy = (float)(double)y;
    const float tk = t1 * fu(ld32(S + 0x160)), zero = fu(ld32(0x00779DE8u));
    float A[4], B[4];
    lin(zero, fw, tk + t1, tk - t1, A[0], B[0]);
    lin(zero, fh, t2, -t2, A[1], B[1]);
    lin(zero, fw, fx, fx + fw, A[2], B[2]);
    lin(zero, fh, fy, fy + fh, A[3], B[3]);
    s.formats(0, 0, 0);
    s.vp(ld32(RT1A_VP));
    s.cst(32, 0x3F800000u, 0, 0, 0); s.cst(33, 0, 0x3F800000u, 0, 0); s.cst(34, 0, 0, 0x3F800000u, 0);
    s.texture(0, aa ? 0x012B2974u : 0x012B2954u);
    s.cst(28, 0, 0, 0, 0);
    s.reg[0x1D90] = 0xFFFFFF; s.reg[0x1D94] = 0xF0;
    if (ld32(view + 0x938) == 0) s.reg[0x0380] = 1;
    s.reg[0x1ABC] = 0xFFFFFFFFu; s.reg[0x0310] = 1; s.reg[0x0314] = 0x10001; s.reg[0x0318] = 0x10001;
    s.reg[0x0320] = 0x80078007u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t e = ld32(recs + 0x10 * i + 4);
        if (ld8(view + 0x93C)) { s.reg[0x1FD8] = 1; s.reg[0x1D6C] = 0x4A0; s.reg[0x1D70] = 0; }
        if (ld32(view + 0x938) && aa) {
            if (ld16(e + 0xE4) * ld16(e + 0xE6) > ld32(view + 0x930)) {
                rt1a_stencil(s, view, e, true);
                s.reg[0x032C] = 0; s.reg[0x034C] = 0; s.reg[0x0348] = 0;
                s.reg[0x0330] = 0x201; s.reg[0x0334] = 0; s.reg[0x0338] = 0xFF;
                s.reg[0x0350] = 0x201; s.reg[0x0354] = 0; s.reg[0x0358] = 0xFF;
                s.reg[0x033C] = s.reg[0x0340] = s.reg[0x0344] = 0x1E00;
                s.reg[0x035C] = s.reg[0x0360] = s.reg[0x0364] = 0x1E00;
                s.vp(ld32(RT1A_VP));
            } else {
                s.reg[0x0328] = 0; s.reg[0x0348] = 0;
            }
        }
        const uint32_t sel = ld32(0x012B5210u) ? 0x6Bu : ld8(e + 0xF7) ? 0x6Cu : 0x6Au;
        s.texture(5, e + 0x104);
        s.fp(ld32(RT1A_FPS + 4 * sel));
        const uint32_t ex = ld16(e + 0xE0), ey = ld16(e + 0xE2), ew = ld16(e + 0xE4), eh = ld16(e + 0xE6);
        const uint32_t x0 = (ex - x) & 0xFFFF, y0 = (ey - y) & 0xFFFF, x1 = (ex + ew - x) & 0xFFFF, y1 = (ey + eh - y) & 0xFFFF;
        s.reg[0x1714] = 0;
        const uint32_t vx[4] = {x0, x0, x1, x1}, vy[4] = {y0, y1, y1, y0};
        for (uint32_t v = 0; v < 4; v++) {
            s.imm(0x1C10, uf(std::fmaf((float)vx[v], A[0], B[0])));
            s.imm(0x1C14, uf(std::fmaf((float)vy[v], A[1], B[1])));
            s.imm(0x1C18, uf(std::fmaf((float)vx[v], A[2], B[2])));
            s.imm(0x1C1C, uf(std::fmaf((float)vy[v], A[3], B[3])));
            s.imm(0x1980, vy[v] << 16 | vx[v]);
            s.imm(0x1984, 0x10000);
        }
        s.draw_arrays(8, nullptr, 0);
    }
    return true;
}

bool rt_shadow_1c(ppu_context* /*ctx*/, uint32_t /*bucket*/, uint32_t recs, uint32_t /*n*/, Ncs& s)
{
    const uint32_t view = RT_VIEW, S = ld32(ld32(recs + 8) + 0x10);
    s.reg[0x1FEC] = 0; s.reg[0x0310] = 0; s.reg[0x0304] = 0; s.reg[0x0A70] = 0; s.reg[0x0A74] = 0;
    const uint32_t x = ld32(S + 0x20), y = ld32(S + 0x24), w = ld32(S + 0x30), h = ld32(S + 0x34), sh = ld32(0x00410C10u) & 31;
    const float k = fu(ld32(0x00410C14u)), wk = std::fmaf((float)w, k, -0.0f), hk = std::fmaf((float)h, k, -0.0f);
    auto viewport = [&] {
        s.reg[0x0A00] = w << sh | x; s.reg[0x0A04] = h << sh | y;
        s.reg[0x0394] = 0; s.reg[0x0398] = ld32(S + 0x48);
        s.reg[0x0A20] = uf((float)x + wk); s.reg[0x0A24] = uf((float)y + hk);
        s.reg[0x0A28] = 0; s.reg[0x0A2C] = 0;
        s.reg[0x0A30] = uf(wk); s.reg[0x0A34] = uf(hk) ^ ld32(0x00410C18u);
        s.reg[0x0A38] = ld32(S + 0x48); s.reg[0x0A3C] = 0;
    };
    surface(s, view + 0x940);
    viewport();
    s.reg[0x08C0] = w << 16 | x; s.reg[0x08C4] = h << 16 | y;
    s.cst(6, uf(wk), uf(hk), uf(wk), uf(hk));
    s.cst(28, 0, 0, 0, 0);
    s.vp(ld32(0x00FE8800u));
    s.formats(0, 0, 0);
    s.texture(0, ld32(view + 0x9C8));
    s.fp(ld32(0x00FCABF4u));
    s.reg[0x1714] = 0;
    {
        const float fx0 = (float)x, fy0 = (float)y, fx1 = fx0 + (float)w, fy1 = fy0 + (float)h;
        const float px[4] = {fx0, fx0, fx1, fx1}, py[4] = {fy0, fy1, fy1, fy0};
        const uint32_t pk[4] = {0, h << 16, h << 16 | (w & 0xFFFF), w & 0xFFFF};
        for (uint32_t v = 0; v < 4; v++) {
            s.imm(0x1C10, 0); s.imm(0x1C14, 0); s.imm(0x1C18, uf(px[v])); s.imm(0x1C1C, uf(py[v]));
            s.imm(0x1980, pk[v]); s.imm(0x1984, 0x10000);
        }
    }
    s.draw_arrays(8, nullptr, 0);
    s.reg[0x0A70] = 1; s.reg[0x0A74] = 1;
    surface(s, 0x012B25B0u);
    viewport();
    s.reg[0x1FEC] = 1; s.reg[0x1FD8] = 1;
    return true;
}

namespace {

enum : uint32_t { RT12_G = 0x012C5DB0u, RT12_P = 0x012B2160u, RT12_K = 0x007746C8u, RT12_FPS = 0x00FCAA40u };

/* the viewport (00B7DBD8's words, inline): w / h << 16 | x / y, z, the centre and half size */
void rt12_viewport(Ncs& s, uint32_t x, uint32_t y, uint32_t w, uint32_t h, float cx, float cy, float kw, float kh, uint32_t z)
{
    s.reg[0x0A00] = w << 16 | x; s.reg[0x0A04] = h << 16 | y;
    s.reg[0x0394] = 0; s.reg[0x0398] = z;
    s.reg[0x0A20] = uf(cx); s.reg[0x0A24] = uf(cy);
    s.reg[0x0A28] = 0; s.reg[0x0A2C] = 0;
    s.reg[0x0A30] = uf(kw); s.reg[0x0A34] = uf(kh) ^ 0x80000000u;
    s.reg[0x0A38] = z; s.reg[0x0A3C] = 0;
}

/* an inline texture unit: 1A00 + 0x20 u = 7 words, 1840 + 4 u = the 8th */
void rt12_unit(Ncs& s, uint32_t u, const uint32_t* d)
{
    for (uint32_t j = 0; j < 7; j++) s.reg[0x1A00 + 0x20 * u + 4 * j] = d[j];
    s.reg[0x1840 + 4 * u] = d[7];
}

void rt12_unit_ea(Ncs& s, uint32_t u, uint32_t ea)
{
    uint32_t d[8];
    for (uint32_t j = 0; j < 8; j++) d[j] = ld32(ea + 4 * j);
    rt12_unit(s, u, d);
}

/* vmaddfp: a NaN made from non-NaN inputs is the VMX default NaN 0x7FC00000 (x86: 0xFFC00000) */
float vmadd(float a, float b, float c)
{
    const float r = std::fmaf(a, b, c);
    return std::isnan(r) && !std::isnan(a) && !std::isnan(b) && !std::isnan(c) ? fu(0x7FC00000u) : r;
}

/* 1714 = 0, BEGIN QUADS, 4 x {1C10..1C1C, 1980, 1984 = 0x10000}, END */
void rt12_quad(Ncs& s, const float (*v)[4], const uint32_t* pk)
{
    s.reg[0x1714] = 0;
    for (uint32_t i = 0; i < 4; i++) {
        for (uint32_t j = 0; j < 4; j++) s.imm(0x1C10 + 4 * j, uf(v[i][j]));
        s.imm(0x1980, pk[i]); s.imm(0x1984, 0x10000);
    }
    s.draw_arrays(8, nullptr, 0);
}

} // namespace

bool rt_shadow_12(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t /*n*/, Ncs& s)
{
    const uint32_t S = ld32(ld32(recs + 8) + 0x10), G = RT12_G, P = RT12_P, K = RT12_K;
    const uint32_t x = ld32(S + 0x20), y = ld32(S + 0x24), w = ld32(S + 0x30), h = ld32(S + 0x34), z = ld32(S + 0x48);
    const float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
    const float half = fu(ld32(K + 8));
    const float t1 = guest_tanf(ctx, fu(ld32(S + 0x10)) * half), t2 = guest_tanf(ctx, fu(ld32(S + 0x14)) * half);
    float A[4], B[4];
    A[0] = (-t1 - t1) / fw; B[0] = t1;
    A[1] = (-t2 - t2) / fh; B[1] = t2;
    {
        const float two = fu(ld32(K + 0xC));
        auto nr = [&](float d, float o) {   /* vrefp + 3 Newton steps, then (o + d - o) r */
            float r = 1.0f / d;
            for (int i = 0; i < 3; i++) r = std::fmaf(r, -std::fmaf(r, d, -two), -0.0f);
            return std::fmaf(r, (o + d) - o, -0.0f);
        };
        A[2] = nr(fw, fx); B[2] = fx;
        A[3] = nr(fh, fy); B[3] = fy;
    }
    /* the pool check */
    const uint32_t wh = w * h, g4 = ld32(G + 4), g38 = ld32(G + 0x38);
    const uint32_t need = wh + (g4 ? (wh >> 4) + 0x80 : 0) + (g38 ? wh + 0x80 : 0) + 0x80;
    const int64_t room = (int64_t)ld32(P + 4) - (int64_t)(uint32_t)(ld32(P + 8) + ld32(P + 0xC));
    if (need > (uint32_t)(room > 0 ? room : 0)) return true;
    if (g4) { s.unsupported = true; return false; }   /* 00771D68 / 007727B8: not modelled */
    s.reg[0x0310] = 0; s.reg[0x0304] = 0; s.reg[0x0A70] = 0; s.reg[0x0A74] = 0;
    if ((ld32(0x012B25BCu) >> 12) & 0xF) {
        const float q = fu(ld32(K + 0x14));
        s.cst(28, 0, 0, uf(A[2] * q), uf(A[3] * q));
    } else {
        s.cst(28, 0, 0, ld32(K + 0x10), ld32(K + 0x10));
    }
    s.vp(ld32(0x00FE8800u));
    s.formats(0, 0, 0);
    /* 007703D0: the edge strips */
    if (x != 0) {
        s.fp(ld32(0x00FCAA74u));
        const float k = fu(ld32(0x007703C0u)), hx = fx * k, hh = fh * k;
        const float xs = (float)(int16_t)x, hs = (float)(int16_t)h, nhs = (float)(0 - (int32_t)(int16_t)h);   /* vsubuwm, vcfsx: +0 for h = 0 */
        auto tri = [&] {
            s.reg[0x1714] = 0;
            const float v[3][4] = {{0, nhs, 0, 1.0f}, {0, hs, 0, 1.0f}, {xs + xs, hs, 0, 1.0f}};
            for (uint32_t i = 0; i < 3; i++)
                for (uint32_t j = 0; j < 4; j++) s.imm(0x1C00 + 4 * j, uf(v[i][j]));
            s.draw_arrays(5, nullptr, 0);
        };
        rt12_viewport(s, 0, y, x, h, hx, fy + hh, hx, hh, z);
        s.reg[0x08C0] = x << 16; s.reg[0x08C4] = h << 16 | y;
        s.cst(6, uf(hx), uf(hh), uf(hx), uf(hh));
        tri();
        rt12_viewport(s, w + x, y, x, h, (float)(w + x) + hx, fy + hh, hx, hh, z);
        s.reg[0x08C0] = x << 16 | (w + x); s.reg[0x08C4] = h << 16 | y;
        tri();
    }
    uint32_t tex1[8], tex2[8];
    for (uint32_t j = 0; j < 8; j++) { tex1[j] = ld32(0x012B2934u + 4 * j); tex2[j] = ld32(0x012B2854u + 4 * j); }
    tex2[2] = (tex2[2] | 0x1000) & ~0x00F00000u;
    tex2[5] = (tex2[5] & 0xF0F0FFFFu) | 0x01010000u;
    /* 00771380 */
    {
        surface(s, ld32(G + 0x170));
        const float kw = (float)w * 0.5f, kh = (float)h * 0.5f;
        rt12_viewport(s, 0, 0, w, h, kw, kh, kw, kh, z);
        s.reg[0x08C0] = w << 16; s.reg[0x08C4] = h << 16;
        s.cst(6, uf(kw), uf(kh), uf(kw), uf(kh));
        if (s.tex[0] != 0x012B2934u) { rt12_unit_ea(s, 0, 0x012B2934u); s.tex[0] = 0x012B2934u; }
        rt12_unit(s, 1, tex2); s.tex[1] = 0;
        if (s.tex[2] != 0x012C5D90u) { rt12_unit_ea(s, 2, 0x012C5D90u); s.tex[2] = 0x012C5D90u; }
        s.reg[0x1A7C] = 0;
        rt12_unit(s, 3, tex1); s.tex[3] = 0;
        s.fp(ld32(RT12_FPS + ((ld32(G + 8) + 0x5D) << 2)));
        const float u0 = 0, u1 = (float)(w & 0xFFFF), v0 = 0, v1 = (float)(h & 0xFFFF);
        const float uu[4] = {u0, u0, u1, u1}, vv[4] = {v0, v1, v1, v0};
        float v[4][4];
        uint32_t pk[4];
        for (uint32_t i = 0; i < 4; i++) {
            v[i][0] = vmadd(A[0], uu[i], B[0]); v[i][1] = vmadd(A[1], vv[i], B[1]);
            v[i][2] = vmadd(A[2], uu[i], B[2]); v[i][3] = vmadd(A[3], vv[i], B[3]);
            pk[i] = (uint32_t)vv[i] << 16 | (uint32_t)uu[i];
        }
        rt12_quad(s, v, pk);
    }
    const float kw = fw * 0.5f, kh = fh * 0.5f;
    /* 00773910 */
    if (g38) {
        s.cst(28, 0, 0, 0, 0);
        s.vp(ld32(0x00FE8800u));
        {
            uint32_t d[8];
            const uint32_t e = ld32(G + 0x170) + 0x54;
            for (uint32_t j = 0; j < 8; j++) d[j] = ld32(e + 4 * j);
            d[5] = (d[5] & 0xF0F0FFFFu) | 0x02020000u;
            rt12_unit(s, 0, d); s.tex[0] = 0;
        }
        /* 007403A4(w, h, 3, P) */
        const uint32_t w16 = (w + 15) & ~15u, h16 = (h + 15) & ~15u;
        auto lg = [](uint32_t v) { unsigned long i; return _BitScanReverse(&i, v) ? (uint32_t)i : 0xFFFFFFFFu; };
        const uint32_t pitch = (w16 + 0x3F) & ~0x3Fu, size = (pitch * h16 + 0x7F) & ~0x7Fu;
        const uint32_t start = (ld32(P + 8) + 0x7F) & ~0x7Fu, end = start + size;
        const uint32_t addr = end <= ld32(P + 4) - ld32(P + 0xC) ? ld32(P) + start : 0;
        const uint32_t off = addr - ld32(0x012D6F50u);
        const uint32_t texA[8] = {off, 0x1E129, 0x730303, 0x80000000u, 0xAAFF, 0x02022000, w << 16 | h, pitch | 0x100000};
        uint32_t sa[0x15];
        sa[1] = ((w + 15) << 16) & 0xFFF00000u; sa[2] = ((h + 15) << 16) & 0xFFF00000u;
        sa[3] = lg(h16) << 24 | lg(w16) << 16 | 0x129;
        for (uint32_t j = 4; j < 8; j++) sa[j] = pitch;
        for (uint32_t j = 8; j < 12; j++) sa[j] = off;
        for (uint32_t j = 12; j < 16; j++) sa[j] = 0xFEED0000u;
        sa[0x10] = off; sa[0x11] = 0x40; sa[0x12] = 0xFEED0000u; sa[0x13] = 0; sa[0x14] = h16; sa[0] = 0;
        surface_rd(s, [&sa](uint32_t o) { return sa[o / 4]; });
        rt12_viewport(s, 0, 0, w, h, kw, kh, kw, kh, z);
        s.reg[0x08C0] = w << 16; s.reg[0x08C4] = h << 16;
        s.cst(6, uf(kw), uf(kh), uf(kw), uf(kh));
        s.fp(ld32(RT12_FPS + 0x19C));
        const uint32_t pk[4] = {0, h << 16, h << 16 | (w & 0xFFFF), w & 0xFFFF};
        {
            const float x1 = fx + fw, y1 = fy + fh;
            const float v[4][4] = {{0, 0, fx, fy}, {0, 0, fx, y1}, {0, 0, x1, y1}, {0, 0, x1, fy}};
            rt12_quad(s, v, pk);
        }
        s.reg[0x1FD8] = 1;
        rt12_unit(s, 0, texA); s.tex[0] = 0;
        surface(s, ld32(G + 0x174));
        rt12_viewport(s, x, y, w, h, fx + kw, fy + kh, kw, kh, z);
        s.reg[0x08C0] = w << 16 | x; s.reg[0x08C4] = h << 16 | y;
        s.cst(6, uf(kw), uf(kh), uf(kw), uf(kh));
        s.fp(ld32(RT12_FPS + 0x1A0));
        {
            const float v[4][4] = {{0, 0, 0, 0}, {0, 0, 0, fh}, {0, 0, fw, fh}, {0, 0, fw, 0}};
            rt12_quad(s, v, pk);
        }
    }
    /* after the last draw: not judged */
    s.reg[0x0A70] = 1; s.reg[0x0A74] = 1; s.reg[0x0310] = 0;
    surface(s, 0x012B25B0u);
    rt12_viewport(s, x, y, w, h, fx + kw, fy + kh, kw, kh, z);
    s.cst(6, uf(kw), uf(kh), uf(kw), uf(kh));
    return true;
}

bool rt_shadow_11(ppu_context* /*ctx*/, uint32_t /*bucket*/, uint32_t recs, uint32_t /*n*/, Ncs& s)
{
    enum : uint32_t { K = 0x00738BA4u };
    if (ld32(0x012B1F60u) != 0) return true;
    const uint32_t obj = ld32(recs + 4);
    s.reg[0x1D70] = 0;
    s.fp(ld32(0x00FCAA40u + 0x1F8));
    surface(s, 0x012B27FCu);
    s.formats(0, 0, 0);
    s.vp(ld32(0x00FE8400u + 0x20));
    const uint32_t x = ld32(obj + 0x20), y = ld32(obj + 0x24), w = ld32(obj + 0x30), h = ld32(obj + 0x34), sh = ld32(K + 0x10) & 31;
    const float k = fu(ld32(K + 8)), fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
    const float wk = std::fmaf(fw, k, -0.0f), hk = std::fmaf(fh, k, -0.0f);
    const uint32_t vx = w << sh | x, vy = h << sh | y;
    auto viewport = [&] {
        s.reg[0x0A00] = vx; s.reg[0x0A04] = vy;
        s.reg[0x0394] = 0; s.reg[0x0398] = 0x3F800000u;
        s.reg[0x0A20] = uf(fx + wk); s.reg[0x0A24] = uf(fy + hk);
        s.reg[0x0A28] = 0; s.reg[0x0A2C] = 0;
        s.reg[0x0A30] = uf(wk); s.reg[0x0A34] = uf(hk) ^ ld32(K + 0x14);
        s.reg[0x0A38] = 0x3F800000u; s.reg[0x0A3C] = 0;
    };
    viewport();
    s.cst(6, uf(wk), uf(hk), uf(wk), uf(hk));
    s.reg[0x08C0] = vx; s.reg[0x08C4] = vy;
    s.reg[0x0A74] = 0; s.reg[0x0A70] = 0; s.reg[0x0310] = 0;
    s.reg[0x0324] = 0x01010101u; s.reg[0x0370] = 0xFFF0u;
    rt12_unit_ea(s, 1, 0x012B2954u); s.tex[1] = 0;
    s.reg[0x1714] = 0;
    {
        const bool aa = ((ld32(0x012B25BCu) >> 12) & 0xF) != 0;
        const uint32_t xs = aa ? x << 1 : x, ws = aa ? w << 1 : w;
        const float c23 = aa ? k : 0.0f, c24 = aa ? fu(ld32(K + 0xC)) : 0.0f, fxs = (float)xs;
        const float X0 = fxs + c24, X0b = fxs + c23, X1 = X0 + (float)ws, X1b = (float)(ws + xs) + c23;
        const float Y0 = fy, Y1 = (float)(h + y);
        const float X[4] = {X0, X0, X1, X1}, X2[4] = {X0b, X0b, X1b, X1b}, Y[4] = {Y0, Y1, Y1, Y0};
        const float U[4] = {0, 0, fw, fw}, V[4] = {0, fh, fh, 0};
        for (uint32_t v = 0; v < 4; v++) {
            s.imm(0x1510, uf(X[v])); s.imm(0x1514, uf(Y[v])); s.imm(0x1518, uf(X2[v]));
            s.imm(0x1500, uf(U[v])); s.imm(0x1504, uf(V[v])); s.imm(0x1508, 0);
        }
    }
    s.draw_arrays(8, nullptr, 0);
    s.reg[0x0A74] = 1; s.reg[0x0A70] = 1;
    surface(s, 0x012B26ACu);
    viewport();
    return true;
}

} // namespace r3nv
