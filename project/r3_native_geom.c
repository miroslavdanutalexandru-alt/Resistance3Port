/* R3 native kernel for job 422 (igjob_00E29200, Edge-style geometry job; the
 * same Insomniac source as R2's jobmod_dd413431e518 -- data tables match
 * byte for byte, relocated by -0x4400).
 *
 *   R3NJ_K_GEOM_XFORM4  igjob_00E29200 0x0120: packed-position transform +
 *                       clip code (R2 dd413 0x4030, r2_native_jobs_kern.c
 *                       r2nj_dd413_xform4, here with R3's table addresses).
 *
 * In:  $r3 src (80-byte records, 4 vertices each), $r4 dst (64 bytes per
 *      record), $r5 vertex count, $r6..$r9 matrix rows.
 * LS tables: unpack controls at 0x1700 + ((src & 12) << 5) (+0x00..+0x50),
 *      transposes at 0x3960/0x3970 and 0x1900..0x1930.
 * Verified against the lifted function by scratch\spu_native\test_geom.exe
 * (fuzz + mutation). Off by default until checked on captured game inputs
 * (R3_NATIVE_JOBS_GEOM=1 / R3_NATIVE_JOBS_MASK bit 4; see r3_native_jobs.h). */
#include "r3_native_jobs.h"
#include "spu_helpers.h"   /* PS3_SPU_ACCURATE_XFLOAT guard (spu__xf8_*) */
#include <immintrin.h>
#include <string.h>

#define G_QM 0x3FFF0u
#define G_T_UNPACK 0x1700u
#define G_T_C00    0x1900u
#define G_T_L60    0x3960u

#if defined(__AVX2__)
static inline __m128i g_wswap128(void)
{ return _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12); }
static inline __m128i g_ldq(const uint8_t* ls, uint32_t a)
{ return _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(ls + (a & G_QM))), g_wswap128()); }
static inline void g_stq(uint8_t* ls, uint32_t a, __m128i v)
{ _mm_storeu_si128((__m128i*)(ls + (a & G_QM)), _mm_shuffle_epi8(v, g_wswap128())); }
static inline __m256i g_ld2(const uint8_t* ls, uint32_t a0, uint32_t a1)
{
    const __m256i raw = _mm256_inserti128_si256(
        _mm256_castsi128_si256(_mm_loadu_si128((const __m128i*)(ls + (a0 & G_QM)))),
        _mm_loadu_si128((const __m128i*)(ls + (a1 & G_QM))), 1);
    return _mm256_shuffle_epi8(raw, _mm256_broadcastsi128_si256(g_wswap128()));
}
/* shufb with a loop-invariant control, precomputed (see r2_native_jobs_kern.c) */
typedef struct { __m256i idx, sel, spec; } g_shf;
static inline void g_shf_mk(g_shf* s, __m128i c)
{
    const __m128i e0m = _mm_set1_epi8((char)0xE0);
    const __m128i hi = _mm_cmplt_epi8(c, _mm_setzero_si128());
    const __m128i top = _mm_and_si128(c, e0m);
    const __m128i pb = _mm_or_si128(_mm_and_si128(_mm_cmpeq_epi8(top, e0m), _mm_set1_epi8((char)0x80)),
                                    _mm_cmpeq_epi8(top, _mm_set1_epi8((char)0xC0)));
    const __m128i ib = _mm_or_si128(_mm_xor_si128(_mm_and_si128(c, _mm_set1_epi8(15)), _mm_set1_epi8(3)), hi);
    const __m128i bit4 = _mm_set1_epi8(0x10);
    const __m128i sb = _mm_andnot_si128(hi, _mm_cmpeq_epi8(_mm_and_si128(c, bit4), bit4));
    s->idx  = _mm256_broadcastsi128_si256(ib);
    s->sel  = _mm256_broadcastsi128_si256(sb);
    s->spec = _mm256_broadcastsi128_si256(pb);
}
static inline __m256i g_shf_ap(const g_shf* s, __m256i a, __m256i b)
{
    return _mm256_or_si256(_mm256_blendv_epi8(_mm256_shuffle_epi8(a, s->idx),
                                              _mm256_shuffle_epi8(b, s->idx), s->sel), s->spec);
}
/* float ops: spu_helpers.h fast path (clamped; identical with or without SPU_XF_RZ_TRUST under RZ).
 * PS3_SPU_ACCURATE_XFLOAT (default on): exponent-255 operands stay as they are
 * and each op is followed by the helpers' rare-lane guard (exact lane redo when
 * the result has |x| >= FLT_MAX, which any exponent-255 operand forces), as
 * the lifted spu_fa/fm/fma..;
 * off: g_xf_in clamps them (old behaviour). */
