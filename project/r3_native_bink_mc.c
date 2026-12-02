/* R3 native SPU job kernels 5/6: job 421 (igjob_00E0A480, Bink video) 8x8
 * byte-add blocks, the scalar per-byte code left hot after the IDCT kernels.
 *
 *   R3NJ_K_BINK_MC_ADD  LS 0x7088 (block of lifted 0x7068, after the "flag
 *                       clear -> copy path 0x6F00" test): dst[r][c] += src[r][c]
 *                       (mod 256), dst = r80 & ~1, src = r3, both stride r79.
 *   R3NJ_K_BINK_RES_ADD LS 0xDEC4 (rest of 0xDDA8 after the residue decoder
 *                       call 0xD5D8): dst[r][c] = ref[r][c] + res[scan(r,c)] (mod 256),
 *                       dst = r80 stride r82, ref = r91 stride r83, the 64 residue
 *                       bytes at r1+0x20; then the function epilogue (return).
 *
 * The lifted blocks insert each byte with a quadword load/shufb/store (about
 * 840 / 780 statements). Here the 64 bytes are computed directly; the rest of
 * the block -- address/mask spills to the frame and the live-out registers --
 * is the generated slice in r3_native_bink_slices.h (tools/gen_r3_bink_slices.py
 * proves on the lifted code that its data stores are exactly the 64 dst bytes,
 * in row order, and that every other store is a frame spill).
 *
 * The kernels decline (nothing written) unless the rows are separate: dst rows
 * do not share a quadword with each other, with the src/ref rows (except the
 * same rows, in place) or with the frame, and no row wraps the LS. Called from
 * r3nj_blk_gate (r3_native_jobs.c) with the state at the block start. */
#include "spu_context.h"
#include "spu_helpers.h"
#include "r3_native_jobs.h"
#include <string.h>

#define BK_LS 0x40000u

typedef struct { uint32_t dst, stride; uint8_t out[64]; } bk_fin;

static inline u128 bk_lsr(const uint8_t* ls, uint32_t a)
{
    const uint8_t* p = ls + (a & (BK_LS - 16u));
    u128 v;
    for (int i = 0; i < 4; i++)
        v._u32[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
                    ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
    return v;
}
static inline void bk_lsw(uint8_t* ls, uint32_t a, u128 v)
{
    uint8_t* p = ls + (a & (BK_LS - 16u));
    for (int i = 0; i < 4; i++) {
        p[i * 4] = (uint8_t)(v._u32[i] >> 24); p[i * 4 + 1] = (uint8_t)(v._u32[i] >> 16);
        p[i * 4 + 2] = (uint8_t)(v._u32[i] >> 8); p[i * 4 + 3] = (uint8_t)v._u32[i];
    }
}
/* a data quadword as the lifted block saw it: the dst bytes in `done` (bit
 * r*8+c) already hold their result, everything else is still the input */
static inline u128 bk_dload(const uint8_t* ls, const bk_fin* f, uint64_t done, uint32_t a)
{
    uint8_t q[16];
    const uint32_t qa = a & (BK_LS - 16u);
    memcpy(q, ls + qa, 16);
    for (int i = 0; i < 64; i++)
        if ((done >> i) & 1u) {
            const uint32_t b = (f->dst + (uint32_t)(i >> 3) * f->stride + (uint32_t)(i & 7)) & (BK_LS - 1u);
            if ((b & ~15u) == qa) q[b & 15u] = f->out[i];
        }
    return bk_lsr(q, 0);
}

#include "r3_native_bink_slices.h"

/* quadword span [lo, hi] of row r of a block */
static inline uint32_t bk_rlo(uint32_t base, uint32_t stride, int r) { return (base + (uint32_t)r * stride) >> 4; }
static inline uint32_t bk_rhi(uint32_t base, uint32_t stride, int r) { return (base + (uint32_t)r * stride + 7u) >> 4; }

/* 8 rows inside the LS, each row's quadwords after the previous row's */
static int bk_rows_ok(uint32_t base, uint32_t stride)
{
    if (base >= BK_LS || stride >= BK_LS || (uint64_t)base + 7u * (uint64_t)stride + 8u > BK_LS) return 0;
    for (int r = 1; r < 8; r++)
        if (bk_rlo(base, stride, r) <= bk_rhi(base, stride, r - 1)) return 0;
    return 1;
}
/* no quadword of block a is a quadword of block b */
static int bk_rows_apart(uint32_t a, uint32_t sa, uint32_t b, uint32_t sb)
{
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++)
            if (bk_rlo(a, sa, i) <= bk_rhi(b, sb, j) && bk_rlo(b, sb, j) <= bk_rhi(a, sa, i)) return 0;
    return 1;
}
/* no row quadword in the LS byte range [lo, hi) */
static int bk_rows_clear(uint32_t base, uint32_t stride, uint32_t lo, uint32_t hi)
{
    if (hi > BK_LS) hi = BK_LS;
    for (int r = 0; r < 8; r++)
        if (bk_rlo(base, stride, r) <= ((hi - 1u) >> 4) && (lo >> 4) <= bk_rhi(base, stride, r)) return 0;
    return 1;
}
static void bk_store(uint8_t* ls, const bk_fin* f)
{
    for (int r = 0; r < 8; r++)
        memcpy(ls + f->dst + (uint32_t)r * f->stride, f->out + r * 8, 8);
}

