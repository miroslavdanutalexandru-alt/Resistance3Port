/* Build (from the repo root, VS dev prompt):
 *   clang-cl /O2 /arch:AVX2 /w /clang:-ffp-contract=off /DSPU_XF_NO_EXACT /DSPU_XF_RZ_TRUST /DSPU_INLINE_CH /DSPU_LS_NO_DBG /DSPU_USE_DISPATCH_MT ^
 *     /I project /I ps3recomp\runtime\spu /I ps3recomp\runtime /I ps3recomp\include ^
 *     project\tests\native_xfloat\xf_kern_test.c project\r3_native_dof_job.c project\r3_native_pgs.c project\r3_native_geom.c
 */
/* R3 native SPU kernels vs the exact helpers, with extended-range inputs.
 *   pgs  : r3nj_pgs_rows (native) vs r3nj_pgs_lifted (the lifted op sequence on spu_* helpers)
 *   dof  : r3dofj_m4_bulk / r3dofj_m6_bulk vs a per-quad reference on spu_* helpers
 * XT_NATIVE_XF=0 runs the kernels in the old clamp mode against the accurate
 * reference (must differ); default both accurate (must be 0 mismatches). */
#include "spu_context.h"
#include "spu_helpers.h"
#include "r3_native_jobs.h"
#include "r3_native_dof_job.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_spu_ls_watch_n; void spu_ls_watch_slow(uint32_t lsa, int is_write, const uint8_t* p, uint32_t pc, uint32_t lr) { (void)lsa; (void)is_write; (void)p; (void)pc; (void)lr; }
int g_wws_read_probe, g_wws_code_probe;

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }
static uint32_t rr(uint32_t n) { return n ? rnd() % n : 0; }
static uint32_t fword(int sp)
{
    if ((int)rr(1000) < sp) {
        static const uint32_t t[] = { 0, 0x80000000u, 1, 0x807FFFFFu, 0x00800000u, 0x7F7FFFFFu, 0xFF7FFFFFu,
                                      0x7F800000u, 0xFF800000u, 0x7FC00000u, 0xFFFFFFFFu, 0x7F000000u, 0x7F7FFFFEu, 0x7FFFFFFFu };
        return t[rr(sizeof t / sizeof t[0])];
    }
    const uint32_t e = rr(8) == 0 ? 200 + rr(55) : 127 - 20 + rr(40);   /* some huge: products overflow */
    return (rnd() & 0x80000000u) | (e << 23) | (rnd() & 0x7FFFFFu);
}
static void wr32(uint8_t* ls, uint32_t a, uint32_t v) { ls[a] = (uint8_t)(v >> 24); ls[a + 1] = (uint8_t)(v >> 16); ls[a + 2] = (uint8_t)(v >> 8); ls[a + 3] = (uint8_t)v; }
static uint32_t rd32(const uint8_t* ls, uint32_t a) { return (uint32_t)ls[a] << 24 | (uint32_t)ls[a + 1] << 16 | (uint32_t)ls[a + 2] << 8 | ls[a + 3]; }
static u128 fq(int sp) { u128 q; for (int w = 0; w < 4; w++) q._u32[w] = fword(sp); return q; }
static u128 spl(uint32_t v) { u128 q; for (int w = 0; w < 4; w++) q._u32[w] = v; return q; }

static int REF_XF = 1, NAT_XF = 1;
static spu_context* C;
static uint8_t *L0, *LN;

static unsigned pgs_test(int cases, unsigned* bad)
{
    unsigned ok = 0;
    static u128 G0[128], GN[128];
    for (int c = 0; c < cases; c++) {
        const int sp = rr(3) == 0 ? 100 : 5;
        for (uint32_t a = 0; a < SPU_LS_SIZE; a += 4) wr32(L0, a, rr(4) ? fword(sp) : rnd() & 0x3FFF0u);
        for (int r = 0; r < 128; r++) G0[r] = rr(3) ? fq(sp) : spl(rnd() & 0x3FFF0u);
        G0[1]._u32[0] = 0x3FF00;
        memcpy(LN, L0, SPU_LS_SIZE); memcpy(GN, G0, sizeof GN);
        g_spu_xf_accurate = NAT_XF;
        const int rn = r3nj_pgs_rows(LN, GN);
        memcpy(C->ls, L0, SPU_LS_SIZE); memcpy(C->gpr, G0, sizeof G0);
        g_spu_xf_accurate = REF_XF;
        const int rl = r3nj_pgs_lifted(C);
        int d = rn != rl || memcmp(LN, C->ls, SPU_LS_SIZE);
        for (int r = 0; r < 128 && !d; r++) d = memcmp(&GN[r], &C->gpr[r], 16) != 0;
        if (d) { if (++*bad <= 3) printf("  pgs case %d differs (ret %d / %d)\n", c, rn, rl); }
        else ok++;
    }
    return ok;
}

