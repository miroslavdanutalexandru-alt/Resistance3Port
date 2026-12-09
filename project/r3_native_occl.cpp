/*
 * R3_NATIVE: the occlusion-proxy record-run callback 0074ED10, buckets 0x16 / 0x29 (NATIVE_RE §14.19; R3_BUCKET_MAP.md
 * §A; R2's 0xB / 0x15 counterpart stayed on the RSX). One call per run: rec+4 = the view v; B = 0x012B3400, per view
 * three lists (count u16 [B + 2v + off], pointer [B + 4v + off]) of query proxies, each draw bracketed by CLEAR_REPORT
 * (17C8 = 1) and GET_REPORT (1800 = (idx << 4) + 0x1000 | 0x01000000).
 *   prologue  VP [0x00FE843C], FP [0x00FCABF8], formats ([0x00CF582C], [0x00CF5828], ~0), 0324 = 0, 0370 = 0 (color
 *             mask off), 0A70 = 0, 0A74 = 1, 0310 = 0, 0304 = 0, 183C = 1; M1 / M2 = the transposes (lfs / stfs) of
 *             cam + 0x180 / cam + 0x140 (cam = [[0x00F1F070] + 0x10]), not sent yet
 *   cull      flag = 1; a record with flags & 1: flag == 1 -> 0A74 = 0, flag = 0; without: flag == 0 -> 0A74 = 1, flag = 1
 *   list 1    (+0x2C / +0x34, stride 0x20 {idx, flags, -, -, pos xyz, radius}): d2 = |cam + 0x200 - pos|^2 (007C4B6C /
 *             007C4AE8), r2 = (radius K0)^2, inside = d2 < r2; s = (r2 - d2 >= 0 ? K2 : K1) * radius (B78B28 fsel);
 *             cull(flags); c32..34 = (s,0,0,x) (0,s,0,y) (0,0,s,z); inside: 181C / 1820 = [B+0xA0], 1680 = [B+0x9C],
 *             1714 = 0, TRIANGLES 0..[B+0x98] (groups of 256); outside: 181C / 1820 = [B+0x94], 1680 = [B+0x90],
 *             1714 = 0, one index word ([B+0x8C] - 1) << 24
 *   list 2    (+0x44 / +0x4C, stride 0x40 {3x4 rows, idx +0x30, flags +0x34}): 181C / 1820 = [B+0xAC], 1680 = [B+0xA8]
 *             once; cull(flags); (flags & 2) != the last choice (start: M1): c8..11 = flags & 2 ? M2 : M1;
 *             c32..34 = the record's columns; one index word ([B+0xA4] - 1) << 24; after the list c8..11 = M1 again
 *             when M2 was last; then c32..34 = identity rows
 *   list 3    (+0x5C / +0x64, stride 0x14 {idx, flags, 1680, 181C raw, count}): cull(flags), the record's 181C / 1820 /
 *             1680, 1714 = 0, TRIANGLES 0..count (groups of 256)
 *   epilogue  (not judged): flag == 0 -> 0A74 = 1, 0324 = 0x01010101, 0370 = 0xFFF0, 0A70 = 1, 17C8 = 1
 * The guest's memory side effects (the per-view report-index lists, the zeroed counts) are not modelled.
 * RE: tmp\audit\native\r3\occl\ (d74ED10 / d74F600 / d74FA00 and the helpers h_*).
 */
#include "r3_native_ncs.h"
#include <cmath>
#include <cstring>

void func_007C4B6C(ppu_context* ctx);   /* vec3 r3 = r4 - r5 (fsubs) */
void func_007C4AE8(ppu_context* ctx);   /* f1 = |vec3 r3|^2 (fmuls / fmadds) */

