/*
 * R3_NATIVE_EMIT (NATIVE_RE §14; the R3 copy of R2's r2_native_rec.h, §9.8 item 2e): the per-guest-draw description
 * records of the tie runs (pre-pass 007867A0, ...) that project/r3_native*.cpp compute from the game's own data at the
 * record-run callback, handed to the
 * RSX side (VKR3Native.cpp) which draws them natively into the shadow-mode oracle's private targets.
 * Plain C, shared by the port (PPU thread) and the RSX thread; no Vulkan / RPCS3 dependency.
 */
#pragma once
#include <stdint.h>

enum {
    R3NV_D_DEFERRED = 1u << 0,   /* 007840D0 deferred-patch draw: the index range is unknown at the callback */
    R3NV_D_HAS1690  = 1u << 1,
    R3NV_D_HAS181C  = 1u << 2,   /* r181c / r1820 valid (written by this draw or an earlier one of the run) */
    R3NV_D_HAS1834  = 1u << 3,
    R3NV_D_HAS183C  = 1u << 4,
    R3NV_D_UNP      = 1u << 5,   /* unpredicted state (08E4 from the FP ring, 1A00-1BFF, 1840-187C) may change at this draw */
    R3NV_D_REP      = 1u << 6,   /* the draw closes a report (rep valid) */
    R3NV_D_CLR      = 1u << 7,   /* the draw opens a report (zpass clear) */
    R3NV_D_COVF     = 1u << 8,   /* more constants than R3NV_MAX_C: cid/cv incomplete */
    R3NV_D_WOVF     = 1u << 9,   /* more register words than R3NV_MAX_W: wm/wv incomplete */
    R3NV_D_FPH      = 1u << 10,  /* fp_len / fp_hash valid: the FP ucode at SHADER_PROGRAM (a ring copy of the patched FP) */
    R3NV_D_COND     = 1u << 11,  /* the run wrote SET_RENDER_ENABLE (0x1E98) before this draw: it may render conditionally */
    R3NV_D_ARRAYS   = 1u << 12,  /* DRAW_ARRAYS (sky dome): prim / first / count are the vertex range; also DEFERRED so
                                    an indexed-only consumer skips it */
};

enum { R3NV_MAX_C = 64, R3NV_MAX_W = 128 };

struct r3nv_ndraw {
    uint32_t flags;
    uint32_t r1738, r1690, r181c, r1820, r1834, r183c, rep;
    uint32_t first;              /* DRAW_INDEX_ARRAY first index (24 bits, as the 0x1824 words carry it) */
    uint32_t count;              /* indices (the words split it into 256-index chunks: first + c, contiguous) */
    uint32_t nc;                 /* transform constants the callback writes for this draw */
    uint16_t cid[R3NV_MAX_C];
    uint32_t cv[R3NV_MAX_C][4];  /* raw f32 bits, the order the guest stores them (host u32 values) */
    /* every NV4097 register word the run has written up to this draw (method, value; FIFO order of last writes is
       irrelevant, one entry per method). R3 records always fill it (the fixed fields above mirror the common ones). */
    uint32_t nw;
    uint16_t wm[R3NV_MAX_W];
    uint32_t wv[R3NV_MAX_W];
    uint32_t fp_len, fp_hash;    /* R3NV_D_FPH: FNV-1a 32 over fp_len bytes of FP ucode (memory byte order) */
};

#ifdef __cplusplus
extern "C" {
#endif
/* VKR3Native.cpp: queue one run's records for the RSX thread, keyed by its FIFO-diff callback seq (only called with
   R3_NATIVE=shadow and R3_NATIVE_EMIT=1, in capture frames). n == 0 is valid (gate closed). */
void r3nv_push_run(uint32_t seq, const struct r3nv_ndraw* d, uint32_t n);
#ifdef __cplusplus
}
#endif
