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
#include <cmath>
#include <cstring>

void func_0085C1E0(ppu_context* ctx);   /* (r3 base, r4 out0, r5 out1): two vec4s from the light state (pure leaf) */
/* 0072B098's row-block leaves (pure; outputs at r3 / f1) */
void func_007C3280(ppu_context* ctx);   /* f1 = |vec3 r3| */
void func_0079D760(ppu_context* ctx);   /* f1 = ease curve r4 / mode r5 of f1 */
void func_007C8BB0(ppu_context* ctx);   /* f1 = math-lib function of f1 */
void func_00B965F4(ppu_context* ctx);   /* mat4 r3 (constructor, no stores) */
void func_007C2EC8(ppu_context* ctx);   /* vec4 r3 = f1..f4 */
void func_007C26F8(ppu_context* ctx);   /* mat r3 = rotation from the euler vec4 r4 */
void func_007C0C60(ppu_context* ctx);   /* mat4 r3 = identity */
void func_007A1B80(ppu_context* ctx);   /* frustum r3 (0x428 bytes) from the view r4, far f1 */
void func_007C51FC(ppu_context* ctx);   /* vec4 r3 = (vec3 r4, f1) */
void func_007B9ED0(ppu_context* ctx);   /* r3 = the frustum r3 touches the box r4 */
void func_007BB780(ppu_context* ctx);   /* vec r3 = mat r4 (3x3) * vec r5 */
void func_007BB670(ppu_context* ctx);   /* vec r3 = mat r4 * point r5 */
void func_007C4B5C(ppu_context* ctx);   /* vec r3 = (f1, f2, f3) */
extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);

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

/* ---- 0xA list family 0072B870: the lifted code's FP operations (ppu_lifter.py's preamble, static there), bit for bit */
double f_quiet(double x) { uint64_t b; memcpy(&b, &x, 8); b |= 0x0008000000000000ull; memcpy(&x, &b, 8); return x; }
double f_dqnan() { const uint64_t q = 0x7FF8000000000000ull; double d; memcpy(&d, &q, 8); return d; }
double f_bin(double a, double b, double r)
{
    if (a != a) return f_quiet(a);
    if (b != b) return f_quiet(b);
    if (r != r) return f_dqnan();
    return r;
}
double f_fma(double a, double c, double b)
{
    if (a != a) return f_quiet(a);
    if (b != b) return f_quiet(b);
    if (c != c) return f_quiet(c);
    const double r = fma(a, c, b);
    return r != r ? f_dqnan() : r;
}
int f_tie(double r)
{
    uint64_t u; memcpy(&u, &r, 8);
    return ((u & 0x1FFFFFFFull) == 0x10000000ull) | ((u << 1) - (873ull << 53) < (24ull << 53));
}
bool f_both_single(double a, double b) { return (double)(float)a == a && (double)(float)b == b; }
double f_rto(int op, double a, double b, double r)
{
    if (!isfinite(r)) return r;
    double e;
    if (op == 0) { const double bv = r - a, av = r - bv; e = (a - av) + (b - bv); }
    else e = fma(a, b, -r);
    const int s = (e > 0.0) - (e < 0.0);
    if (s == 0) return r;
    uint64_t u; memcpy(&u, &r, 8);
    if (u & 1) return r;
    if ((s > 0) == !signbit(r)) u += 1; else u -= 1;
    memcpy(&r, &u, 8);
    return r;
}
double f_adds(double a, double b)
{
    double r = f_bin(a, b, a + b);
    if ((f_tie(r) & !f_both_single(a, b)) && ppu_fp_farith_exact) r = f_rto(0, a, b, r);
    return (double)(float)r;
}
double f_muls(double a, double b)
{
    double r = f_bin(a, b, a * b);
    if (f_tie(r) && ppu_fp_farith_exact && !f_both_single(a, b)) r = f_rto(1, a, b, r);
    return (double)(float)r;
}
double f_rsp(double b)
{
    if (b != b) {
        double q = f_quiet(b);
        uint64_t u; memcpy(&u, &q, 8);
        u &= ~((1ull << 29) - 1);
        memcpy(&q, &u, 8);
        return q;
    }
    return (double)(float)b;
}
double lfs(uint32_t ea) { const uint32_t u = ld32(ea); float f; memcpy(&f, &u, 4); return f; }
double lfd(uint32_t ea) { const uint64_t u = (uint64_t)ld32(ea) << 32 | ld32(ea + 4); double d; memcpy(&d, &u, 8); return d; }

