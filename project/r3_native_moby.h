/*
 * R3_NATIVE: the shared moby leaves (r3_native_moby.cpp), for the moby families and the guppy pair path
 * (r3_native_guppy.cpp, 007D5500). One model each, owned by the moby family:
 *   Leaf::ceb20  007CEB20(mesh, inst, lod, vpswap, skin, ctx 0): viewport swap, the instance segment CALL (cached or
 *                built now below [0x012D70A4]), 1714, the draw; with the FIFO room / segment-slot state of the run
 *   cfab8        007CFAB8(W, mat, matid, p4, p5, &mat, &fp, &cull, &f30, &f3c, light): the material / FP step
 *   c20          007CF830(mesh, W, mat, &a8, &ac, &b0): c[20] when the object's tint moved more than [0x00400DD8]
 * RE: tmp\audit\native\r3\moby\d_eb20.txt, d_fab8.txt, d_ba91c.txt, leaves.c (007CF830), NATIVE_RE §14.12.
 */
#pragma once
#include "r3_native_ncs.h"

namespace r3nv {
namespace moby {

struct Leaf {
    Ncs& s;
    uint32_t lim, slack = 0, put0 = 0, worst = 0;
    uint32_t cab00;                                      /* [0x012CAB00]: bit 0 unit 7, bit 1 unit 15 bound by cfab8 */
    std::map<uint32_t, uint32_t> slots;                  /* slot EA -> the value this run stored */
    std::map<uint32_t, std::vector<uint32_t>> segs;      /* slot value -> the words of a segment built in this run */

    explicit Leaf(Ncs& n);
    /* put0 from the current command buffer; false = unreadable (unsupported) */
    bool start();
    /* the callers' room test (([0x012D70A4] & ~0xF) - align16(put) >= 0x8000) with put bounded by put0 + worst:
       1 = room, 0 = the guest stops here, -1 = undecided (unsupported) */
    int room_ok() const;
    void room(uint32_t& lo, uint32_t& hi) const;
    bool seg_words(uint32_t mesh, uint32_t inst, int32_t skin, std::vector<uint32_t>& w) const;
    /* 007CEB20 with ctx 0; false = unsupported (SPU-filled bones, undecided room, unreadable cached segment) */
    bool ceb20(uint32_t mesh, uint32_t inst, uint32_t lod, bool vpswap, int32_t skin);
};

/* the caller-owned caches 007CFAB8 reads through pointers (r8 / r9 / r10 / stack +0x70 / +0x78); the guest never
   writes f30 / f3c back (both callers leave them at -1.0) */
struct FabCache {
    uint32_t mat = ~0u;            /* r8:  the last material id (init -1) */
    uint32_t fp = 0;               /* r9:  the last FP (init 0) */
    uint32_t cull = ~0u;           /* r10: the last 183C value (init -1) */
    uint32_t f30 = 0xBF800000u;    /* stack +0x70: compared with [W+0x30] (fcmpu) */
    uint32_t f3c = 0xBF800000u;    /* stack +0x78: compared with [W+0x3C] */
};

/* 007CFAB8: p4 = the record's +0xC low byte, p5 = the FP column switch (main 0, guppy 6), light = stack +0x80 (0 or
   the 4-float lighting block). Models the FIFO only: the FP constant patches (00B9C5D0 / 00BAB4F4 / 0x012C5F28 rows,
   the light block) write the FP's ucode in memory; 007C2EC8 / 00756D78 (p5 != 0 and not 1 / 2) are FIFO-free
   (native-shrubs: 152-function callee tree, 184 guppy draws). u16 [W+4] & 0x2000 selects the 0x1B2 FP table (its
   007C883C / 00BAA570 rows are in-memory patches too). Always returns true. */
bool cfab8(Leaf& L, FabCache& c, uint32_t W, uint32_t mat, uint32_t matid, uint32_t p4, uint32_t p5, uint32_t light);

/* 007CF830: v = mat +0x24..0x2C (x the float3 [W+8] + 16 * (u16 [W+4] & 0x200 ? mesh[0x28] : 0) unless
   mat[0x23] & 0x10, fmuls); when max |abc - v| (fsubs, fabs, fsel max) > [0x00400DD8]: c[20] = (v, 1.0), abc = v */
void c20(Ncs& s, uint32_t mesh, uint32_t W, uint32_t mat, uint32_t abc[3]);

} // namespace moby
} // namespace r3nv
