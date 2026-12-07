/* R3_DOF_EXACT_MT check: the kernel-623 bulk loops (r3_native_dof_job.c) split
 * across host workers must leave the same 256 KB LS, bit for bit, as the serial
 * loops. Random LS contents and parameters (special floats included), every
 * bulk mode, in place and out of place, plus a mode 9 call whose gathers read
 * its own output (must fall back to the serial order). Also prints timings.
 *   test_dof_mt [reps]   exit 0 = all equal */
#include "r3_native_dof_job.h"
#include <immintrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static uint8_t* g_a; static uint8_t* g_b; static uint8_t* g_init;
static uint64_t g_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17; return (uint32_t)(g_rng >> 16); }
static void put32(uint8_t* ls, uint32_t a, uint32_t v) { ls[a] = (uint8_t)(v >> 24); ls[a + 1] = (uint8_t)(v >> 16); ls[a + 2] = (uint8_t)(v >> 8); ls[a + 3] = (uint8_t)v; }
static uint32_t rfloat(void)
{
    switch (rnd() & 15) {
    case 0: return 0; case 1: return 0x80000000u; case 2: return 0x7F800000u | (rnd() & 0x7FFFFF);
    case 3: return rnd() & 0x807FFFFFu; case 4: return rnd();
    default: { const uint32_t e = 100 + (rnd() % 54); return (rnd() & 0x80000000u) | e << 23 | (rnd() & 0x7FFFFF); }
    }
}
static u128 rq(void) { u128 q; for (int i = 0; i < 4; i++) q._u32[i] = rfloat(); return q; }
static u128 q4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { u128 q; q._u32[0] = a; q._u32[1] = b; q._u32[2] = c; q._u32[3] = d; return q; }
static double now_us(void) { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart * 1e6 / (double)f.QuadPart; }

typedef uint32_t (*call_fn)(uint8_t* ls, const void* a);
static int g_fail;
static void check(const char* name, call_fn fn, const void* arg, int reps, int mt_expected)
{
    double ts = 1e30, tm = 1e30; uint32_t rs = 0, rm = 0;
    for (int r = 0; r < reps; r++) {
        memcpy(g_a, g_init, SPU_LS_SIZE); memcpy(g_b, g_init, SPU_LS_SIZE);
        g_r3dofj_mt = 1;
        double t0 = now_us(); rs = fn(g_a, arg); double t1 = now_us();
        g_r3dofj_mt = 4;
        const long long par0 = g_r3dofj_mt_stat[0];
        double t2 = now_us(); rm = fn(g_b, arg); double t3 = now_us();
        if (mt_expected && g_r3dofj_mt_stat[0] == par0) {
            printf("FAIL %s: did not run in parallel (worker start failed?)\n", name);
            g_fail = 1;
            return;
        }
        if (t1 - t0 < ts) ts = t1 - t0;
        if (t3 - t2 < tm) tm = t3 - t2;
        if (rs != rm || memcmp(g_a, g_b, SPU_LS_SIZE)) {
            uint32_t i = 0; while (i < SPU_LS_SIZE && g_a[i] == g_b[i]) i++;
            printf("FAIL %s: ret %u / %u, first LS diff at 0x%05X\n", name, rs, rm, i);
            g_fail = 1;
            return;
        }
    }
    const int changed = memcmp(g_a, g_init, SPU_LS_SIZE) != 0;
    printf("ok   %-28s ret %u%s  serial %8.1f us  mt %8.1f us\n", name, rs, changed ? "" : " (LS unchanged!)", ts, tm);
    if (!rs || !changed) g_fail = 1;
}

