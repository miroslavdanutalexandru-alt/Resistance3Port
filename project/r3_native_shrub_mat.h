/*
 * R3_NATIVE: the shrub material helpers shared by the shrub main buckets (r3_native_shrub_main.cpp) and the other shrub
 * buckets (r3_native_shrub2.cpp): 007916F0 / 00791D40 / 00792370 and the unit-13 toggle 007614B0.
 * RE: tmp\audit\native\r3\shrub\d_mat.txt / d_mat2.txt (capstone), mat.c (Ghidra 007614B0).
 */
#pragma once
#include "r3_native_ncs.h"

namespace r3nv {

/* the caller's caches (the stack words the helpers get by pointer): material id, second material id (0xFFFF... = -1
   when none), FP (0 at start) */
struct ShrubMatCache { uint32_t mat = ~0u, mat2 = ~0u, fp = 0; };

enum ShrubMatKind : int {
    SHM_16F0 = 0,   /* 007916F0: FP base 0xB2, c[4], units 4 / 0xE from u16 inst+0x4E, unit 7 by 00BAE1F8 */
    SHM_1D40 = 1,   /* 00791D40: FP base 0x132, c[4], the FP re-pointed right after the patch */
    SHM_2370 = 2,   /* 00792370: FP base 0x1C2, no c[4], unit 7 by 00BAA7E0 */
};

/* helper(mat, mat2 (0: none), inst, sel byte, r7, &cache.mat, &cache.mat2, &cache.fp); r7 != 0 (buckets 0x38 / 0x39):
   FP index + 0x20, and 007913F8 re-programs the FP (08E4) when the FP is not re-bound */
void shrub_material(Ncs& s, ShrubMatCache& c, ShrubMatKind kind, uint32_t mat, uint32_t mat2, uint32_t inst, uint32_t sel,
                    bool r7 = false);

/* 007614B0(on): unit 13 = [0x012C5E34] (on) or 0x012B2200 (off), cached at gctx+0x50 */
inline void shrub_unit13(Ncs& s, bool on) { s.texture(13, on ? ld32(0x012C5E34u) : 0x012B2200u); }

} // namespace r3nv