/* 0072B098's per-frame row block (0072B3FC..0072B638): 24 x {m00, m01, m10, m11 | m20, m21, k4, k4} of the rotation
   007C26F8 builds from (a sin(t), b sin(t K20), c sin(t K28), k10), t = T (i K18 + K08) + i^2, the amplitudes scaled by
   mat.b25 K00 and by min(ease(|v|), K08) + K10 (ease = 0079D760(|[0x012C9630]|, 0xB, 1)); the lifted leaves run on a
   copied context, their outputs in scratch below r1 */
/* a lifted leaf plus its tail calls (007C3280 ends in one) */
void leaf(void (*fn)(ppu_context*), ppu_context* c)
{
    fn(c);
    while (g_trampoline_fn) { void (*t)(void*) = g_trampoline_fn; g_trampoline_fn = 0; t(c); }
}

void wave_rows(ppu_context* ctx, uint32_t mat, uint32_t* rows)
{
    constexpr uint32_t K = 0x0072B058u;
    ppu_context c = *ctx;
    const uint32_t r1 = (uint32_t)ctx->gpr[1], loc = (r1 - 0x2000) & ~0xFu;
    c.gpr[1] = (r1 - 0x1000) & ~0xFu;
    double f31 = f_muls(f_rsp((double)(int64_t)ld8(mat + 0x25)), lfs(K));
    c.gpr[3] = 0x012C9630u;
    leaf(func_007C3280, &c);
    c.gpr[4] = 0xB; c.gpr[5] = 1;
    leaf(func_0079D760, &c);
    double f1 = c.fpr[1];
    const double f23 = lfd(K + 8), f24 = lfs(K + 0x10), f25 = lfd(K + 0x18), f26 = lfd(K + 0x20), f27 = lfd(K + 0x28);
    const double f3 = f_bin(f1, f23, f1 - f23);
    double f29 = f_muls(lfs(K + 0x30), f31), f30 = f_muls(lfs(K + 0x34), f31);
    f31 = f_muls(lfs(K + 0x38), f31);
    f1 = f_rsp(f_rsp(f3) >= 0.0 ? f23 : f1);
    f1 = f_adds(f1, f24);
    f29 = f_muls(f1, f29); f30 = f_muls(f1, f30); f31 = f_muls(f1, f31);
    const double T = lfd(0x012AF280u + 0x78);
    const uint32_t k4 = fq(ld32(K + 4));
    for (int32_t i = 0; i < 24; i++) {
        const double f22 = f_fma(T, f_fma((double)(int64_t)i, f25, f23), (double)(int64_t)(i * i));
        c.fpr[1] = f_rsp(f22);
        leaf(func_007C8BB0, &c);
        const double f21 = c.fpr[1];
        c.fpr[1] = f_rsp(f_bin(f22, f26, f22 * f26));
        leaf(func_007C8BB0, &c);
        const double g22 = c.fpr[1];
        c.fpr[1] = f_rsp(f_bin(f22, f27, f22 * f27));
        leaf(func_007C8BB0, &c);
        const double a = f_muls(f21, f29), z = f_muls(c.fpr[1], f31), b = f_muls(g22, f30);
        c.gpr[3] = loc + 0x80;
        leaf(func_00B965F4, &c);
        c.gpr[3] = loc + 0x70; c.fpr[1] = a; c.fpr[2] = b; c.fpr[3] = z; c.fpr[4] = f24;
        leaf(func_007C2EC8, &c);
        c.gpr[3] = loc + 0x80; c.gpr[4] = loc + 0x70;
        leaf(func_007C26F8, &c);
        uint32_t* o = rows + 8 * i;
        o[0] = fq(ld32(loc + 0x80)); o[1] = fq(ld32(loc + 0x84)); o[2] = fq(ld32(loc + 0x90)); o[3] = fq(ld32(loc + 0x94));
        o[4] = fq(ld32(loc + 0xA0)); o[5] = fq(ld32(loc + 0xA4)); o[6] = k4; o[7] = k4;
    }
}