namespace r3nv {

namespace {

constexpr uint32_t B = 0x012B3400u, K = 0x0074ECFCu;

/* lfs / stfs through the lifted code's float -> double -> float: a signalling NaN comes back quiet */
uint32_t fq(uint32_t u)
{
    return ((u & 0x7F800000u) == 0x7F800000u && (u & 0x3FFFFFu) && !(u & 0x400000u)) ? u | 0x400000u : u;
}
double lfs(uint32_t ea) { const uint32_t u = ld32(ea); float f; memcpy(&f, &u, 4); return f; }
uint32_t stfs(double d) { const float f = (float)d; uint32_t u; memcpy(&u, &f, 4); return u; }

/* ppu_fmuls (the lifter's preamble): one rounding to single */
double quiet(double x) { uint64_t b; memcpy(&b, &x, 8); b |= 0x0008000000000000ull; memcpy(&x, &b, 8); return x; }
double fmuls(double a, double b)
{
    double r = a * b;
    if (a != a) r = quiet(a);
    else if (b != b) r = quiet(b);
    else if (r != r) { const uint64_t q = 0x7FF8000000000000ull; memcpy(&r, &q, 8); }
    uint64_t u; memcpy(&u, &r, 8);
    const bool tie = ((u & 0x1FFFFFFFull) == 0x10000000ull) | ((u << 1) - (873ull << 53) < (24ull << 53));
    if (tie && ppu_fp_farith_exact && !((double)(float)a == a && (double)(float)b == b) && isfinite(r) && r == r) {
        const double e = fma(a, b, -r);
        const int s = (e > 0.0) - (e < 0.0);
        if (s && !(u & 1)) { if ((s > 0) == !signbit(r)) u += 1; else u -= 1; memcpy(&r, &u, 8); }
    }
    return (double)(float)r;
}

/* 007C0C60 + 007BB440: the transpose of the 4x4 at m (lfs / stfs) */
void transpose(uint32_t m, uint32_t* out)
{
    for (uint32_t r = 0; r < 4; r++)
        for (uint32_t c = 0; c < 4; c++) out[4 * c + r] = fq(ld32(m + 16 * r + 4 * c));
}
void mat_rows(Ncs& s, const uint32_t* m)
{
    for (uint32_t j = 0; j < 4; j++) s.cst(8 + j, m[4 * j], m[4 * j + 1], m[4 * j + 2], m[4 * j + 3]);
}

struct Cull {
    uint32_t flag = 1;
    void operator()(Ncs& s, uint32_t flags)
    {
        if (flags & 1) { if (flag == 1) { s.reg[0x0A74] = 0; flag = 0; } }
        else if (flag == 0) { s.reg[0x0A74] = 1; flag = 1; }
    }
};

void index_buf(Ncs& s, uint32_t v)
{
    s.reg[0x181C] = v & 0x1FFFFFFFu;
    s.reg[0x1820] = v >> 31 | 0x10u;
}

/* 17C8 = 1, 1714 = 0 (x3), the draw, GET_REPORT */
void query(Ncs& s, uint32_t idx, uint32_t first, uint32_t cnt)
{
    s.clr(1);
    s.reg[0x1714] = 0;
    s.draw(first, cnt, false);
    s.rep(((idx << 4) + 0x1000u) | 0x01000000u);
}

/* one index word (n - 1) << 24: first 0, ((n - 1) & 0xFF) + 1 indices */
uint32_t one_word(uint32_t n) { return ((n - 1) & 0xFFu) + 1; }

} // namespace

bool occl_proxy(ppu_context* ctx, uint32_t, uint32_t recs, uint32_t, Ncs& s)
{
    const uint32_t v = ld32(recs + 4), p4 = B + 4 * v, p2 = B + 2 * v;
    const uint32_t n1 = ld16(p2 + 0x2C), l1 = ld32(p4 + 0x34), n2 = ld16(p2 + 0x44), l2 = ld32(p4 + 0x4C),
                   n3 = ld16(p2 + 0x5C), l3 = ld32(p4 + 0x64);
    if ((n1 && !ea_ok(l1)) || (n2 && !ea_ok(l2)) || (n3 && !ea_ok(l3)) || (n1 && ((ld32(B + 0x98) + 0xFFu) >> 8) > 0x7FF)) {
        s.unsupported = true;
        return false;
    }
    for (uint32_t i = 0; i < n3; i++)
        if (((ld32(l3 + 0x14 * i + 0x10) + 0xFFu) >> 8) > 0x7FF) { s.unsupported = true; return false; }
    s.vp(ld32(0x00FE843Cu));
    s.fp(ld32(0x00FCABF8u));
    s.formats(ld32(0x00CF582Cu), ld32(0x00CF5828u), 0xFFFFFFFFu);
    s.reg[0x0324] = 0; s.reg[0x0370] = 0;
    s.reg[0x0A70] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 0; s.reg[0x0304] = 0; s.reg[0x183C] = 1;
    const uint32_t cam = ld32(ld32(0x00F1F070u) + 0x10);
    uint32_t m1[16], m2[16];
    transpose(cam + 0x180, m1);
    transpose(cam + 0x140, m2);
    Cull cull;

    ppu_context c = *ctx;
    const uint32_t r1 = (uint32_t)ctx->gpr[1], loc = (r1 - 0x2000) & ~0xFu;
    const double k0 = lfs(K), k1 = lfs(K + 4), k2 = lfs(K + 8);
    const uint32_t k3 = fq(ld32(K + 0xC));
    for (uint32_t i = 0; i < n1; i++) {
        const uint32_t rec = l1 + 0x20 * i;
        c.gpr[1] = (r1 - 0x1000) & ~0xFu;
        c.gpr[3] = loc; c.gpr[4] = cam + 0x200; c.gpr[5] = rec + 0x10;
        func_007C4B6C(&c);
        c.gpr[3] = loc;
        func_007C4AE8(&c);
        const double d2 = c.fpr[1], rad = lfs(rec + 0x1C), r = fmuls(rad, k0), r2 = fmuls(r, r);
        const bool inside = d2 < r2;
        const float x = (float)(r2 - d2);   /* fsub, frsp, fsel (-0 selects K2, NaN K1) */
        const uint32_t sc = stfs(fmuls(x >= 0.0f ? k2 : k1, rad));
        cull(s, ld32(rec + 4));
        s.cst(0x20, sc, k3, k3, fq(ld32(rec + 0x10)));
        s.cst(0x21, k3, sc, k3, fq(ld32(rec + 0x14)));
        s.cst(0x22, k3, k3, sc, fq(ld32(rec + 0x18)));
        const uint32_t idx = ld32(rec);
        if (inside) {
            index_buf(s, ld32(B + 0xA0));
            s.reg[0x1680] = ld32(B + 0x9C);
            query(s, idx, 0, ld32(B + 0x98));
        } else {
            index_buf(s, ld32(B + 0x94));
            s.reg[0x1680] = ld32(B + 0x90);
            query(s, idx, 0, one_word(ld32(B + 0x8C)));
        }
    }

    index_buf(s, ld32(B + 0xAC));
    s.reg[0x1680] = ld32(B + 0xA8);
    const uint32_t cnt2 = one_word(ld32(B + 0xA4));
    uint32_t sel = 0;
    for (uint32_t i = 0; i < n2; i++) {
        const uint32_t rec = l2 + 0x40 * i, fl = ld32(rec + 0x34);
        cull(s, fl);
        const uint32_t want = (fl & 2) ? 1u : 0u;
        if (want != sel) { sel = want; mat_rows(s, want ? m2 : m1); }
        for (uint32_t j = 0; j < 3; j++)
            s.cst(0x20 + j, fq(ld32(rec + 4 * j)), fq(ld32(rec + 0xC + 4 * j)), fq(ld32(rec + 0x18 + 4 * j)), fq(ld32(rec + 0x24 + 4 * j)));
        query(s, ld32(rec + 0x30), 0, cnt2);
    }
    if (sel) mat_rows(s, m1);
    s.cst(0x20, 0x3F800000u, 0, 0, 0);
    s.cst(0x21, 0, 0x3F800000u, 0, 0);
    s.cst(0x22, 0, 0, 0x3F800000u, 0);

    for (uint32_t i = 0; i < n3; i++) {
        const uint32_t rec = l3 + 0x14 * i;
        cull(s, ld32(rec + 4));
        index_buf(s, ld32(rec + 0xC));
        s.reg[0x1680] = ld32(rec + 8);
        query(s, ld32(rec), 0, ld32(rec + 0x10));
    }
    return true;
}

} // namespace r3nv