typedef struct { uint32_t src, dst, top; u128 p[5]; } a46;
static uint32_t c4(uint8_t* ls, const void* v) { const a46* a = v; return (uint32_t)r3dofj_m4_bulk(ls, a->src, a->dst, a->top, a->p[0], a->p[1], a->p[2], a->p[3], a->p[4]); }
static uint32_t c6(uint8_t* ls, const void* v) { const a46* a = v; return (uint32_t)r3dofj_m6_bulk(ls, a->src, a->dst, a->top, a->p[0], a->p[1], a->p[2]); }
typedef struct { uint32_t src, msk, dst, top; u128 p[11]; } a8;
static uint32_t c8(uint8_t* ls, const void* v)
{
    const a8* a = v;
    return (uint32_t)r3dofj_m8_bulk(ls, a->src, a->msk, a->dst, a->top, a->p,
                                    q4(0x80100001u, 0x80140405u, 0x80180809u, 0x801C0C0Du), q4(0x10010203u, 0x14050607u, 0x18090A0Bu, 0x1C0D0E0Fu));
}
typedef struct { uint32_t in, out, cnt, tab; u128 stride, lane16; } a9;
static uint32_t c9(uint8_t* ls, const void* v)
{
    const a9* a = v;
    const u128 m[8] = { q4(0x0C0D0E0Fu, 0x1C1D1E1Fu, 0x80808080u, 0x80808080u), q4(0x80808080u, 0x80808080u, 0x0C0D0E0Fu, 0x1C1D1E1Fu),
                        q4(0x00010203u, 0x04050607u, 0x08090A0Bu, 0x10111213u), q4(0x00010203u, 0x04050607u, 0x08090A0Bu, 0x14151617u),
                        q4(0x00010203u, 0x04050607u, 0x08090A0Bu, 0x18191A1Bu), q4(0x00010203u, 0x04050607u, 0x08090A0Bu, 0x1C1D1E1Fu),
                        q4(0x0C000408u, 0x1C101418u, 0x80808080u, 0x80808080u), q4(0x80808080u, 0x80808080u, 0x0C000408u, 0x1C101418u) };
    return r3dofj_m9g_bulk(ls, a->in, a->out, a->cnt, a->tab, a->stride, a->lane16, m);
}
static void fill_random(void) { for (uint32_t i = 0; i < SPU_LS_SIZE; i += 4) put32(g_init, i, rfloat()); }
/* mode 9 input: groups of 4 pixels (r, g, b floats, c = dep << 24 | k << 16 | coc16) */
static void fill_m9(uint32_t in, uint32_t n, uint32_t tab, float tmax)
{
    for (uint32_t gi = 0; gi < n; gi++)
        for (int l = 0; l < 4; l++) {
            const uint32_t q = in + 64 * gi + 16 * l;
            for (int w = 0; w < 3; w++) put32(g_init, q + 4 * w, rfloat());
            const uint32_t cl = (rnd() % 8 == 0) ? 0 : (rnd() & 0xFFF);
            put32(g_init, q + 12, (rnd() & 0xFF) << 24 | (rnd() & 0xFF) << 16 | cl);
        }
    for (uint32_t gi = 0; gi < n; gi += 7)   /* some fully skipped groups */
        for (int l = 0; l < 4; l++) put32(g_init, in + 64 * gi + 16 * l + 12, rnd() & 0xFFFF0000u);
    put32(g_init, in + 64 * (n - 1) + 12, 0x01010100u);
    for (int j = 0; j < 16; j++) {
        float x = ((float)(rnd() % 2001) / 1000.0f - 1.0f) * tmax, y = ((float)(rnd() % 2001) / 1000.0f - 1.0f) * tmax;
        uint32_t xb, yb; memcpy(&xb, &x, 4); memcpy(&yb, &y, 4);
        put32(g_init, tab + 16 * j, xb); put32(g_init, tab + 16 * j + 4, yb);
    }
}

int main(int argc, char** argv)
{
    const int reps = argc > 1 ? atoi(argv[1]) : 5;
    _mm_setcsr((_mm_getcsr() & ~0x6000u) | 0x8040u | 0x6000u);   /* SPU threads: FTZ|DAZ|RZ */
    if (!g_r3dofj_native) { printf("bulk loops not compiled in (needs AVX2+FMA, SPU_XF_NO_EXACT)\n"); return 77; }
    g_r3dofj_level = 2;
    g_a = _aligned_malloc(SPU_LS_SIZE, 64); g_b = _aligned_malloc(SPU_LS_SIZE, 64); g_init = _aligned_malloc(SPU_LS_SIZE, 64);
    const uint32_t tops[] = { 0x1000, 0x4000, 0x10000, 0x18000 };
    for (int t = 0; t < 4; t++) {
        char nm[64];
        a46 a = { 0x00100, 0x20000, tops[t] }; for (int i = 0; i < 5; i++) a.p[i] = rq();
        fill_random(); sprintf(nm, "m4 top %u", tops[t]); check(nm, c4, &a, reps, tops[t] >= 0x4000);
        a.dst = a.src; sprintf(nm, "m4 in place top %u", tops[t]); check(nm, c4, &a, reps, tops[t] >= 0x4000);
        a46 b = { 0x00200, 0x20000, tops[t] }; for (int i = 0; i < 3; i++) b.p[i] = rq();
        fill_random(); sprintf(nm, "m6 top %u", tops[t]); check(nm, c6, &b, reps, tops[t] >= 0x4000);
        a8 c = { 0x00000, 0x18000, 0x30000, tops[t] >= 0x10000 ? 0x8000 : tops[t] }; for (int i = 0; i < 11; i++) c.p[i] = rq();
        fill_random(); sprintf(nm, "m8 top %u", c.top); check(nm, c8, &c, reps, c.top >= 0x4000);
        c.dst = c.src; sprintf(nm, "m8 in place top %u", c.top); check(nm, c8, &c, reps, c.top >= 0x4000);
    }
    const uint32_t ns[] = { 32, 128, 512, 1024, 2048 };
    for (int t = 0; t < 5; t++) {
        char nm[64];
        a9 a = { 0x01000, 0x30000, 4 * ns[t], 0x3F000, q4(64 * 32, 64 * 32, 64 * 32, 64 * 32), q4(0, 16, 32, 48) };
        fill_random(); fill_m9(a.in, ns[t], a.tab, 3.0f);
        sprintf(nm, "m9 groups %u", ns[t]); check(nm, c9, &a, reps, ns[t] >= 128);
    }
    {   /* output right after the input, gathers reach past the end into it */
        a9 a = { 0x01000, 0x01000 + 64 * 1024, 4 * 1024, 0x3F000, q4(64 * 32, 64 * 32, 64 * 32, 64 * 32), q4(0, 16, 32, 48) };
        fill_random(); fill_m9(a.in, 1024, a.tab, 8.0f);
        const long long h0 = g_r3dofj_mt_stat[2];
        check("m9 gathers read output", c9, &a, 1, 1);
        if (g_r3dofj_mt_stat[2] == h0) { printf("FAIL m9 output-hit case did not fall back\n"); g_fail = 1; }
    }
    printf("parallel calls %lld, busy %lld, m9 fallbacks %lld\n", g_r3dofj_mt_stat[0], g_r3dofj_mt_stat[1], g_r3dofj_mt_stat[2]);
    printf(g_fail ? "FAILED\n" : "ALL EQUAL\n");
    return g_fail;
}
