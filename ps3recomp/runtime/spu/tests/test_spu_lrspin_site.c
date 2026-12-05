/* test_spu_lrspin_site.c -- PORT_SPU_LR_SPIN_SITE offline test (spu_sched.h spu_lrg_*).
 *
 * Replays the wait mix of one SPURS lane from the owner's [spu-waitstat] run:
 * per ig kernel idle wait (pc 0x3F750, >= 1 ms, the spin never catches it)
 * one 403/406 hand-off (pc 0x101D8 / 0x1658 / 0x1690; the spin catches
 * ~90%). Compares the shared per-thread gate (PORT_SPU_SPIN_ADAPT=25, as
 * spu_spin_gate) with the per-site gate: the hand-offs must keep their spin
 * and the idle site must lose most of it.
 *
 * Build: clang-cl /nologo /O2 test_spu_lrspin_site.c   (or gcc -O2)
 */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdint.h>
#include "../spu_sched.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* the shared gate, as spu_spin_gate / spu_spin_note in spu_channels.c */
static int sh_p = 1024; static unsigned sh_skip;
static int sh_gate(int thr) { if (!thr || sh_p >= thr) return 0; return (++sh_skip & 7u) != 0; }
static void sh_note(int hit) { sh_p += ((hit ? 1024 : 0) - sh_p) / 8; }

static const uint32_t k_handoff[3] = { 0x101D8u, 0x01658u, 0x01690u };
enum { IDLE_PC = 0x3F750u, IMG = 2, N = 30000, THR = 25 * 1024 / 100 };

int main(void)
{
    unsigned rng = 12345;
    long sh_ho_spin = 0, sh_idle_spin = 0, st_ho_spin = 0, st_idle_spin = 0, ho = 0, idle = 0;
    spu_lrg_tab t = { {0}, {0}, {0}, {0}, 0 };
    for (int k = 0; k < N; k++) {
        const int is_idle = (k & 1) == 0;
        const uint32_t pc = is_idle ? IDLE_PC : k_handoff[(k >> 1) % 3];
        rng = rng * 1103515245u + 12345u;
        const int hit = !is_idle && ((rng >> 16) % 100) < 90;
        if (is_idle) idle++; else ho++;

        if (!sh_gate(THR)) { sh_note(hit); if (is_idle) sh_idle_spin++; else sh_ho_spin++; }

        const int i = spu_lrg_slot(&t, spu_lrg_tag(IMG, pc));
        if (!spu_lrg_skip(&t, i, THR)) { spu_lrg_note(&t, i, hit); if (is_idle) st_idle_spin++; else st_ho_spin++; }
    }
    printf("shared gate: hand-off spins %ld/%ld, idle spins %ld/%ld\n", sh_ho_spin, ho, sh_idle_spin, idle);
    printf("site gate:   hand-off spins %ld/%ld, idle spins %ld/%ld\n", st_ho_spin, ho, st_idle_spin, idle);
    CHECK(st_ho_spin * 100 >= ho * 99, "site gate: hand-offs lost their spin (%ld/%ld)", st_ho_spin, ho);
    CHECK(st_idle_spin * 100 <= idle * 15, "site gate: idle site still spins (%ld/%ld)", st_idle_spin, idle);
    CHECK(st_ho_spin > sh_ho_spin, "site gate does not beat the shared gate on hand-offs");

    /* the four sites get four slots; a site seen again finds its own slot */
    spu_lrg_tab u = { {0}, {0}, {0}, {0}, 0 };
    const int a = spu_lrg_slot(&u, spu_lrg_tag(IMG, IDLE_PC)), b = spu_lrg_slot(&u, spu_lrg_tag(IMG, 0x101D8u));
    CHECK(a != b, "two sites share a slot");
    CHECK(spu_lrg_slot(&u, spu_lrg_tag(IMG, IDLE_PC)) == a, "a known site got a new slot");
    CHECK(spu_lrg_tag(2, 0x1658u) != spu_lrg_tag(3, 0x1658u), "image not part of the tag");
    /* more sites than slots: round-robin replacement, the new site starts optimistic */
    for (uint32_t pc = 0; pc < SPU_LRG_N * 4u; pc++) spu_lrg_note(&u, spu_lrg_slot(&u, spu_lrg_tag(IMG, pc * 4u)), 0);
    const int c = spu_lrg_slot(&u, spu_lrg_tag(IMG, 0x20000u));
    CHECK(u.p[c] == 1024 && !spu_lrg_skip(&u, c, THR), "a new site does not start optimistic");
    /* threshold 0 (PORT_SPU_SPIN_ADAPT=0): never skip */
    for (int k = 0; k < 64; k++) spu_lrg_note(&u, c, 0);
    CHECK(!spu_lrg_skip(&u, c, 0), "threshold 0 skipped a spin");
    /* every 8th skipped wait spins (re-measure) */
    int spins = 0;
    for (int k = 0; k < 64; k++) spins += !spu_lrg_skip(&u, c, THR);
    CHECK(spins == 8, "re-measure rule: %d of 64 spun, expected 8", spins);

    printf(fails ? "FAILED (%d)\n" : "OK\n", fails);
    return fails != 0;
}