int r3nj_bink_mc_add(uint8_t* ls, u128* gpr)
{
    bk_fin f;
    const uint32_t d = gpr[80]._u32[0] & ~1u, s = gpr[3]._u32[0], st = gpr[79]._u32[0];
    const uint32_t fr = gpr[127]._u32[0];
    if (!bk_rows_ok(d, st) || !bk_rows_ok(s, st)) return 0;
    if (d != s && !bk_rows_apart(d, st, s, st)) return 0;
    /* the frame slots the block uses: r127 + 0x510 .. 0x1740 */
    if (fr >= BK_LS || fr + 0x1800u > BK_LS) return 0;
    if (!bk_rows_clear(d, st, fr + 0x500u, fr + 0x1800u) || !bk_rows_clear(s, st, fr + 0x500u, fr + 0x1800u)) return 0;
    f.dst = d; f.stride = st;
    for (int r = 0; r < 8; r++) {
        const uint8_t* pd = ls + d + (uint32_t)r * st;
        const uint8_t* ps = ls + s + (uint32_t)r * st;
        for (int c = 0; c < 8; c++) f.out[r * 8 + c] = (uint8_t)(pd[c] + ps[c]);
    }
    bk_slice_7068(ls, gpr, &f);
    bk_store(ls, &f);
    return 1;
}

int r3nj_bink_res_add(uint8_t* ls, u128* gpr)
{
    bk_fin f;
    const uint32_t d = gpr[80]._u32[0], sd = gpr[82]._u32[0];
    const uint32_t s = gpr[91]._u32[0], ss = gpr[83]._u32[0];
    const uint32_t fr = gpr[1]._u32[0];
    /* ref bytes 1/4/5 of row 0 are aligned with rotate counts the caller
     * (0xDDA8) left in r115/r118/r104 = r91+14/+17/+18; only the low 4 bits count */
    if (((gpr[115]._u32[0] - s - 14u) | (gpr[118]._u32[0] - s - 17u) | (gpr[104]._u32[0] - s - 18u)) & 15u)
        return 0;
    if (!bk_rows_ok(d, sd) || !bk_rows_ok(s, ss)) return 0;
    if (!(d == s && sd == ss) && !bk_rows_apart(d, sd, s, ss)) return 0;
    /* frame: r1 .. r1+0x580 (residue, spills, saved registers, caller's r0 slot) */
    if (fr >= BK_LS || fr + 0x580u > BK_LS || (fr & 15u)) return 0;
    if (!bk_rows_clear(d, sd, fr, fr + 0x580u) || !bk_rows_clear(s, ss, fr, fr + 0x580u)) return 0;
    f.dst = d; f.stride = sd;
    /* residue byte order: Bink's 2x2-pair scan (measured on the lifted block) */
    static const uint8_t rmap[64] = {
         0,  1,  4,  5,  8,  9, 12, 13,   2,  3,  6,  7, 10, 11, 14, 15,
        24, 25, 44, 45, 16, 17, 20, 21,  26, 27, 46, 47, 18, 19, 22, 23,
        28, 29, 32, 33, 48, 49, 52, 53,  30, 31, 34, 35, 50, 51, 54, 55,
        36, 37, 40, 41, 56, 57, 60, 61,  38, 39, 42, 43, 58, 59, 62, 63 };
    const uint8_t* res = ls + fr + 0x20u;
    for (int r = 0; r < 8; r++) {
        const uint8_t* ps = ls + s + (uint32_t)r * ss;
        for (int c = 0; c < 8; c++) f.out[r * 8 + c] = (uint8_t)(ps[c] + res[rmap[r * 8 + c]]);
    }
    bk_slice_dec4(ls, gpr, &f);
    bk_store(ls, &f);
    return 1;
}

/* Can the lifted block of kernel k (state at its start: gpr) write LS byte a?
 * Its stores are the dst rows and the frame (proved by the generator). */
int r3nj_bink_blk_owns(int k, const u128* gpr, uint32_t a)
{
    uint32_t d, st, flo, fhi;
    if (k == R3NJ_K_BINK_MC_ADD) {
        d = gpr[80]._u32[0] & ~1u; st = gpr[79]._u32[0];
        flo = gpr[127]._u32[0] + 0x500u; fhi = flo + 0x1300u;
    } else {
        d = gpr[80]._u32[0]; st = gpr[82]._u32[0];
        flo = gpr[1]._u32[0]; fhi = flo + 0x580u;
    }
    if (a - flo < fhi - flo) return 1;
    for (int r = 0; r < 8; r++)
        if ((a >> 4) >= bk_rlo(d, st, r) && (a >> 4) <= bk_rhi(d, st, r)) return 1;
    return 0;
}
