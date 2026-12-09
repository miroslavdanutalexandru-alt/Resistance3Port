/*
 * R3_NATIVE: the screen pixel-count queries 0073F32C, bucket 0x5A (NATIVE_RE §14.20; R3_BUCKET_MAP.md §A lists it as
 * "HUD / overlay": it is one full-screen query quad per record). One call per run: 007E6AD8(gctx, 0, 0, 0) (the
 * enabled vertex arrays off), then for every record (stride 0x10) 0073E7CC(gctx, idx = rec + 4):
 *   side      a 16-byte entry {OPD 0x00EF7AB0, idx, [0x00F243E0] - 0x4C, -} carved below [0x012D70A4] (not FIFO)
 *   17C8 = 1  (CLEAR_REPORT_VALUE ZPASS)
 *   unit 0    1A00..1A18 = [0x012B28B4..0x012B28CC] (1A04 with bit 0x4000 cleared), 1840 = [0x012B28D0]
 *   VP        p = [0x00FE8420], uploaded every record (no cache test, the context's +0x60 is not updated): as 00B79CCC
 *   FP        f = [0x00FCABB0]; [f+0x14] != 0: slot 0's constants patched in the ucode with
 *             {[0x012B2A10 + 8 idx], [0x012B2A14 + 8 idx], 0x012B0000, 0x012B0000} (halves swapped), then (as when
 *             [f+0xC] == 0) a ring copy: 08E4 unpredicted; 08E4, 1D60 = [f+8], 0B40..0B64 every record (as 00B79884)
 *   0A74 = 0, 0A70 = 0; ([0x012B2B94] & 2) == 0: 0324 = 0, 0370 = 0; 1714 = 0 (x3)
 *   QUADS     immediate: 1888 (s, t), 1500 (x, y, 0) for (0,0 / 0,0), (0,1 / 0,H), (1,1 / W,H), (1,0 / W,0) with
 *             W = (float)[0x012B1F20], H = (float)[0x012B1F24] (vcfux of the two lvlx loads)
 *   1800      ((([0x00F243E0] - 0x4C) << 4) + 0x1000) | 0x01000000; 1D6C = 0x490, 1D70 = 1; EB00 (subchannel 7,
 *             user command = the side entry); 0A74 = 1, 0A70 = 1, 0324 = 0x01010101, 0370 = 0xFFF0
 * RE: tmp\audit\native\r3\hud\ (d73F32C / d73E7CC / d7E6AD8 / d902FD8).
 */
#include "r3_native_ncs.h"

namespace r3nv {

namespace {

uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

} // namespace

bool screen_query(ppu_context*, uint32_t, uint32_t recs, uint32_t n, Ncs& s)
{
    const uint32_t p = ld32(0x00FE8420u), f = ld32(0x00FCABB0u);
    if (n && (!ea_ok(recs) || !ea_ok(p) || !ea_ok(f) || ld16(p) > 0x200 || ld16(p + 0x16) > 0x200)) {
        s.unsupported = true;
        return false;
    }
    s.formats(0, 0, 0);
    const uint32_t W = fbits((float)ld32(0x012B1F20u)), H = fbits((float)ld32(0x012B1F24u)), one = 0x3F800000u;
    const uint32_t rep = (((ld32(0x00F243E0u) - 0x4Cu) << 4) + 0x1000u) | 0x01000000u;
    for (uint32_t i = 0; i < n; i++) {
        s.clr(1);
        for (uint32_t w = 0; w < 7; w++) s.reg[0x1A00 + 4 * w] = ld32(0x012B28B4u + 4 * w) & (w == 1 ? ~0x4000u : ~0u);
        s.reg[0x1840] = ld32(0x012B28D0u);
        s.vp_cur = ~0u;
        s.vp(p);
        s.fp_cur = ~0u;
        s.fp(f);
        s.reg[0x0A74] = 0; s.reg[0x0A70] = 0;
        if (!(ld32(0x012B2B94u) & 2)) { s.reg[0x0324] = 0; s.reg[0x0370] = 0; }
        s.reg[0x1714] = 0;
        const uint32_t v[4][5] = {{0, 0, 0, 0, 0}, {0, one, 0, H, 0}, {one, one, W, H, 0}, {one, 0, W, 0, 0}};
        for (const auto& q : v) {
            s.imm(0x1888, q[0]); s.imm(0x188C, q[1]);
            s.imm(0x1500, q[2]); s.imm(0x1504, q[3]); s.imm(0x1508, q[4]);
        }
        s.draw_arrays(8, nullptr, 0);
        s.rep(rep);
        s.reg[0x1D6C] = 0x490; s.reg[0x1D70] = 1;
        s.reg[0x0A74] = 1; s.reg[0x0A70] = 1; s.reg[0x0324] = 0x01010101u; s.reg[0x0370] = 0xFFF0u;
    }
    return true;
}

} // namespace r3nv
