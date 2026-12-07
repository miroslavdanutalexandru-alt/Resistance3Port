/* R3 native kernel for job 408's physics plugin (igpic_00DB2D80, the PIC
 * module job 408 / igjob_00DC0200 runs at varying LS bases).
 *
 *   R3NJ_K_PGS_ROWS  igpic_00DB2D80 func 0x20, LS 0x1BE0..0x1DC8: the
 *                    constraint-solver row loop (projected Gauss-Seidel):
 *                    per row  delta = (b - lambda*cfm) - J.v  (fm/fa dot
 *                    products over one or two bodies), lambda + delta
 *                    clamped to [lo, hi], lambda stored, impulse applied to
 *                    the bodies' velocities with fma. Up to 8 rows per entry,
 *                    then the lifted code fetches the next batch by DMA
 *                    (exit to 0x1DF0) or finishes (exit to 0x1E98).
 *                    The hottest code of the job-408 family by the PGO
 *                    profile (pgo\r3.profdata: ~118 M rows, ~230 per call of
 *                    func 0x20).
 *
 * It is the lifted code's own op sequence (spu_helpers.h, so the SPU float
 * semantics are the lifted code's by construction), generated from the lifted
 * text by tools/gen_r3_pgs_kernel.py into r3_native_pgs.inc, on locals: no
 * ctx->gpr store per op (77 registers are stored once on exit instead of
 * ~110 stores per row), no interrupt check per block, LS through a local
 * pointer the compiler can keep in a register. Every register the loop
 * writes gets its lifted value. The hook (tools/hooks/spu/igpic_00DB2D80.json,
 * at loc_00001C90 after its interrupt check) reloads those registers into the
 * lifted function's locals and continues at the exit label.
 * Verified against the reference by scratch\nj408 (random + edge-float LS and
 * registers, full LS + all 128 registers + exit compared). */
#include "spu_context.h"
#include "spu_helpers.h"
#include "r3_native_jobs.h"
#include <string.h>
#if defined(__SSSE3__) || defined(__AVX2__)
#include <immintrin.h>
#endif

static inline u128 r3nj_pgs_ld(const uint8_t* ls, uint32_t a)
{
    const uint8_t* p = ls + (a & (SPU_LS_MASK & ~0xFu));
    u128 v;
#if defined(__SSSE3__) || defined(__AVX2__)
    __m128i x = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p),
                                 _mm_setr_epi8(3,2,1,0, 7,6,5,4, 11,10,9,8, 15,14,13,12));
    memcpy(&v, &x, 16);
#else
    for (int i = 0; i < 4; i++)
        v._u32[i] = ((uint32_t)p[4*i] << 24) | ((uint32_t)p[4*i+1] << 16) | ((uint32_t)p[4*i+2] << 8) | p[4*i+3];
#endif
    return v;
}
static inline void r3nj_pgs_st(uint8_t* ls, uint32_t a, u128 v)
{
    uint8_t* p = ls + (a & (SPU_LS_MASK & ~0xFu));
#if defined(__SSSE3__) || defined(__AVX2__)
    __m128i x; memcpy(&x, &v, 16);
    _mm_storeu_si128((__m128i*)p, _mm_shuffle_epi8(x, _mm_setr_epi8(3,2,1,0, 7,6,5,4, 11,10,9,8, 15,14,13,12)));
#else
    for (int i = 0; i < 4; i++) {
        uint32_t w = v._u32[i];
        p[4*i] = (uint8_t)(w >> 24); p[4*i+1] = (uint8_t)(w >> 16); p[4*i+2] = (uint8_t)(w >> 8); p[4*i+3] = (uint8_t)w;
    }
#endif
}

/* Fast float ops. spu_helpers.h's (SPU_XF_NO_EXACT + SPU_XF_RZ_TRUST, the
 * lifted SPU sources' build) are: clamp each input's magnitude to FLT_MAX
 * (spu__xf_in: only an exponent-255 pattern -- Inf/NaN bits, which the SPU
 * reads as huge normals -- changes), the SSE op, then + 0.0 (-0 -> +0); the
 * thread's MXCSR gives round-to-zero and flush/denormals-are-zero. The clamp
 * is about a third of this loop's latency. Here it is skipped for an operand
 * that is a float op's result (R3NJ_PGS_FIN: finite inputs under RZ give a
 * finite result -- overflow rounds to FLT_MAX, no Inf/NaN can arise), and for
 * any other operand (R3NJ_PGS_CHK) only taken when that operand really has an
 * exponent-255 lane (a predicted branch off the dependency chain). The result
 * is bit-identical to the helper's for every input. */
