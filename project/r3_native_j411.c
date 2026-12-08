/* R3 native kernel for job 411 (igjob_00DD0B00, EA 0xDD0B00).
 *
 *   R3NJ_K_MT_SEED  igjob_00DD0B00 0xD2B0: Mersenne Twister (MT19937)
 *                   init_genrand. The hottest routine of job 411 by the PGO
 *                   profile (pgo\r3.profdata: about 19 % of the job's block
 *                   counts, 623 loop iterations per call, 7.3 M calls):
 *                     mt[0] = $r3; mt[i] = 1812433253 * (mt[i-1] ^ (mt[i-1] >> 30)) + i,  i = 1..623
 *                     mti = 624
 *                   with the state at LS 0x198C0 (624 big-endian words) and
 *                   mti at LS 0x1A280. The table depends only on the seed, so
 *                   the last seed's table is kept per thread and copied.
 *
 * Every register the lifted routine writes ($r2..$r28) gets the value it
 * would have (the last iteration and the tail are replayed with the lifted
 * code's own spu_helpers.h ops), not only the ones the self-check compares.
 * Declines (writes nothing) when $sp is not 16-byte aligned: the routine's
 * cwd($sp) word slot would then not be slot 0.
 * Verified against the lifted function by scratch\nj411\test_mtseed.exe
 * (random seeds / LS / registers) and self-checked on game data (no mismatch).
 * On by default with R3_SPU_FAST; R3_NATIVE_JOBS_MTSEED=0 (or mask bit 5 clear) = off. */
#include "spu_context.h"
#include "spu_helpers.h"
#include "r3_native_jobs.h"
#include <string.h>

#define MT_N      624u
#define MT_STATE  0x198C0u
#define MT_MTI    0x1A280u
#define MT_MUL    0x6C078965u

static inline uint32_t mt_be32(const uint8_t* p)
{ return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static inline void mt_wbe32(uint8_t* p, uint32_t v)
{ p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static inline u128 mt_ld(const uint8_t* ls, uint32_t a)
{
    u128 v; a &= SPU_LS_MASK & ~0xFu;
    for (int i = 0; i < 4; i++) v._u32[i] = mt_be32(ls + a + 4 * i);
    return v;
}
static inline void mt_st(uint8_t* ls, uint32_t a, u128 v)
{
    a &= SPU_LS_MASK & ~0xFu;
    for (int i = 0; i < 4; i++) mt_wbe32(ls + a + 4 * i, v._u32[i]);
}

/* per-thread memo: the big-endian table of the last seed */
static SPU_THREAD_LOCAL int t_mt_valid;
static SPU_THREAD_LOCAL uint32_t t_mt_seed;
static SPU_THREAD_LOCAL uint8_t t_mt_tab[MT_N * 4];

int r3nj_mt_seed(uint8_t* ls, u128* gpr)
{
    const u128 S_1 = gpr[1], S_3 = gpr[3];
    if (SPU_W0(S_1) & 0xCu) return 0;
    const uint32_t seed = SPU_W0(S_3);

    /* words 621..623's quadword before the loop rewrites it (the last iteration's $r15 / $r26 inputs) */
    const uint32_t q_last = (MT_STATE + 4u * 623u) & ~0xFu;   /* 0x1A270: mt[620..623] */
    const u128 pre_q_last = mt_ld(ls, q_last);
    const u128 pre_198c0 = mt_ld(ls, MT_STATE), pre_mti = mt_ld(ls, MT_MTI);

    if (!t_mt_valid || t_mt_seed != seed) {
        uint32_t x = seed;
        mt_wbe32(t_mt_tab, x);
        for (uint32_t i = 1; i < MT_N; i++) {
            x = MT_MUL * (x ^ (x >> 30)) + i;
            mt_wbe32(t_mt_tab + 4 * i, x);
        }
        t_mt_seed = seed;
        t_mt_valid = 1;
    }
    memcpy(ls + MT_STATE, t_mt_tab, sizeof t_mt_tab);

    /* registers: prologue (as lifted) */
    u128 S_2, S_4, S_5, S_6, S_7, S_8, S_9, S_10, S_11, S_12, S_13, S_14, S_15, S_16, S_17, S_18, S_19, S_20,
         S_21, S_22, S_23, S_24, S_25, S_26, S_27, S_28, S_3o;
    S_2 = spu_il(1);
    S_9 = spu_ilhu(0x6C07);
    S_11 = pre_198c0;
    S_7 = pre_mti;
    S_9 = spu_iohl(S_9, 0x8965);
    S_6 = spu_cwd(S_1, 0);
    S_10 = spu_ila(MT_STATE);
    S_12 = spu_il(623);
    S_4 = spu_shufb(S_3, S_11, S_6);
    S_5 = spu_shufb(S_2, S_7, S_6);
    /* last iteration (i = 623) on the LS the loop saw then: mt[620..622] written, mt[623]'s word not yet */
    u128 q = pre_q_last;
    for (int w = 0; w < 3; w++) q._u32[w] = mt_be32(t_mt_tab + 4 * (620 + w));
    S_8 = spu_il(623);
    S_11 = spu_il(623);
    S_13 = spu_shli(S_8, 2);
    S_28 = spu_a(S_13, S_10);
    S_15 = q;
    S_17 = spu_cwx(S_13, S_10);
    S_27 = spu_ai(S_28, -4);
    S_26 = q;
    S_24 = spu_rotqby(S_26, S_27);
    S_25 = spu_rotmi(S_24, -30);
    S_23 = spu_xor(S_24, S_25);
    S_21 = spu_mpyh(S_23, S_9);
    S_22 = spu_mpyh(S_9, S_23);
    S_20 = spu_mpyu(S_23, S_9);
    S_19 = spu_a(S_21, S_22);
    S_18 = spu_a(S_19, S_20);
    S_16 = spu_a(S_18, S_8);
    S_8 = spu_ai(S_11, 1);
    S_14 = spu_shufb(S_16, S_15, S_17);
    S_3o = spu_cgt(S_8, S_12);
    S_11 = spu_shlqbyi(S_8, 0);
    /* tail: mti = 624 into the mti quadword written by the prologue */
    S_10 = S_5;
    S_12 = spu_cwd(S_1, 0);
    S_9 = spu_shufb(S_8, S_10, S_12);
    mt_st(ls, MT_MTI, S_9);

    gpr[2] = S_2; gpr[3] = S_3o; gpr[4] = S_4; gpr[5] = S_5; gpr[6] = S_6; gpr[7] = S_7; gpr[8] = S_8;
    gpr[9] = S_9; gpr[10] = S_10; gpr[11] = S_11; gpr[12] = S_12; gpr[13] = S_13; gpr[14] = S_14;
    gpr[15] = S_15; gpr[16] = S_16; gpr[17] = S_17; gpr[18] = S_18; gpr[19] = S_19; gpr[20] = S_20;
    gpr[21] = S_21; gpr[22] = S_22; gpr[23] = S_23; gpr[24] = S_24; gpr[25] = S_25; gpr[26] = S_26;
    gpr[27] = S_27; gpr[28] = S_28;
    return 1;
}
