/* R3 native SPU kernels 11/12: the 16-byte fill loops of jobs 403 and 406
 * (the job pair the game thread waits on at 0x0082C340). The PGO profile has
 * them as the hottest code of both jobs: 403's memset (0x10428, ~1000 quadwords
 * a call) and 406's 0xFF fill of its work area (0x1AA8, ~400 a call). Lifted,
 * each quadword is a masked byte-swapped store plus the loop bookkeeping; this
 * is a plain memset.
 *
 *   kernel 11, job 403 (igjob_00D7A480) 0x10458:
 *     ai r2,r2,-16 ; stqd r7,0(r6) ; ai r6,r6,16 ; brnz r2 -> 0x10458
 *   kernel 12, job 406 (igjob_00D9F800) 0x1C00:
 *     stqd r5,0(r3) ; ai r3,r3,16 ; ceq r40,r4,r3 ; brz r40 -> 0x1C00
 *
 * Region kernels (r3nj_region), hooked after the loop label's interrupt check
 * (tools/hooks/spu/igjob_00D7A480.json, igjob_00D9F800.json). A kernel does
 * all passes but the last and leaves the registers as the lifted loop leaves
 * them after that many passes; the lifted code then runs the last pass and
 * takes its exit. The *_lifted functions are the reference for the
 * self-check: the same lifted operations, stopped one pass before the exit
 * (bounded, so a bad input cannot hang the check). */
#include "spu_context.h"
#include "spu_helpers.h"
#include "r3_native_jobs.h"
#include <string.h>

#define R3NJ_FILL_MIN 4u                      /* passes; below this the lifted loop is as cheap */
#define R3NJ_FILL_MAX (R3NJ_LS_SIZE / 16u)    /* one LS worth */

volatile int g_r3nj_fill_on = 1;   /* 1 until r3nj_init says otherwise */

/* n quadword stores of gpr[pr] from LS address a (masked like spu_ls_write128) */
static void r3nj_fill_ls(uint8_t* ls, uint32_t a, const u128* v, uint32_t n)
{
    uint8_t pat[16];
    for (int i = 0; i < 4; i++) {
        const uint32_t w = v->_u32[i];
        pat[i * 4] = (uint8_t)(w >> 24); pat[i * 4 + 1] = (uint8_t)(w >> 16);
        pat[i * 4 + 2] = (uint8_t)(w >> 8); pat[i * 4 + 3] = (uint8_t)w;
    }
    const int same = !memcmp(pat, pat + 1, 15);   /* one byte repeated: memset */
    a &= SPU_LS_MASK & ~0xFu;
    while (n) {
        uint32_t run = (R3NJ_LS_SIZE - a) / 16u;   /* quadwords before the LS wraps */
        if (run > n) run = n;
        if (same) memset(ls + a, pat[0], (size_t)run * 16u);
        else for (uint32_t i = 0; i < run; i++) memcpy(ls + a + i * 16u, pat, 16);
        n -= run;
        a = (a + run * 16u) & SPU_LS_MASK;
    }
}

/* ---- kernel 11: job 403 0x10458 ---------------------------------------- */
int r3nj_fill403(uint8_t* ls, u128* gpr)
{
    const uint32_t c = gpr[2]._u32[0];
    if (c & 15u) return 0;
    const uint32_t n = c / 16u;                   /* passes left, the last one included */
    if (n < R3NJ_FILL_MIN || n > R3NJ_FILL_MAX) return 0;
    const uint32_t k = n - 1u;
    r3nj_fill_ls(ls, gpr[6]._u32[0], &gpr[7], k);
    for (int i = 0; i < 4; i++) {
        gpr[2]._u32[i] -= 16u * k;
        gpr[6]._u32[i] += 16u * k;
    }
    return 1;
}

int r3nj_fill403_lifted(spu_context* ctx)
{
    u128 S_2 = ctx->gpr[2], S_6 = ctx->gpr[6], S_7 = ctx->gpr[7];
    for (uint32_t i = 0; i < R3NJ_FILL_MAX && SPU_W0(S_2) != 16u; i++) {
        ctx->gpr[2] = S_2 = spu_ai(S_2, -16);
        spu_ls_write128(ctx, SPU_W0(S_6) + 0x0, S_7);
        ctx->gpr[6] = S_6 = spu_ai(S_6, 16);
        if (SPU_W0(S_2) == 0) break;   /* not reached: w0 was not 16 */
    }
    return 1;
}

/* ---- kernel 12: job 406 0x1C00 ----------------------------------------- */
int r3nj_fill406(uint8_t* ls, u128* gpr)
{
    const uint32_t d = gpr[4]._u32[0] - gpr[3]._u32[0];
    if (d & 15u) return 0;
    const uint32_t n = d / 16u;                   /* passes left, the last one included */
    if (n < R3NJ_FILL_MIN || n > R3NJ_FILL_MAX) return 0;
    const uint32_t k = n - 1u;
    r3nj_fill_ls(ls, gpr[3]._u32[0], &gpr[5], k);
    for (int i = 0; i < 4; i++) {
        gpr[3]._u32[i] += 16u * k;
        gpr[40]._u32[i] = gpr[4]._u32[i] == gpr[3]._u32[i] ? 0xFFFFFFFFu : 0u;
    }
    return 1;
}

int r3nj_fill406_lifted(spu_context* ctx)
{
    u128 S_3 = ctx->gpr[3], S_4 = ctx->gpr[4], S_5 = ctx->gpr[5], S_40;
    for (uint32_t i = 0; i < R3NJ_FILL_MAX && SPU_W0(S_4) - SPU_W0(S_3) != 16u; i++) {
        spu_ls_write128(ctx, SPU_W0(S_3) + 0x0, S_5);
        ctx->gpr[3] = S_3 = spu_ai(S_3, 16);
        ctx->gpr[40] = S_40 = spu_ceq(S_4, S_3);
        if (SPU_W0(S_40) != 0) break;   /* not reached: r4 - r3 was not 16 */
    }
    return 1;
}