#if defined(SPU_X86V) && defined(SPU_XF_NO_EXACT) && defined(SPU_XF_RZ_TRUST)
static __attribute__((noinline)) __m128 r3nj_pgs_clamp(u128 a) { return spu__xf_in(a); }
static inline __attribute__((always_inline)) __m128 R3NJ_PGS_FIN(u128 a) { __m128 v; memcpy(&v, &a, 16); return v; }
static inline __attribute__((always_inline)) __m128 R3NJ_PGS_CHK(u128 a)
{
    __m128i x; memcpy(&x, &a, 16);
    const __m128i e = _mm_set1_epi32(0x7F800000);
    if (__builtin_expect(_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_and_si128(x, e), e)) != 0, 0))
        return r3nj_pgs_clamp(a);
    return _mm_castsi128_ps(x);
}
static inline __attribute__((always_inline)) u128 r3nj_pgs_out(__m128 r)
{
    /* opaque to the optimiser: it would drop the + 0.0 once it "proves" r is
     * never -0, which only holds without flush-to-zero (a sum of two tiny
     * normals flushes to -0 here) */
    __asm__("" : "+x"(r));
    const __m128 z = _mm_add_ps(r, _mm_setzero_ps());
    u128 o; memcpy(&o, &z, 16); return o;
}
#define R3NJ_PGS_FA(a, b)      r3nj_pgs_out(_mm_add_ps((a), (b)))
#define R3NJ_PGS_FS(a, b)      r3nj_pgs_out(_mm_sub_ps((a), (b)))
#define R3NJ_PGS_FM(a, b)      r3nj_pgs_out(_mm_mul_ps((a), (b)))
#define R3NJ_PGS_FMA(a, b, c)  r3nj_pgs_out(SPU__XF_FMADD((a), (b), (c)))
#define R3NJ_PGS_FMS(a, b, c)  r3nj_pgs_out(SPU__XF_FMSUB((a), (b), (c)))
#define R3NJ_PGS_FNMS(a, b, c) r3nj_pgs_out(SPU__XF_FNMADD((a), (b), (c)))
#else   /* other builds: the helpers themselves */
#define R3NJ_PGS_FIN(a) (a)
#define R3NJ_PGS_CHK(a) (a)
#define R3NJ_PGS_FA(a, b)      spu_fa(a, b)
#define R3NJ_PGS_FS(a, b)      spu_fs(a, b)
#define R3NJ_PGS_FM(a, b)      spu_fm(a, b)
#define R3NJ_PGS_FMA(a, b, c)  spu_fma(a, b, c)
#define R3NJ_PGS_FMS(a, b, c)  spu_fms(a, b, c)
#define R3NJ_PGS_FNMS(a, b, c) spu_fnms(a, b, c)
#endif

#include "r3_native_pgs.inc"

#if defined(SPU_X86V) && defined(SPU_XF_NO_EXACT) && defined(SPU_XF_RZ_TRUST)
/* PS3_SPU_ACCURATE_XFLOAT (default on): the fast ops above assume clamped
 * (finite) operands, so in accurate mode the loop is a second copy built on
 * the helpers themselves (which carry the rare-lane guard) -- bit-exact to the
 * lifted code in either mode. */
#undef R3NJ_PGS_FA
#undef R3NJ_PGS_FS
#undef R3NJ_PGS_FM
#undef R3NJ_PGS_FMA
#undef R3NJ_PGS_FMS
#undef R3NJ_PGS_FNMS
#define R3NJ_PGS_FIN(a) (a)
#define R3NJ_PGS_CHK(a) (a)
#define R3NJ_PGS_FA(a, b)      spu_fa(a, b)
#define R3NJ_PGS_FS(a, b)      spu_fs(a, b)
#define R3NJ_PGS_FM(a, b)      spu_fm(a, b)
#define R3NJ_PGS_FMA(a, b, c)  spu_fma(a, b, c)
#define R3NJ_PGS_FMS(a, b, c)  spu_fms(a, b, c)
#define R3NJ_PGS_FNMS(a, b, c) spu_fnms(a, b, c)
#define r3nj_pgs_written r3nj_pgs_written_acc
#define r3nj_pgs_ref     r3nj_pgs_ref_acc
#define r3nj_pgs_core    r3nj_pgs_core_acc
#include "r3_native_pgs.inc"
#undef r3nj_pgs_written
#undef r3nj_pgs_ref
#undef r3nj_pgs_core
static int r3nj_pgs_acc(void)
{
    return g_spu_xf_accurate > 0 || (g_spu_xf_accurate < 0 && spu__xf_acc_init());
}
#else
static int r3nj_pgs_acc(void) { return 0; }
#define r3nj_pgs_core_acc r3nj_pgs_core
#endif

/* the kernel: 1 = left to 0x1DF0, 2 = left to 0x1E98 (never declines) */
int r3nj_pgs_rows(uint8_t* ls, u128* gpr) { return r3nj_pgs_acc() ? r3nj_pgs_core_acc(ls, gpr) : r3nj_pgs_core(ls, gpr); }
/* the self-check's reference: the lifted code on the live context */
int r3nj_pgs_lifted(spu_context* ctx) { return r3nj_pgs_ref(ctx); }
