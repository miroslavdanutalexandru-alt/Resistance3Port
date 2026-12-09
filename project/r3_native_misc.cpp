/*
 * R3_NATIVE: the instanced FIXED-GEOMETRY record-run callbacks, buckets 0xB and 0x40 (NATIVE_RE §14.12; R3_BUCKET_MAP.md).
 * 0xB is the R3 port of R2's bucket 9 (r2_native_fixed.cpp on wip/r2-native-misc, NATIVE_RE §13); 0x40 is its
 * conditional-render variant. Data block X = 0x012C5880, materials [0x012B6500], FP table 0x00FCAA40, VP table 0x00FE8400.
 *   0076B3F8  0xB   0304 = 0, 0A74 = 1, 0310 = 0; formats ([0x00CF58D4], [0x00CF58D0], mask 3); c52..83 = 32 rows at
 *                   0x012C5930 (00BAA2A0); c25..27 = 12 words at [rec0+0xC]; c45 = (2^-15, 2^-10, 2^-5, 2^-10); FP [+0xBF4]
 *   0076B9C8  0x40  00761230(1, 1, 0) (units 6 / 5 / 13), 0304 = 0, 0A74 = 1, 0310 = 0, gate [[0x00F1F070]+0x1C]:
 *                   0A6C = 0x202, 0A70 = 0, else 0A70 = 1; formats (mask ~0); c52..83; c45; c51 = 0085C1E0's first
 *                   output (lifted, copied context); FP [+0xB58]; no c25..27
 *   per record (stride 0x10) while i != n, after the FIFO room check (stop when room < 0x8000):
 *     r = u16 rec+2; (r & 0xF00) != previous: VP [VPTAB + 4 * (0x94 (0xB) / 0x92 (0x40) + ((r >> 8) & 1))]
 *     p = [X] + (r & 0xFF) * 0x80: 1680 = p[0], 1684 = p[0] + 8, 181C = p[1] & 0x1FFFFFFF, 1820 = p[1] >> 31 | 0x10
 *     mat = [0x012B6500] + u16(p+0xE) * 0x80: 183C = !(mat.b23 & 2), tex 0 = mat[0] (inline 1A00 / 1840 unless cached)
 *     leaf (list [rec+4], n_i [rec+8], cnt p[2], f1 = lfs p+0x10, k0 = the earlier records' n_i):
 *   0076A8C0 (0xB), per 8-byte instance {mtx, w} (k = k0 + j): c46..49 = 16 words at mtx, c50 = (f1, 0, 0, w),
 *     idx = k < [X+0x9C] ? [X+0xA0] + k : 0; idx != 0: 17C8 = 1 before / 1800 = (idx<<4) + 0x1000 | 0x01000000 after
 *     the draw; DRAW_INDEX_ARRAY TRIANGLES 0..cnt (0076A77C); instances 2.. re-check the room, copy the first packet
 *   0076AE20 (0x40), per instance: 1688 = [mtx+0x2C], c46..49, c50, NOP, 1E98 = idx ? 0x02000000 | ((idx<<4) + 0x1000)
 *     : 0x01001000 (render conditionally on the instance's report), the draw; after the last one NOP, 1E98 = 0x01001000
 *   epilogues (after the last draw, not judged): 183C = 1, formats bits >= 3 -> 2 (0x40: also 0A70 = 1, 0A6C = 0x203)
 * The room is modelled at the start only (a room check that fails later stops the guest early: TRUNC in the oracle).
 * n_i == 0 makes the leaf walk past the list until the room check fails: unsupported.
 * RE: tmp\audit\native\r3\misc\dis_fixed*.txt (0076B3F8, 0076B9C8, 0076A8C0, 0076AE20, 0076A77C, 00761230, 0085C1E0).
 */
#include "r3_native_ncs.h"

void func_0085C1E0(ppu_context* ctx);   /* (r3 base, r4 out0, r5 out1): two vec4s from the light state (pure leaf) */