static inline __m256 g_xf_in(__m256i x) { return spu__xf8_in(x); }
static inline __m256 g_xf_out(__m256 r)
{
    const __m256 mx = _mm256_set1_ps(3.40282347e+38f);
    return _mm256_min_ps(_mm256_max_ps(_mm256_add_ps(r, _mm256_setzero_ps()),
                                       _mm256_sub_ps(_mm256_setzero_ps(), mx)), mx);
}
static inline __m256 g_fma(__m256 a, __m256 b, __m256 c)
{
#if defined(__FMA__)
    __m256 r = g_xf_out(_mm256_fmadd_ps(a, b, c));
#else
    __m256 r = g_xf_out(_mm256_add_ps(_mm256_mul_ps(a, b), c));
#endif
    SPU__XF8_3(r, a, b, c, 0, 0);
    return r;
}
static inline __m256 g_fa(__m256 a, __m256 b) { __m256 r = g_xf_out(_mm256_add_ps(a, b)); SPU__XF8_2(r, a, b, 0); return r; }
static inline __m256i g_key(__m256i x)
{
    const __m256i m = _mm256_and_si256(x, _mm256_set1_epi32(0x7FFFFFFF));
    const __m256i dn = _mm256_cmpeq_epi32(_mm256_and_si256(x, _mm256_set1_epi32(0x7F800000)), _mm256_setzero_si256());
    const __m256i mag = _mm256_andnot_si256(dn, m);
    const __m256i neg = _mm256_srai_epi32(x, 31);
    return _mm256_sub_epi32(_mm256_xor_si256(mag, neg), neg);
}
static inline __m256i g_fcgt(__m256 a, __m256 b)
{ return _mm256_cmpgt_epi32(g_key(_mm256_castps_si256(a)), g_key(_mm256_castps_si256(b))); }
static inline __m128 g_csflt16_half(__m128i v)
{
    const __m256d d = _mm256_mul_pd(_mm256_cvtepi32_pd(v), _mm256_set1_pd(1.0 / 65536.0));
    const __m256d t = _mm256_castsi256_pd(_mm256_and_si256(_mm256_castpd_si256(d), _mm256_set1_epi64x(~0x1FFFFFFFll)));
    const __m256d tiny = _mm256_cmp_pd(_mm256_andnot_pd(_mm256_set1_pd(-0.0), t), _mm256_set1_pd(1.1754943508222875e-38), _CMP_LT_OQ);
    return _mm256_cvtpd_ps(_mm256_andnot_pd(tiny, t));
}
static inline __m256 g_csflt16(__m256i v)
{
    const __m256i small = _mm256_cmpeq_epi32(_mm256_and_si256(_mm256_add_epi32(v, _mm256_set1_epi32(1 << 24)),
                                                              _mm256_set1_epi32((int)0xFE000000u)), _mm256_setzero_si256());
    const __m256i low0 = _mm256_cmpeq_epi32(_mm256_and_si256(v, _mm256_set1_epi32(0xFF)), _mm256_setzero_si256());
    if (_mm256_movemask_epi8(_mm256_or_si256(small, low0)) == -1)
        return _mm256_mul_ps(_mm256_cvtepi32_ps(v), _mm256_set1_ps(1.0f / 65536.0f));
    return _mm256_set_m128(g_csflt16_half(_mm256_extracti128_si256(v, 1)),
                           g_csflt16_half(_mm256_castsi256_si128(v)));
}

