/* R3 native SPU kernel 7: the SPURS-side job kernel's local-store fill loop
 * (igkernel 0x3F8B8/0x3F8C0; 0x3F8A8 enters it to zero a job's LS area before
 * the job runs). Lifted, every 16 bytes cost two hops between two functions
 * (about 3-5 ns); this is a plain memset / 16-byte fill.
 *
 *   0x3F8C0: ai r4,r4,-1 ; ceqi r56,r4,-1 ; brz r56 -> 0x3F8B8 ; (rest: done)
 *   0x3F8B8: stqd r5,0(r3) ; ai r3,r3,16 ; -> 0x3F8C0
 *
 * The hook sits at the top of 0x3F8C0 (tools/hooks/spu/igkernel.json). With
 * r4.w0 = n it does the n stores and leaves the registers as the lifted loop
 * leaves them on its last entry to 0x3F8C0 (r3 += 16n, r4 -= n, r56 = the
 * ceqi of the last pass), so the lifted 0x3F8C0 code then takes its exit. */
#include "spu_context.h"
#include "spu_helpers.h"
#include "r3_native_jobs.h"
#include <string.h>

#define R3NJ_LSC_MIN 4u        /* below this the lifted loop is as cheap */

int r3nj_ls_clear(uint8_t* ls, u128* gpr)
{
    const uint32_t n = gpr[4]._u32[0];
    if (n < R3NJ_LSC_MIN || n > R3NJ_LS_SIZE / 16u) return 0;
    uint8_t pat[16];
    for (int i = 0; i < 4; i++) {
        const uint32_t w = gpr[5]._u32[i];
        pat[i * 4] = (uint8_t)(w >> 24); pat[i * 4 + 1] = (uint8_t)(w >> 16);
        pat[i * 4 + 2] = (uint8_t)(w >> 8); pat[i * 4 + 3] = (uint8_t)w;
    }
    const int zero = !(gpr[5]._u32[0] | gpr[5]._u32[1] | gpr[5]._u32[2] | gpr[5]._u32[3]);
    uint32_t a = gpr[3]._u32[0] & SPU_LS_MASK & ~0xFu;
    uint32_t left = n;
    while (left) {
        uint32_t run = (R3NJ_LS_SIZE - a) / 16u;   /* qwords before the LS wraps */
        if (run > left) run = left;
        if (zero) memset(ls + a, 0, (size_t)run * 16u);
        else for (uint32_t i = 0; i < run; i++) memcpy(ls + a + i * 16u, pat, 16);
        left -= run;
        a = (a + run * 16u) & SPU_LS_MASK;
    }
    for (int i = 0; i < 4; i++) {
        gpr[3]._u32[i] += 16u * n;
        gpr[4]._u32[i] -= n;
        gpr[56]._u32[i] = gpr[4]._u32[i] == 0xFFFFFFFFu ? 0xFFFFFFFFu : 0u;
    }
    return 1;
}

/* the reference: the lifted loop's operations (0x3F8C0's first three, the
 * taken branch, 0x3F8B8), run until the next pass would take the exit */
int r3nj_ls_clear_lifted(spu_context* ctx)
{
    u128 S_3 = ctx->gpr[3], S_4 = ctx->gpr[4], S_5 = ctx->gpr[5], S_56;
    while (S_4._u32[0] != 0u) {
        ctx->gpr[4] = S_4 = spu_ai(S_4, -1);
        ctx->gpr[56] = S_56 = spu_ceqi(S_4, -1);
        if (S_56._u32[0] != 0) break;   /* not reached: w0 was not 0 */
        spu_ls_write128(ctx, S_3._u32[0] + 0x0, S_5);
        ctx->gpr[3] = S_3 = spu_ai(S_3, 16);
    }
    return 1;
}
