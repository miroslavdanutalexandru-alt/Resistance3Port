/*
 * Stress test: lost-reservation wake-ups between threads (the R3 0x0082C340 /
 * [spu-sched] "missed wakes" question, PERF_R23 Q48).
 *
 * A waiter thread does what an SPU does around a lost-reservation wait: GETLLAR
 * (reserve + snapshot under the lock-line lock), then spu_ch_wait's
 * check-and-sleep on ch_wait_cv under ch_wait_lock until SPU_EVENT_LR is set.
 * A writer thread, released at a random point of that sequence, changes the
 * line through one of the real producer paths:
 *   0  PPU store   (ppu_memory.h vm_write32 -> bitmap -> spu_coh_notify_write)
 *   1  RSX write   (memcpy + spu_coh_notify_range, the RSX / DMA hook)
 *   2  RSX write while a third thread holds the lock-line lock (the deferred
 *      pending-range queue, drained by spu_lockline_unlock)
 * The sleep timeout is 200 ms, so a timed-out sleep is a wake that never came
 * (production's 1 ms re-poll would hide it). Every wait must end woken.
 *
 * Build (from ps3recomp):
 *   clang -std=gnu17 -O2 -I include -I runtime/spu -o test_spu_wake_stress.exe \
 *         runtime/spu/tests/test_spu_wake_stress.c
 * Run as is (PORT_RSX_WRITE_WAKE default): exit 0 = no lost wake in any mode. With PORT_RSX_WRITE_WAKE=0
 * (old) it checks that the RSX modes do lose wakes, i.e. that the test sees the bug it guards.
 */
#include "../spu_coherency.c"
#include "../../ppu/ppu_memory.h"

#include <stdio.h>
#include <string.h>

static uint8_t g_guest_mem[1u << 20];
uint8_t* vm_base = g_guest_mem;
uint32_t g_ww_lo = 0xFFFFFFFFu, g_ww_hi = 0;
int      g_resv_store_active = 0;
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t addr, uint64_t val, int width) { (void)addr; (void)val; (void)width; }
volatile int g_spu_jw_on = 0;   /* job-wait write watch (spu_channels.c): off */
void spu_jw_note_write(uint32_t ea, const void* self_spu) { (void)ea; (void)self_spu; }

/* spu_channels.c spu_ch_wake (SPU_WAKE_LOCK=1 default): pass the waiter's lock, then wake. */
void spu_ch_wake(spu_context* ctx)
{
    AcquireSRWLockExclusive((SRWLOCK*)&ctx->ch_wait_lock);
    ReleaseSRWLockExclusive((SRWLOCK*)&ctx->ch_wait_lock);
    WakeAllConditionVariable((CONDITION_VARIABLE*)&ctx->ch_wait_cv);
}

#define LINE 0x00040000u
static spu_context g_spu;
static volatile LONG g_go, g_done, g_mode, g_stop, g_delay, g_holder_go;

static void spin(LONG n) { for (volatile LONG i = 0; i < n; i++) YieldProcessor(); }

static DWORD WINAPI holder(void* p)
{
    (void)p;
    while (!g_stop) {
        if (!g_holder_go) { YieldProcessor(); continue; }
        spu_lockline_lock();
        spin(g_delay & 63);
        spu_lockline_unlock();
        g_holder_go = 0;
    }
    return 0;
}

static DWORD WINAPI writer(void* p)
{
    (void)p;
    uint32_t v = 1;
    while (!g_stop) {
        if (!g_go) { YieldProcessor(); continue; }
        g_go = 0;
        if (g_mode == 2) g_holder_go = 1;
        spin(g_delay);
        v++;
        if (g_mode == 0) vm_write32(LINE + 4, v);
        else {
            const uint32_t be = _byteswap_ulong(v);
            memcpy(g_guest_mem + LINE + 4, &be, 4);
            spu_coh_notify_range(LINE, 128);
        }
        InterlockedExchange(&g_done, 1);
    }
    return 0;
}

/* spu_ch_ready_ex(SPU_RdEventStat): spu_resv_lost_poll (line vs GETLLAR snapshot), then the LR event bit */
static int ready(void)
{
    if (g_spu.resv_valid && memcmp(g_guest_mem + g_spu.resv_ea, g_spu.resv_line, 128) != 0) {
        g_spu.resv_valid = 0;
        SPU_EVENT_SET(&g_spu, SPU_EVENT_LR);
    }
    return (g_spu.event_status & SPU_EVENT_LR) != 0;
}

int main(void)
{
    spu_context_init(&g_spu, 0);
    g_spu.spu_id = 8;
    g_spu.event_mask = SPU_EVENT_LR;
    HANDLE th[2] = { CreateThread(0, 0, writer, 0, 0, 0), CreateThread(0, 0, holder, 0, 0, 0) };
    setvbuf(stdout, NULL, _IONBF, 0);
    const char* ow = getenv("PORT_RSX_WRITE_WAKE");
    const int old = ow && ow[0] == '0';
    const int iters = getenv("STRESS_ITERS") ? atoi(getenv("STRESS_ITERS")) : (old ? 40 : 100000);
    int fail = 0;
    uint32_t rng = 12345;
    for (int mode = 0; mode < 3; mode++) {
        int lost = 0, slept = 0, woke_slept = 0;
        g_mode = mode;
        for (int i = 0; i < iters; i++) {
            /* GETLLAR: reserve and snapshot under the lock-line lock */
            spu_lockline_lock();
            spu_coh_reserve(&g_spu, LINE);
            g_spu.resv_ea = LINE;
            g_spu.resv_valid = 1;
            g_spu.event_status &= ~SPU_EVENT_LR;
            memcpy(g_spu.resv_line, g_guest_mem + LINE, 128);
            spu_lockline_unlock();
            rng = rng * 1103515245u + 12345u;
            g_delay = (LONG)((rng >> 16) & 2047);   /* writer lands anywhere around check-and-sleep */
            g_done = 0;
            InterlockedExchange(&g_go, 1);
            spin((LONG)((rng >> 8) & 255));
            /* spu_ch_wait: check-and-sleep under ch_wait_lock */
            AcquireSRWLockExclusive((SRWLOCK*)&g_spu.ch_wait_lock);
            while (!ready()) {
                slept++;
                const BOOL w = SleepConditionVariableSRW((CONDITION_VARIABLE*)&g_spu.ch_wait_cv,
                                                         (SRWLOCK*)&g_spu.ch_wait_lock, 200, 0);
                /* timed out, and only this re-check sees the changed line: nobody woke the waiter */
                if (!w) { if (ready()) { lost++; break; } }
                else woke_slept++;
            }
            ReleaseSRWLockExclusive((SRWLOCK*)&g_spu.ch_wait_lock);
            while (!g_done || g_go || g_holder_go) YieldProcessor();
        }
        printf("mode %d (%s): %d waits, %d sleeps (%d woken), lost wakes %d\n", mode,
               mode == 0 ? "PPU store" : mode == 1 ? "RSX notify_range" : "RSX notify_range, lockline held",
               iters, slept, woke_slept, lost);
        /* PORT_RSX_WRITE_WAKE=0 (old): the RSX modes are expected to lose wakes (production: caught by the
         * 1 ms re-poll); the PPU store path never may */
        fail |= (mode == 0 || !old) ? lost != 0 : lost == 0;
    }
    g_stop = 1;
    WaitForMultipleObjects(2, th, TRUE, INFINITE);
    printf("range wakes %lld, deferred %lld\n%s\n", g_spu_coh_range_wakes, g_spu_coh_range_deferred,
           fail ? "FAIL" : "PASS");
    return fail;
}