namespace r3nv {

namespace {

constexpr uint32_t X = 0x012C5880u, FPTAB = 0x00FCAA40u, VPTAB = 0x00FE8400u;

/* lfs / stfs through the host's float -> double -> float (the lifted code's ctx->fpr): a signalling NaN comes back
   quiet, everything else bit-exact */
uint32_t fq(uint32_t u)
{
    return ((u & 0x7F800000u) == 0x7F800000u && (u & 0x3FFFFFu) && !(u & 0x400000u)) ? u | 0x400000u : u;
}

/* [0x012D70A4] & ~0xF  -  ([[0x012D7090 + 4 * [0x012B1FD8]] + 8] + 0xF) & ~0xF, clamped at 0 (as int32) */
uint32_t room()
{
    const uint32_t c = ld32(0x012D7090u + 4 * ld32(0x012B1FD8u));
    const int32_t r = (int32_t)((ld32(FIFO_LIMIT) & ~0xFu) - ((ld32(c + 8) + 0xFu) & ~0xFu));
    return r < 0 ? 0u : (uint32_t)r;
}

bool fixed(uint32_t recs, uint32_t n, Ncs& s, bool cond)
{
    for (uint32_t j = 0; j < 32; j++) s.cst_ea(52 + j, 0x012C5930u + 16 * j);
    s.cst(45, 0x38000000u, 0x3A800000u, 0x3D000000u, 0x3A800000u);
    if (!n || room() < 0x8000u) return true;
    const uint32_t lim = ld32(X + 0x9C), base = ld32(X + 0xA0);
    uint32_t prev = 0xFFFFFFFFu, k0 = 0;
    for (uint32_t i = 0; i != n; i++) {
        const uint32_t rec = recs + 0x10 * i, r = ld16(rec + 2), list = ld32(rec + 4), ni = ld32(rec + 8);
        if (!ni) { s.unsupported = true; return false; }
        if ((r & 0xF00) != prev) s.vp(ld32(VPTAB + 4 * ((cond ? 0x92u : 0x94u) + ((r >> 8) & 1))));
        prev = r & 0xF00;
        const uint32_t p = ld32(X) + (r & 0xFF) * 0x80, mat = ld32(0x012B6500u) + ld16(p + 0xE) * 0x80;
        s.reg[0x1680] = ld32(p); s.reg[0x1684] = ld32(p) + 8;
        s.reg[0x181C] = ld32(p + 4) & 0x1FFFFFFFu; s.reg[0x1820] = ld32(p + 4) >> 31 | 0x10u;
        s.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0;
        s.texture(0, ld32(mat));
        const uint32_t cnt = ld32(p + 8), f1 = fq(ld32(p + 0x10));
        for (uint32_t j = 0; j < ni; j++) {
            const uint32_t in = list + 8 * j, mtx = ld32(in), k = k0 + j;
            const uint32_t idx = k < lim ? base + k : 0u;
            if (cond) s.reg[0x1688] = ld32(mtx + 0x2C);
            for (uint32_t q = 0; q < 4; q++) s.cst_ea(46 + q, mtx + 16 * q);
            s.cst(50, f1, 0, 0, fq(ld32(in + 4)));
            if (cond) {
                s.reg[0x1E98] = idx ? 0x02000000u | ((idx << 4) + 0x1000u) : 0x01001000u;
                s.draw(0, cnt, false);
            } else {
                if (idx) s.clr(1);
                s.draw(0, cnt, false);
                if (idx) s.rep(((idx << 4) + 0x1000u) | 0x01000000u);
            }
        }
        k0 += ni;
    }
    return true;
}

} // namespace

bool fixed_geom(ppu_context* /*ctx*/, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    if (!ea_ok(recs)) { s.unsupported = true; return false; }
    s.reg[0x0304] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 0;
    s.formats(ld32(0x00CF58D4u), ld32(0x00CF58D0u), 3);
    const uint32_t m0 = ld32(recs + 0xC);
    for (uint32_t j = 0; j < 3; j++) s.cst_ea(25 + j, m0 + 16 * j);
    s.fp(ld32(FPTAB + 0xBF4));
    return fixed(recs, n, s, false);
}

bool fixed_geom_cond(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    if (!ea_ok(recs)) { s.unsupported = true; return false; }
    /* 00761230(1, 1, 0): units 6 / 5 / 13 (inline 1A00 + 0x20 * unit / 1840 + 4 * unit unless cached) */
    const bool gate = ld8(ld32(0x00F1F070u) + 0x1C) != 0;
    s.texture(6, gate ? 0x012B2914u : 0x012B2220u);
    s.texture(5, ld32(0x012C8A68u));
    s.texture(13, 0x012B2200u);
    s.reg[0x0304] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 0;
    if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }
    else s.reg[0x0A70] = 1;
    s.formats(ld32(0x00CF58D4u), ld32(0x00CF58D0u), ~0u);
    /* 0085C1E0(0x01353F80, r1+0x70, r1+0x80): c51 = the first vec4 */
    const uint32_t r1 = (uint32_t)ctx->gpr[1], out = (r1 - 0x1000) & ~0xFu;
    {
        ppu_context c2 = *ctx;
        c2.gpr[1] = (r1 - 0x800) & ~0xFu;
        c2.gpr[3] = 0x01353F80u;
        c2.gpr[4] = out;
        c2.gpr[5] = out + 0x10;
        func_0085C1E0(&c2);
    }
    s.cst_ea(51, out);
    s.fp(ld32(FPTAB + 0xB58));
    return fixed(recs, n, s, true);
}

} // namespace r3nv