/* 007E6C38(gctx, tab, n, mask): 6-byte entries {index, size, type, stride, b4, divider}: 1740 + 4 * index = b4 << 16 |
   stride << 8 | type << 4 | size for the masked ones, 2 for ((old | 7) & ~new), then 1FC0 = the dividers' bits */
void formats6(Ncs& s, uint32_t tab, uint32_t n, uint32_t mask)
{
    uint32_t now = 0, freq = 0;
    for (uint32_t j = 0; j < n; j++) {
        const uint32_t e = tab + 6 * j, idx = ld8(e), sh = idx & 0x3F;
        const uint32_t bit = sh < 32 ? 1u << sh : 0u;
        if (!(mask & bit)) continue;
        now = (now | bit) & 0xFFFF;
        freq = (freq | (sh < 32 ? (uint32_t)ld8(e + 5) << sh : 0u)) & 0xFFFF;
        s.reg[0x1740 + ((idx << 2) & 0x3FC)] = (uint32_t)ld8(e + 4) << 16 | (uint32_t)ld8(e + 3) << 8 | (uint32_t)ld8(e + 2) << 4 | ld8(e + 1);
    }
    uint32_t off = ((uint32_t)s.va_mask | 7) & ~now & 0xFFFF;
    s.va_mask = (uint16_t)now;
    for (uint32_t i = 0; off; i++, off >>= 1)
        if (off & 1) s.reg[0x1740 + 4 * i] = 2;
    s.reg[0x1FC0] = freq;
}

/* rows made earlier in this run (not in memory yet) */
using Made = std::map<uint32_t, std::array<uint32_t, 192>>;

/* 0072B098(obj, mat = [0x012B6500] + u16(obj+0x30) * 0x80), shared by 0xA / 0x41: tex 0 = mat[0], 1680 / 1684 / 1688 =
   obj[0x50] + 0 / 6 / 0xA, 168C = obj[0x54], 1FF8 = mat.b24, c80..82 = obj[0..0x2C], c32..79 = 48 rows (see wave_rows) */
uint32_t list_object(ppu_context* ctx, Ncs& s, uint32_t obj, Made& made)
{
    const uint32_t mat = ld32(0x012B6500u) + ld16(obj + 0x30) * 0x80, vb = ld32(obj + 0x50);
    s.texture(0, ld32(mat));
    s.reg[0x1680] = vb; s.reg[0x1684] = vb + 6; s.reg[0x1688] = vb + 0xA; s.reg[0x168C] = ld32(obj + 0x54);
    s.reg[0x1FF8] = ld8(mat + 0x24);
    for (uint32_t j = 0; j < 3; j++) s.cst_ea(80 + j, obj + 16 * j);
    const uint32_t b25 = ld8(mat + 0x25);
    auto it = made.find(obj);
    if (b25 == 0x7F || b25 == 0x80 || (it == made.end() && ld32(obj + 0x3C) == ld32(0x012B1FD4u))) {
        const uint32_t src = b25 == 0x7F || b25 == 0x80 ? 0x012AF320u : ld32(obj + 0x38);
        for (uint32_t j = 0; j < 48; j++) s.cst_ea(32 + j, src + 16 * j);
    } else {
        if (it == made.end()) {
            it = made.emplace(obj, std::array<uint32_t, 192>{}).first;
            wave_rows(ctx, mat, it->second.data());
        }
        const uint32_t* r = it->second.data();
        for (uint32_t j = 0; j < 48; j++) s.cst(32 + j, r[4 * j], r[4 * j + 1], r[4 * j + 2], r[4 * j + 3]);
    }
    return mat;
}