int r3nj_geom_xform4(uint8_t* ls, u128* gpr)
{
    const uint32_t src = gpr[3]._u32[0], dst = gpr[4]._u32[0];
    const int32_t n = (int32_t)(gpr[5]._u32[0] + 3u) >> 2;
    if (n <= 0 || n > 4096) return 0;
    const uint64_t in_end = (uint64_t)src + 80ull * (uint64_t)(n + 4) + 16u;   /* read-ahead included */
    const uint64_t out_end = (uint64_t)dst + 64ull * (uint64_t)n;
    if (in_end > R3NJ_LS_SIZE || out_end > R3NJ_LS_SIZE) return 0;
    if (!(dst <= src || (uint64_t)dst >= in_end || out_end <= (src & ~15u))) return 0;

    const uint32_t tb = G_T_UNPACK + ((src & 12u) << 5);
    g_shf T0, T1, T2, T3, T4, T5, L60, L70, C00, C10, C20, C30;
    g_shf_mk(&T0, g_ldq(ls, tb + 0x00)); g_shf_mk(&T1, g_ldq(ls, tb + 0x10));
    g_shf_mk(&T2, g_ldq(ls, tb + 0x20)); g_shf_mk(&T3, g_ldq(ls, tb + 0x30));
    g_shf_mk(&T4, g_ldq(ls, tb + 0x40)); g_shf_mk(&T5, g_ldq(ls, tb + 0x50));
    g_shf_mk(&L60, g_ldq(ls, G_T_L60)); g_shf_mk(&L70, g_ldq(ls, G_T_L60 + 0x10));
    g_shf_mk(&C00, g_ldq(ls, G_T_C00)); g_shf_mk(&C10, g_ldq(ls, G_T_C00 + 0x10));
    g_shf_mk(&C20, g_ldq(ls, G_T_C00 + 0x20)); g_shf_mk(&C30, g_ldq(ls, G_T_C00 + 0x30));

    __m256 M[4][4];
    for (int r = 0; r < 4; r++)
        for (int w = 0; w < 4; w++)
            M[r][w] = g_xf_in(_mm256_set1_epi32((int)gpr[6 + r]._u32[w]));
    const __m256i SIGN = _mm256_set1_epi32((int)0x80000000u);

    for (int32_t k = 0; k < n; k += 2) {
        const uint32_t a = src + 80u * (uint32_t)k;
        const uint32_t b = (k + 1 < n) ? a + 80u : a;
        const __m256i q0 = g_ld2(ls, a + 0x00, b + 0x00), q1 = g_ld2(ls, a + 0x10, b + 0x10);
        const __m256i q2 = g_ld2(ls, a + 0x20, b + 0x20), q3 = g_ld2(ls, a + 0x30, b + 0x30);
        const __m256i q4 = g_ld2(ls, a + 0x40, b + 0x40);
        const __m256i t69 = g_shf_ap(&T0, q0, q2);
        const __m256i t52 = g_shf_ap(&T2, t69, q4);
        const __m256i t53 = g_shf_ap(&T1, q1, q3);
        const __m256 x = g_csflt16(g_shf_ap(&T3, t52, t53));
        const __m256 y = g_csflt16(g_shf_ap(&T4, t52, t53));
        const __m256 z = g_csflt16(g_shf_ap(&T5, t52, t53));
        const __m256 X = g_fma(z, M[0][2], g_fma(y, M[0][1], g_fma(x, M[0][0], M[0][3])));
        const __m256 Y = g_fma(z, M[1][2], g_fma(y, M[1][1], g_fma(x, M[1][0], M[1][3])));
        const __m256 Z = g_fma(z, M[2][2], g_fma(y, M[2][1], g_fma(x, M[2][0], M[2][3])));
        const __m256 W = g_fma(z, M[3][2], g_fma(y, M[3][1], g_fma(x, M[3][0], M[3][3])));
        const __m256i Xi = _mm256_castps_si256(X), Yi = _mm256_castps_si256(Y);
        const __m256i Zi = _mm256_castps_si256(Z), Wi = _mm256_castps_si256(W);
        const __m256i cx = _mm256_or_si256(_mm256_andnot_si256(SIGN, g_fcgt(X, W)),
                                           _mm256_and_si256(SIGN, _mm256_castps_si256(g_fa(X, W))));
        const __m256i cy = _mm256_or_si256(_mm256_andnot_si256(SIGN, g_fcgt(Y, W)),
                                           _mm256_and_si256(SIGN, _mm256_castps_si256(g_fa(Y, W))));
        const __m256i cz = _mm256_or_si256(_mm256_andnot_si256(SIGN, g_fcgt(Z, W)),
                                           _mm256_and_si256(SIGN, Zi));
        const __m256i lo = g_shf_ap(&L60, Xi, Wi), hi = g_shf_ap(&L70, Xi, Wi);
        const __m256i c59 = g_shf_ap(&C10, g_shf_ap(&C00, cx, cy), cz);
        const __m256i yl = g_shf_ap(&L60, Yi, c59), yh = g_shf_ap(&L70, Yi, c59);
        const __m256i o0 = g_shf_ap(&C20, lo, yl), o1 = g_shf_ap(&C30, lo, yl);
        const __m256i o2 = g_shf_ap(&C20, hi, yh), o3 = g_shf_ap(&C30, hi, yh);
        const uint32_t d0 = dst + 64u * (uint32_t)k;
        g_stq(ls, d0 + 0x10, _mm256_castsi256_si128(o1));
        g_stq(ls, d0 + 0x00, _mm256_castsi256_si128(o0));
        g_stq(ls, d0 + 0x20, _mm256_castsi256_si128(o2));
        g_stq(ls, d0 + 0x30, _mm256_castsi256_si128(o3));
        if (k + 1 < n) {
            const uint32_t d1 = d0 + 64u;
            g_stq(ls, d1 + 0x10, _mm256_extracti128_si256(o1, 1));
            g_stq(ls, d1 + 0x00, _mm256_extracti128_si256(o0, 1));
            g_stq(ls, d1 + 0x20, _mm256_extracti128_si256(o2, 1));
            g_stq(ls, d1 + 0x30, _mm256_extracti128_si256(o3, 1));
        }
    }
    return 1;
}