/* the helpers' per-quad reference of mode 4 / mode 6 */
static u128 ldq(const uint8_t* ls, uint32_t a) { u128 q; for (int w = 0; w < 4; w++) q._u32[w] = rd32(ls, a + 4 * w); return q; }
static void stq(uint8_t* ls, uint32_t a, u128 q) { for (int w = 0; w < 4; w++) wr32(ls, a + 4 * w, q._u32[w]); }
static u128 sel(u128 a, u128 b, u128 m) { u128 r; for (int w = 0; w < 4; w++) r._u32[w] = (a._u32[w] & ~m._u32[w]) | (b._u32[w] & m._u32[w]); return r; }
static unsigned dof_test(int cases, unsigned* bad)
{
    unsigned ok = 0;
    for (int c = 0; c < cases; c++) {
        const int m6 = c & 1, sp = rr(3) == 0 ? 150 : 10;
        const uint32_t grp = m6 ? 128 : 64, top = grp * (1 + rr(16));
        const uint32_t src = 0x1000 + 16 * rr(0x100), dst = 0x20000 + 16 * rr(0x100);
        for (uint32_t a = 0; a < SPU_LS_SIZE; a += 4) wr32(L0, a, m6 ? fword(sp) : rnd());
        const u128 p6 = fq(sp), p7 = fq(sp), p8 = fq(sp), p9 = fq(sp), p10 = fq(sp);
        memcpy(LN, L0, SPU_LS_SIZE);
        g_spu_xf_accurate = NAT_XF;
        const int rn = m6 ? r3dofj_m6_bulk(LN, src, dst, top, p6, p7, p8) : r3dofj_m4_bulk(LN, src, dst, top, p6, p7, p8, p9, p10);
        g_spu_xf_accurate = REF_XF;
        memcpy(C->ls, L0, SPU_LS_SIZE);
        const u128 one = spl(0x3F800000u);
        for (uint32_t o = 0; o < top; o += 16) {
            const u128 x = ldq(L0, src + grp + o);
            u128 out;
            if (m6) {
                out = spu_and(spu_cuflt(spu_cfltu(spu_fma(x, p6, p7), 141), 123), spu_fcgt(x, p8));
            } else {
                const u128 d = spu_cuflt(spu_rotmi(x, -8), 155);
                const u128 s = sel(spu_fma(d, p8, p9), spu_fma(d, p6, p7), spu_fcgt(d, p10));
                const u128 e = spu_fi(s, spu_frest(s));
                out = spu_fma(spu_fnms(e, s, one), e, e);
            }
            stq(C->ls, dst + grp + o, out);
        }
        if (!rn) { printf("  dof case %d declined\n", c); ++*bad; continue; }
        if (memcmp(LN, C->ls, SPU_LS_SIZE)) {
            if (++*bad <= 3) {
                uint32_t i = 0; while (LN[i] == C->ls[i]) i++;
                printf("  dof m%d case %d: LS diff at 0x%05X native %08X ref %08X\n", m6 ? 6 : 4, c, i & ~3u, rd32(LN, i & ~3u), rd32(C->ls, i & ~3u));
            }
        } else ok++;
    }
    return ok;
}

int main(int argc, char** argv)
{
    const int cases = argc > 1 ? atoi(argv[1]) : 2000;
    _mm_setcsr((_mm_getcsr() & ~0x6000u) | 0x6000u | 0x8040u);   /* RZ + FTZ + DAZ like the SPU threads */
    if (getenv("PS3_SPU_ACCURATE_XFLOAT")) REF_XF = getenv("PS3_SPU_ACCURATE_XFLOAT")[0] != '0';
    NAT_XF = getenv("XT_NATIVE_XF") ? atoi(getenv("XT_NATIVE_XF")) != 0 : REF_XF;
    printf("xfloat: reference %s, native %s\n", REF_XF ? "accurate" : "clamp", NAT_XF ? "accurate" : "clamp");
    C = (spu_context*)_aligned_malloc(sizeof(spu_context), 64);
    memset(C, 0, sizeof *C);
    C->ls = C->ls_store;
    L0 = (uint8_t*)_aligned_malloc(SPU_LS_SIZE, 64);
    LN = (uint8_t*)_aligned_malloc(SPU_LS_SIZE, 64);
    unsigned bp = 0, bd = 0;
    const unsigned op = pgs_test(cases, &bp);
    printf("pgs_rows   cases=%d ok=%u BAD=%u\n", cases, op, bp);
    const unsigned od = dof_test(cases, &bd);
    printf("dof m4/m6  cases=%d ok=%u BAD=%u\n", cases, od, bd);
    printf(bp + bd ? "FAILED\n" : "ALL BIT-EXACT\n");
    return bp + bd ? 1 : 0;
}