/* one list record's draw: QUADS DRAW_ARRAYS [dat]..[dat+4] in 256-vertex words; a zero count: unsupported */
bool list_draw(Ncs& s, uint32_t dat)
{
    s.reg[0x1714] = 0;
    const uint32_t first = ld32(dat), cnt = ld32(dat + 4) - first;
    if (!cnt || cnt > 0x7FF00u) { s.unsupported = true; return false; }
    std::vector<uint32_t> w;
    uint32_t v = first | 0xFF000000u;
    for (uint32_t b = 0; b < cnt >> 8; b++, v += 0x100) w.push_back(v);
    if (cnt & 0xFF) w.push_back((v & 0xFFFFFFu) | ((cnt & 0xFF) - 1) << 24);
    s.draw_arrays(8, w.data(), (uint32_t)w.size());
    return true;
}

} // namespace

/* 0072B870 (bucket 0xA, R2's 0062713C list family; NATIVE_RE §14.14): nothing unless the gate [[0x00F1F070]+0x1C];
   0304 = 1, 0308 / 030C = 0x203 / 0x80, 183C = 0, formats6 ([0x00CF5904], [0x00CF5900], ~0), VP [VPTAB + 0x260],
   FP [FPTAB + 0xBE4]; per record {_, obj [+4], dat [+8]} (stride 0x10) after the room check:
     obj != the previous one: mat = [0x012B6500] + u16(obj+0x30) * 0x80, 0072B098(obj, mat): tex 0 = mat[0],
       1680 / 1684 / 1688 = obj[0x50] + 0 / 6 / 0xA, 168C = obj[0x54], 1FF8 = mat.b24, c80..82 = obj[0..0x2C],
       c32..79 = 48 rows: mat.b25 0x7F / 0x80 -> 0x012AF320; [obj+0x3C] == [0x012B1FD4] -> [obj+0x38] (made earlier
       this frame); else made now in 0x300 bytes carved off [0x012D70A4] (wave_rows); then tex 1 = mat[1]
     c88..92 = dat[0x60..], 1714 x3 = 0, QUADS, DRAW_ARRAYS [dat]..[dat+4] (256-vertex words), 1808 = 0
   The epilogue (0304 = 0, 183C = 1, formats bits >= 3 -> 2) comes after the last draw: not judged. */
bool list_quads(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    if (!ea_ok(recs)) { s.unsupported = true; return false; }
    if (!ld8(ld32(0x00F1F070u) + 0x1C)) return true;
    s.reg[0x0304] = 1; s.reg[0x0308] = 0x203; s.reg[0x030C] = 0x80; s.reg[0x183C] = 0;
    formats6(s, ld32(0x00CF5904u), ld32(0x00CF5900u), ~0u);
    s.vp(ld32(VPTAB + 0x260));
    s.fp(ld32(FPTAB + 0xBE4));
    if (!n || room() < 0x8000u) return true;
    Made made;
    uint32_t prev = 0;
    for (uint32_t i = 0; i != n; i++) {
        const uint32_t rec = recs + 0x10 * i, obj = ld32(rec + 4), dat = ld32(rec + 8);
        if (obj != prev) {
            if (!ea_ok(obj)) { s.unsupported = true; return false; }
            const uint32_t mat = list_object(ctx, s, obj, made);
            s.texture(1, ld32(mat + 4));
            prev = obj;
        }
        for (uint32_t j = 0; j < 5; j++) s.cst_ea(88 + j, dat + 0x60 + 16 * j);
        if (!list_draw(s, dat)) return false;
    }
    return true;
}