/* ======================================================================
 * R3NJ_K_GEOM_CULL  igjob_00E29200 0x03C0 -- triangle cull + index compaction
 * (R2 dd413 0x42E0, r2nj_dd413_cull; here the constant tables are at
 * 0x3940..0x39AF and the compaction controls at 0x1940/0x1950 + 32 m).
 * In:  $r3 dst (u16 indices, 6 bytes per kept triangle), $r4 u16 index list,
 *      $r5 vertex base (16-byte quads from 0x120: word 0 clip code, 1..3
 *      x/y/z), $r6 index count, $r7 word k < 0: flip winding of triangles
 *      2k, 2k+1. Out: $r3 word k = min(kept bytes, 2 * $r6.k) / 2. The only
 *      caller (brsl at 0xF24) reads r1, r3 and r80+ afterwards (liveness at
 *      0xF28), so $r3 is the one output register besides LS.
 * Prologue: zero the index list tail (from $r4 + 2 $r6 to the 4th quad).
 * Per group of 8 triangles: kept = clip(A) & clip(B) & clip(C) == 0 &&
 *      sign(A . (B x C)) == flip; the 8 kept bits pick a 32-byte shufb table
 *      that, rotated by dst & 15, packs the kept triangles' index triples.
 * Mirrors the lifted software pipeline's load/store order (group g+1's loads
 * before group g's stores), so aliasing behaves the same. Declines on counts
 * that make the lifted loop spin (<= 0), on table bytes that differ from the
 * module image, and on a tail clear that would land on those tables. */