/* 0072BCB4 (bucket 0x41, OPD 0x00EF7A28; the 0xA list family's second pass, bound when +0x60 == 1; NATIVE_RE §16i):
   no gate; 0304 = 1, 0308 / 030C = 0x202 / 0, 183C = 0, formats6 as 0xA, VP [VPTAB + 0x264]; the FPs [FPTAB + 0xBE8] /
   [+0xBEC] get their constant slot 6 patched in memory from 0x012B3230 (no words); 00761230(1, 0, 0): units 6 / 5 /
   13; per record {_, obj [+4], dat [+8]} (stride 0x10) after the room check:
     obj != the previous one (0 at the start): 0072B098(obj, mat); unit 2 = mat[2], unit 3 = mat[3] (inline 1A00 +
       0x20 * unit, 7 words, and 1840 + 4 * unit, each only when gctx+0x1C + 4 * unit differs); obj.b35 != 0 or
       [0x012AF314] != 0: unit 1 = mat[1] and FP [FPTAB + 0xBE8], else FP [FPTAB + 0xBEC]; constant slots 1..4 of the
       FP are patched in memory from mat+0x38.. (no words; a patched FP is copied to the ring: 08E4 unpredicted); 00B79884
     c83..92 = dat[0x10..] (00BAA2A0), 1714 x3 = 0 (non-incrementing), QUADS DRAW_ARRAYS as 0xA, 1808 = 0
   The epilogue (0304 = 0, 183C = 1, formats bits >= 3 -> 2) comes after the last draw: not judged. */
bool list_quads2(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    if (!ea_ok(recs)) { s.unsupported = true; return false; }
    s.reg[0x0304] = 1; s.reg[0x0308] = 0x202; s.reg[0x030C] = 0; s.reg[0x183C] = 0;
    formats6(s, ld32(0x00CF5904u), ld32(0x00CF5900u), ~0u);
    s.vp(ld32(VPTAB + 0x264));
    s.texture(6, ld8(ld32(0x00F1F070u) + 0x1C) ? 0x012B2914u : 0x012B2220u);
    s.texture(5, 0x012B2200u);
    s.texture(13, 0x012B2200u);
    if (!n || room() < 0x8000u) return true;
    auto unit = [&](uint32_t u, uint32_t t) {
        if (s.tex[u] == t) return;
        s.tex[u] = t;
        for (uint32_t j = 0; j < 7; j++) s.reg[0x1A00 + 0x20 * u + 4 * j] = ld32(t + 4 * j);
        s.reg[0x1840 + 4 * u] = ld32(t + 0x1C);
    };
    Made made;
    uint32_t prev = 0;
    for (uint32_t i = 0; i != n; i++) {
        const uint32_t rec = recs + 0x10 * i, obj = ld32(rec + 4), dat = ld32(rec + 8);
        if (obj != prev) {
            if (!ea_ok(obj)) { s.unsupported = true; return false; }
            const uint32_t mat = list_object(ctx, s, obj, made);
            unit(2, ld32(mat + 8));
            unit(3, ld32(mat + 0xC));
            uint32_t f = FPTAB + 0xBEC;
            if (ld8(obj + 0x35) || ld32(0x012AF314u)) { unit(1, ld32(mat + 4)); f = FPTAB + 0xBE8; }
            s.fp(ld32(f));
            prev = obj;
        }
        for (uint32_t j = 0; j < 10; j++) s.cst_ea(83 + j, dat + 0x10 + 16 * j);
        if (!list_draw(s, dat)) return false;
    }
    return true;
}

/* 007E4D08 (bucket 0x58, particles; NATIVE_RE §14.17): per record {_, obj [+4], light set [+8]} (stride 0x10) 007E4210:
     nothing when room < u32 [obj+0x80] / 12 + 0x8400 or [obj+0x54] == 0 (that record only; the loop goes on)
     0310 = 1, 0320 = 0x80068006, 0314 / 0318 = ([obj+0x5C] ? 0x03020302 : 0x302) / 0x03030303, 0A70 = 0, 183C = 0,
     tex 0 = [obj+0x54], 1680 / 1684 = ([obj+0x50] + 0 / 0x10 - [0x012D6F54]) | 0x80000000, c32 = obj+0x30,
     lights: list [0x012C9654 + 4 * set] of [0x012C9664 + 4 * set] entries (8 bytes, light index at +4, light =
       [0x012C9580] + 0x50 * index); entry j (while < 10 passed): skipped when [light+0x40] & 1 or outside the frustum
       (007A1B80 / 007B9ED0), else c(34 + 5 * j .. +4) = view-space rows / position / radii
     c33 = (passed, 0, 0, 0), formats ([0x00CF58C4], [0x00CF58C0], ~0), VP [VPTAB + 0x380], FP [FPTAB + 0xCD0],
     1688 = [obj+0x4C] - [0x012D6F54] | 0x80000000, 1740 / 1744 / 1748 = 0x42042 / 0x42042 / 0x41042, 1FC0 = 4,
     [obj+0x80] quads: 1714 x3 = 0, QUADS DRAW_ARRAYS 0 + 4 * [obj+0x80], 1808 = 0
   The words are all PPU-written (no CALL into an SPU ring); the vertices behind 1680..1688 are not judged.
   The per-record room check skips one record and goes on, so a run is unsupported unless no record can hit it
   (bound: 0x4000 bytes of state per record plus its draw words). */