#define G_CULL_TAB 0x3940u
#define G_CULL_CMP 0x1940u
static const uint8_t g_cull_tab[0x70] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,
    0x04,0x05,0x06,0x07,0x14,0x15,0x16,0x17,0x00,0x01,0x02,0x03,0x10,0x11,0x12,0x13,
    0x00,0x01,0x02,0x03,0x10,0x11,0x12,0x13,0x04,0x05,0x06,0x07,0x14,0x15,0x16,0x17,
    0x08,0x09,0x0A,0x0B,0x18,0x19,0x1A,0x1B,0x0C,0x0D,0x0E,0x0F,0x1C,0x1D,0x1E,0x1F,
    0x0C,0x0D,0x0E,0x0F,0x1C,0x1D,0x1E,0x1F,0x08,0x09,0x0A,0x0B,0x18,0x19,0x1A,0x1B,
    0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,
    0x08,0x09,0x18,0x19,0x0C,0x0D,0x1C,0x1D,0x00,0x01,0x10,0x11,0x04,0x05,0x14,0x15 };
static inline __m128i g_ldr(const uint8_t* ls, uint32_t a) { return _mm_loadu_si128((const __m128i*)(ls + (a & G_QM))); }
static inline void g_str(uint8_t* ls, uint32_t a, __m128i v) { _mm_storeu_si128((__m128i*)(ls + (a & G_QM)), v); }
static inline __m128i g_shufb_raw(__m128i a, __m128i b, __m128i c)   /* shufb, raw LS byte order */
{
    const __m128i e0m = _mm_set1_epi8((char)0xE0);
    const __m128i hi = _mm_cmplt_epi8(c, _mm_setzero_si128());
    const __m128i top = _mm_and_si128(c, e0m);
    const __m128i spec = _mm_or_si128(_mm_and_si128(_mm_cmpeq_epi8(top, e0m), _mm_set1_epi8((char)0x80)),
                                      _mm_cmpeq_epi8(top, _mm_set1_epi8((char)0xC0)));
    const __m128i ix = _mm_or_si128(_mm_and_si128(c, _mm_set1_epi8(15)), hi);
    const __m128i r = _mm_blendv_epi8(_mm_shuffle_epi8(a, ix), _mm_shuffle_epi8(b, ix), _mm_slli_epi16(c, 3));
    return _mm_or_si128(r, spec);
}
static inline __m128i g_selb(__m128i a, __m128i b, __m128i m) { return _mm_or_si128(_mm_andnot_si128(m, a), _mm_and_si128(b, m)); }
static inline __m256 g_fm(__m256 a, __m256 b) { __m256 r = g_xf_out(_mm256_mul_ps(a, b)); SPU__XF8_2(r, a, b, 2); return r; }
static inline __m256 g_fms(__m256 a, __m256 b, __m256 c)
{
#if defined(__FMA__)
    __m256 r = g_xf_out(_mm256_fmsub_ps(a, b, c));
#else
    __m256 r = g_xf_out(_mm256_sub_ps(_mm256_mul_ps(a, b), c));
#endif
    SPU__XF8_3(r, a, b, c, 0, 0x80000000u);
    return r;
}
typedef struct { __m128i I[3], q3; __m128i V[24]; } g_cull_grp;
static inline void g_cull_ld(const uint8_t* ls, uint32_t ib, uint32_t r5, __m128i q0, g_cull_grp* g)
{
    _Alignas(16) uint8_t b[64];
    const uint32_t s = ib & 15u;
    g->q3 = g_ldr(ls, ib + 0x30u);
    _mm_store_si128((__m128i*)b, q0);
    _mm_store_si128((__m128i*)(b + 16), g_ldr(ls, ib + 0x10u));
    _mm_store_si128((__m128i*)(b + 32), g_ldr(ls, ib + 0x20u));
    _mm_store_si128((__m128i*)(b + 48), g->q3);
    for (int k = 0; k < 3; k++) g->I[k] = _mm_loadu_si128((const __m128i*)(b + s + 16 * k));
    for (int j = 0; j < 12; j++) {
        const uint8_t* p = b + s + 4 * j;
        const uint32_t w = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
        g->V[2 * j]     = g_ldr(ls, r5 + (w << 20 | w >> 12));
        g->V[2 * j + 1] = g_ldr(ls, r5 + (w << 4 | w >> 28));
    }
}
static inline void g_cull_soa(const g_cull_grp* g, int r, __m256i c[4])
{
    __m256i x[4];
    for (int t = 0; t < 4; t++)
        x[t] = _mm256_inserti128_si256(_mm256_castsi128_si256(g->V[3 * t + r]), g->V[3 * (t + 4) + r], 1);
    const __m256i t0 = _mm256_unpacklo_epi32(x[0], x[1]), t1 = _mm256_unpackhi_epi32(x[0], x[1]);
    const __m256i t2 = _mm256_unpacklo_epi32(x[2], x[3]), t3 = _mm256_unpackhi_epi32(x[2], x[3]);
    const __m256i sw = _mm256_broadcastsi128_si256(g_wswap128());
    c[0] = _mm256_shuffle_epi8(_mm256_unpacklo_epi64(t0, t2), sw);
    c[1] = _mm256_shuffle_epi8(_mm256_unpackhi_epi64(t0, t2), sw);
    c[2] = _mm256_shuffle_epi8(_mm256_unpacklo_epi64(t1, t3), sw);
    c[3] = _mm256_shuffle_epi8(_mm256_unpackhi_epi64(t1, t3), sw);
}
int r3nj_geom_cull(uint8_t* ls, u128* gpr)
{
    const uint32_t r3 = gpr[3]._u32[0], r4 = gpr[4]._u32[0], r5 = gpr[5]._u32[0], r6 = gpr[6]._u32[0];
    const int32_t n = (int32_t)((uint32_t)(uint16_t)(r6 + 23u) * 0xAAABu) >> 20;
    if (n <= 0) return 0;
    if (memcmp(ls + G_CULL_TAB, g_cull_tab, sizeof g_cull_tab)) return 0;
    const uint32_t e = r4 + (r6 << 1);
    for (uint32_t k = 0; k < 4; k++) {
        const uint32_t q = (e + 16u * k) & G_QM;
        if (q >= G_CULL_TAB && q < G_CULL_TAB + 0x70u) return 0;
    }
    const __m128i iota = _mm_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
    {   /* tail clear */
        const __m128i keep = _mm_cmpgt_epi8(_mm_set1_epi8((char)(e & 15u)), iota);
        const __m128i old = g_ldr(ls, e);
        g_str(ls, e + 0x10u, _mm_setzero_si128());
        g_str(ls, e + 0x20u, _mm_setzero_si128());
        g_str(ls, e + 0x30u, _mm_setzero_si128());
        g_str(ls, e, _mm_and_si128(old, keep));
    }
    const __m256i flip = _mm256_srai_epi32(_mm256_permutevar8x32_epi32(
        _mm256_castsi128_si256(_mm_loadu_si128((const __m128i*)gpr[7]._u32)), _mm256_setr_epi32(0, 0, 1, 1, 2, 2, 3, 3)), 31);
    const __m128i hswap = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
    const __m128i m_lo = _mm_set1_epi16((short)0xFE00), m_hi = _mm_set1_epi16(0x00FE);
    g_cull_grp gb[2];
    g_cull_grp* cur = &gb[0];
    g_cull_grp* nxt = &gb[1];
    g_cull_ld(ls, r4, r5, g_ldr(ls, r4), cur);
    uint32_t p = r3;
    for (int32_t g = 0; g < n; g++) {
        g_cull_ld(ls, r4 + 48u * (uint32_t)(g + 1), r5, cur->q3, nxt);
        __m256i A[4], B[4], C[4];
        g_cull_soa(cur, 0, A); g_cull_soa(cur, 1, B); g_cull_soa(cur, 2, C);
        const __m256i out = _mm256_xor_si256(_mm256_cmpeq_epi32(_mm256_and_si256(_mm256_and_si256(A[0], B[0]), C[0]),
                                                                _mm256_setzero_si256()), _mm256_set1_epi32(-1));
        const __m256 a1 = g_xf_in(A[1]), a2 = g_xf_in(A[2]), a3 = g_xf_in(A[3]);
        const __m256 b1 = g_xf_in(B[1]), b2 = g_xf_in(B[2]), b3 = g_xf_in(B[3]);
        const __m256 c1 = g_xf_in(C[1]), c2 = g_xf_in(C[2]), c3 = g_xf_in(C[3]);
        const __m256 e1 = g_fms(b1, c2, g_fm(b2, c1));
        const __m256 e2 = g_fms(b3, c1, g_fm(b1, c3));
        const __m256 e3 = g_fms(b2, c3, g_fm(b3, c2));
        const __m256 d = g_fma(e1, a3, g_fma(e2, a2, g_fm(e3, a1)));
        const __m256i drop = _mm256_or_si256(out, _mm256_xor_si256(_mm256_castps_si256(d), flip));
        const uint32_t v = ~(uint32_t)_mm256_movemask_ps(_mm256_castsi256_ps(drop)) & 0xFFu;
        /* bit-reverse: gbh puts triangle 0 in bit 7 */
        const uint32_t m = (uint32_t)((((v * 0x0802ull & 0x22110ull) | (v * 0x8020ull & 0x88440ull)) * 0x10101ull) >> 16) & 0xFFu;
        const __m128i ss = _mm_set1_epi8((char)(p & 15u));
        const __m128i rot = _mm_and_si128(_mm_sub_epi8(iota, ss), _mm_set1_epi8(15));
        const __m128i old = g_ldr(ls, p);
        const __m128i c511 = _mm_shuffle_epi8(g_ldr(ls, G_CULL_CMP + 32u * m), rot);
        const __m128i c513 = _mm_shuffle_epi8(g_ldr(ls, G_CULL_CMP + 0x10u + 32u * m), rot);
        const __m128i n520 = _mm_shuffle_epi8(c511, hswap);
        const __m128i n531 = g_selb(c511, n520, m_lo);
        const __m128i n534 = g_selb(c511, n520, m_hi);
        const __m128i n537 = _mm_cmplt_epi8(n531, _mm_setzero_si128());
        const __m128i n524 = g_shufb_raw(cur->I[2], cur->I[2], c513);
        const __m128i n542 = _mm_andnot_si128(n537, n524);
        const __m128i n543 = g_shufb_raw(cur->I[1], cur->I[2], n534);
        const __m128i n548 = _mm_blendv_epi8(g_shufb_raw(cur->I[0], cur->I[1], n531), n524, n537);
        const __m128i msk = _mm_cmpgt_epi8(iota, _mm_sub_epi8(ss, _mm_set1_epi8(1)));   /* byte >= dst & 15 */
        g_str(ls, p + 0x30u, _mm_andnot_si128(msk, n542));
        g_str(ls, p + 0x20u, _mm_blendv_epi8(n543, n542, msk));
        g_str(ls, p, _mm_blendv_epi8(old, n548, msk));
        g_str(ls, p + 0x10u, _mm_blendv_epi8(n548, n543, msk));
        p += 6u * (uint32_t)_mm_popcnt_u32(m);
        g_cull_grp* t = cur; cur = nxt; nxt = t;
    }
    for (int k = 0; k < 4; k++) {
        const uint32_t o = gpr[3]._u32[k], cv = k ? o : p, lim = o + (gpr[6]._u32[k] << 1);
        const uint32_t mn = (int32_t)cv > (int32_t)lim ? lim : cv;
        gpr[3]._u32[k] = (uint32_t)((int32_t)(mn - o) >> 1);
    }
    return 1;
}
int r3nj_geom_built(void) { return 1; }
#else
int r3nj_geom_xform4(uint8_t* ls, u128* gpr) { (void)ls; (void)gpr; return 0; }
int r3nj_geom_cull(uint8_t* ls, u128* gpr) { (void)ls; (void)gpr; return 0; }
int r3nj_geom_built(void) { return 0; }
#endif