bool particles(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    if (!ea_ok(recs)) { s.unsupported = true; return false; }
    int64_t left = room();
    for (uint32_t i = 0; i != n; i++) {
        const uint32_t obj = ld32(recs + 0x10 * i + 4);
        if (!ea_ok(obj)) { s.unsupported = true; return false; }
        const uint32_t q = ld32(obj + 0x80);
        if (q > 0x100000u || left < (int64_t)(q / 12 + 0x8400u)) { s.unsupported = true; return false; }
        left -= 0x4000 + 4 * (((4 * q + 0xFF) >> 8) + 2);
    }
    const uint32_t r1 = (uint32_t)ctx->gpr[1], S = (r1 - 0x3000) & ~0x7Fu, base = ld32(0x012D6F54u);
    for (uint32_t i = 0; i != n; i++) {
        const uint32_t rec = recs + 0x10 * i, obj = ld32(rec + 4), tex = ld32(obj + 0x54);
        if (!tex) continue;
        s.reg[0x0310] = 1; s.reg[0x0320] = 0x80068006u;
        s.reg[0x0314] = ld32(obj + 0x5C) ? 0x03020302u : 0x302u; s.reg[0x0318] = 0x03030303u;
        s.reg[0x0A70] = 0; s.reg[0x183C] = 0;
        s.texture(0, tex);
        const uint32_t vb = ld32(obj + 0x50);
        s.reg[0x1680] = (vb - base) | 0x80000000u; s.reg[0x1684] = (vb + 0x10 - base) | 0x80000000u;
        s.cst_ea(32, obj + 0x30);
        /* 007A1F9C / 007A1B80 / 007B9ED0 and the vector leaves on a copied context (scratch below r1, the guest's layout) */
        const uint32_t view = ld32(ld32(0x00F1F070u) + 0x10);
        const int32_t set = (int32_t)ld32(rec + 8);
        const uint32_t list = ld32(0x012C9654u + 4 * set), nl = ld32(0x012C9664u + 4 * set);
        if ((int32_t)nl > 0x1000) { s.unsupported = true; return false; }
        uint32_t passed = 0;
        if ((int32_t)nl > 0) {
            ppu_context c = *ctx;
            c.gpr[1] = (r1 - 0x1000) & ~0xFu;
            for (uint32_t m = 0; m < 3; m++) { c.gpr[3] = S + 0x100 + 0x40 * m; leaf(func_007C0C60, &c); }
            c.gpr[3] = S + 0x80; c.gpr[4] = view;
            c.fpr[1] = f_adds(f_adds(lfs(obj + 0x88), lfs(view)), lfs(0x0028D760u));
            leaf(func_007A1B80, &c);
            const double k1 = lfs(0x0028D764u);
            for (uint32_t j = 0; j < nl && passed < 10; j++) {
                const uint32_t L = ld32(0x012C9580u) + ld32(list + 8 * j + 4) * 0x50;
                if (ld32(L + 0x40) & 1) continue;
                for (uint32_t m = 0; m < 3; m++) {
                    c.gpr[3] = S + 0x500 + 0x10 * m; c.gpr[4] = L + 0x10 * m; c.fpr[1] = lfs(L + 0xC + 0x10 * m);
                    leaf(func_007C51FC, &c);
                }
                c.gpr[3] = S + 0x530; c.fpr[1] = lfs(L + 0x30); c.fpr[2] = lfs(L + 0x34); c.fpr[3] = lfs(L + 0x38); c.fpr[4] = k1;
                leaf(func_007C2EC8, &c);
                c.gpr[3] = S + 0x80; c.gpr[4] = S + 0x500;
                leaf(func_007B9ED0, &c);
                if (!(uint32_t)c.gpr[3]) continue;
                for (uint32_t m = 0; m < 3; m++) {
                    c.gpr[3] = S + 0x540 + 0x10 * m; c.gpr[4] = view + 0xC0; c.gpr[5] = L + 0x10 * m;
                    leaf(func_007BB780, &c);
                }
                c.gpr[3] = S + 0x570; c.fpr[1] = lfs(L + 0x30); c.fpr[2] = lfs(L + 0x34); c.fpr[3] = lfs(L + 0x38); c.fpr[4] = k1;
                leaf(func_007C2EC8, &c);
                c.gpr[3] = S + 0x570; c.gpr[4] = view + 0xC0; c.gpr[5] = S + 0x570;
                leaf(func_007BB670, &c);
                c.gpr[3] = S + 0x580; c.fpr[1] = lfs(L + 0xC); c.fpr[2] = lfs(L + 0x1C); c.fpr[3] = lfs(L + 0x2C);
                leaf(func_007C4B5C, &c);
                for (uint32_t m = 0; m < 5; m++) s.cst_ea(34 + 5 * j + m, S + 0x540 + 0x10 * m);
                passed++;
            }
        }
        const float pf = (float)passed;
        uint32_t pb;
        memcpy(&pb, &pf, 4);
        s.cst(33, pb, 0, 0, 0);
        s.formats(ld32(0x00CF58C4u), ld32(0x00CF58C0u), ~0u);
        s.vp(ld32(VPTAB + 0x380));
        s.fp(ld32(FPTAB + 0xCD0));
        s.reg[0x1688] = (ld32(obj + 0x4C) - base) | 0x80000000u;
        s.reg[0x1740] = 0x42042; s.reg[0x1744] = 0x42042; s.reg[0x1748] = 0x41042; s.reg[0x1FC0] = 4;
        const uint32_t q = ld32(obj + 0x80);
        if (q) {
            s.reg[0x1714] = 0;   /* the guest writes 0x1714 three times NON-incrementing (400C1714): 1718 / 171C stay inherited */
            const uint32_t cnt = 4 * q;
            std::vector<uint32_t> w;
            uint32_t v = 0xFF000000u;
            for (uint32_t b = 0; b < cnt >> 8; b++, v += 0x100) w.push_back(v);
            if (cnt & 0xFF) w.push_back((v & 0xFFFFFFu) | ((cnt & 0xFF) - 1) << 24);
            s.draw_arrays(8, w.data(), (uint32_t)w.size());
        }
        /* 007E499C, after every record that got past the texture check (q == 0 too) */
        s.reg[0x1DAC] = 0; s.reg[0x183C] = 1; s.reg[0x0310] = 0; s.reg[0x1EE4] = 0; s.reg[0x0A70] = 1; s.reg[0x1FC0] = 0;
    }
    return true;
}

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
