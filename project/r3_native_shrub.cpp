/*
 * R3_NATIVE: the shrub / foliage family (NATIVE_RE §16; tmp\audit\native\r3\R3_BUCKET_MAP.md). The registrar 0078F900
 * binds twelve buckets; modelled here:
 *   3 / 5 / 0xE  00792D40 (OPD 0x00EF7C28): the shrub main pass, the R3 counterpart of R2's 00675F70 (r2_native_shrub.cpp)
 *   7            00799248 (OPD 0x00EF7C70): the far-depth-range variant: VIEWPORT / CLIP_MIN_MAX with the depth range
 *                [cfg+0x48, 1] around a call of 00792D40 with the same records
 * The other shrub buckets have their own files: 0x21 / 0x22 / 0x25 / 0x26 in r3_native_shrub_main.cpp, 0x38 / 0x39 /
 * 0x3E in r3_native_shrub2.cpp. 0x2E 00798DD8 is not modelled (no k_families line: the guest callback runs, the oracle
 * does not judge the run): it re-dispatches records of other buckets through each record's own callback.
 *
 * 00792D40(records, n): records 0x10: u16 +2 >> 12 flags, +4 the instance, u16 +8 report index, byte +9 (first record)
 * alpha-to-coverage, +0xC (first record) the 3 rows c[25..27]. One draw per record: indices 0..count-1 of the instance's
 * index buffer (+0x40 181C / 1820, u16 +0x48 count), 1738 = +0x44, c[18] = +0x70, c[19] = 00762F34(+0x60), material
 * u16 +0x50 (c21 / 031C / 183C / units 0-3 / c22), second material u16 +0x52 and lightmap byte +0x58 (flags & 1).
 * RE: tmp\audit\native\r3\shrub\d792d40.txt, d799248.txt (capstone + VMX words), cb.c (Ghidra), r3\disc\d8.c
 * (00BAE0E4: 3 rows at c[id]).
 */
#include "r3_native_ncs.h"

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

void c19_leaf(ppu_context* ctx, uint32_t in, uint32_t* out)
{
    const uint32_t r1 = (uint32_t)ctx->gpr[1];
    const uint32_t out_ea = (r1 - 0x800) & ~0xFu;
    ppu_context c2 = *ctx;
    c2.gpr[1] = (r1 - 0x400) & ~0xFu;
    c2.gpr[3] = out_ea;
    c2.gpr[4] = in;
    func_00762F34(&c2);
    for (uint32_t i = 0; i < 4; i++) out[i] = ld32(out_ea + 4 * i);
}

/* 00792D40 stops before a record when the room of the context [0x012D7090 + 4 * [0x012B1FD8]] to the low-water end is
   under 0x8000 bytes */
uint32_t fifo_room()
{
    const uint32_t c = ld32(0x012D7090u + 4 * ld32(0x012B1FD8u));
    if (!ea_ok(c)) return 0;
    const int32_t r = (int32_t)((ld32(FIFO_LIMIT) & ~0xFu) - ((ld32(c + 8) + 0xFu) & ~0xFu));
    return r < 0 ? 0u : (uint32_t)r;
}

/* an upper bound of the bytes 00792D40 writes for records [0, n) (flag-change uploads included) */
uint32_t worst_bytes(uint32_t recs, uint32_t n, uint32_t c8)
{
    uint32_t b = 0x400, prev = ~0u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, inst = ld32(rec + 4), flags = ld16(rec + 2) >> 12;
        b += 0x300 + 4 * ((ld16(inst + 0x48) + 255u) >> 8);
        if (flags != prev) {
            const uint32_t p = ld32(0x00FE8400u + ((flags | c8) + 0x82) * 4);
            b += 0x400 + 16u * ld16(p) + 0x20u * ld16(p + 0x16);
            prev = flags;
        }
    }
    return b;
}

bool shrub_main(ppu_context* ctx, uint32_t recs, uint32_t n, Ncs& s)
{
    const uint32_t cfg = ld32(0x00F1F070u);
    if (ld8(cfg + 0x1C) == 0) return true;
    const bool a2c = ((ld32(recs + 8) >> 8) & 0xFF) != 0;
    const bool msaa = ((ld32(ld32(ld32(cfg + 0x10) + 0x3C) + 0xC) >> 12) & 0xF) != 0;
    const uint32_t c8 = a2c ? 8u : 0u, fpbase = a2c ? 0x2E7u : 0x2D7u;
    if (a2c) {
        s.texture(5, 0x012B22C0u);
        if (msaa) s.reg[0x1D7C] = 0xFFFF0011u;
    }
    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u; s.reg[0x1688] = 0x8000000Cu;
    s.reg[0x168C] = 0x80000010u; s.reg[0x1690] = 0x80000014u;
    s.reg[0x0304] = 0; s.reg[0x0A70] = 1; s.reg[0x0A74] = 1;
    s.reg[0x1E98] = 0x01001000u;
    s.reg[0x0310] = 1; s.reg[0x0314] = 0x80030001u; s.reg[0x0318] = 0;
    s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
    {
        const uint32_t rows = ld32(recs + 0xC);
        for (uint32_t j = 0; j < 3; j++) s.cst_ea(25 + j, rows + 0x10 * j);
    }
    if (!n) return true;
    const uint32_t room = fifo_room();
    if (room < 0x8000) return true;                                  /* the loop stops before the first record */
    if (room - 0x8000 < worst_bytes(recs, n, c8)) { s.unsupported = true; return false; }   /* may stop inside */

    const uint32_t rep_n = ld32(0x012C93E8u), rep_base = ld32(0x012C93ECu), mat_base = ld32(0x012B6500u);
    uint32_t prev_flags = ~0u, prev_mat = ~0u, fpv = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, inst = ld32(rec + 4);
        const uint32_t idx = ld32(rec + 8) >> 16;
        const uint32_t report = idx < rep_n ? rep_base + idx : 0;
        const uint32_t flags = ld16(rec + 2) >> 12;
        uint32_t v19[4];
        c19_leaf(ctx, inst + 0x60, v19);
        if (flags != prev_flags) {
            const uint32_t mat = mat_base + (uint32_t)ld16(inst + 0x50) * 0x80;
            fpv = ld32(0x00FCAA40u + (fpbase + flags) * 4);
            if (ld8(mat + 0x22) == 0x13) { s.unsupported = true; return false; }   /* 00764608 path: not modelled */
            s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), ld32(0x00F23AFCu + 4 * (flags | c8)));
            s.vp(ld32(0x00FE8400u + ((flags | c8) + 0x82) * 4));
            s.fp(fpv);
            prev_flags = flags;
        }
        if (a2c) s.fp_program(fpv);   /* 00B9C5D0 fade patch + 00B9C3D4 */
        const uint32_t matid = ld16(inst + 0x50);
        if (matid != prev_mat) {
            const uint32_t mat = mat_base + matid * 0x80;
            s.cst(21, ld32(mat + 0x30), ld32(mat + 0x34), 0, 0);
            s.reg[0x031C] = (0x7Fu - (ld8(mat + 0x38) & 0x7F)) << 24;
            s.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0;
            if (flags & 8) s.texture(0, ld32(mat));
            if (!(flags & 2)) s.texture(1, ld32(mat + 4));
            if (!(flags & 4)) {
                s.texture(2, ld32(mat + 8));
                s.texture(3, ld32(mat + 0xC));
                s.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);
            }
            prev_mat = matid;
        }
        if (flags & 1) {
            const uint32_t lm = ld8(inst + 0x58);
            s.texture(0xC, lm == 0xFF ? 0x012B2220u : ld32(0x012B65E0u) + lm * 0x20);
            const uint32_t mat2 = mat_base + (uint32_t)ld16(inst + 0x52) * 0x80;
            if (!(flags & 2)) s.texture(9, ld32(mat2 + 4));
            if (!(flags & 4)) s.texture(0xB, ld32(mat2 + 0xC));
        }
        s.reg[0x1738] = ld32(inst + 0x44) & 0x7FFFFFFFu;
        s.cst_ea(18, inst + 0x70);
        s.cst(19, v19[0], v19[1], v19[2], v19[3]);
        if (report) s.clr(1);
        const uint32_t cnt = ld16(inst + 0x48);
        if (cnt) {
            const uint32_t ib = ld32(inst + 0x40);
            s.reg[0x181C] = ib & 0x1FFFFFFFu;
            s.reg[0x1820] = ib >> 31 | 0x10u;
            s.draw(0, cnt, false);
        }
        if (report) s.rep(((report << 4) + 0x1000u) | 0x1000000u);
    }
    return true;
}

} // namespace

bool shrub_pass(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    return shrub_main(ctx, recs, n, s);
}

/* 00799248: VIEWPORT_HORIZONTAL / VERTICAL = size << [0x0078D8D8] | origin, CLIP_MIN / MAX = [cfg2+0x48] / [0x0078D8DC],
   VIEWPORT_OFFSET = origin + size * [0x0078D8E0] (vmaddfp with -0, vaddfp), z [cfg2+0x48], SCALE = size * k, the y
   scale ^ [0x0078D8E4], z [0x0078D8DC] - [cfg2+0x48] (cfg2 = [[0x00F1F070]+0x10]: x / y +0x20 / 0x24, w / h +0x30 / 0x34;
   vcfux: u32 -> f32 round to nearest). Then 00792D40 (the restore after it follows the last draw). */
bool shrub_far(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    const uint32_t c2 = ld32(ld32(0x00F1F070u) + 0x10);
    const uint32_t x = ld32(c2 + 0x20), y = ld32(c2 + 0x24), w = ld32(c2 + 0x30), h = ld32(c2 + 0x34);
    const uint32_t sh = ld32(0x0078D8D8u) & 31, one = ld32(0x0078D8DCu), mz = ld32(c2 + 0x48);
    const float k = fu(ld32(0x0078D8E0u));
    s.reg[0x0A00] = w << sh | x;
    s.reg[0x0A04] = h << sh | y;
    s.reg[0x0394] = mz;
    s.reg[0x0398] = 0x3F800000u;
    const float sw = (float)w * k, sy = (float)h * k;
    s.reg[0x0A20] = uf((float)x + sw);
    s.reg[0x0A24] = uf((float)y + sy);
    s.reg[0x0A28] = mz;
    s.reg[0x0A2C] = 0;
    s.reg[0x0A30] = uf(sw);
    s.reg[0x0A34] = uf(sy) ^ ld32(0x0078D8E4u);
    s.reg[0x0A38] = uf(fu(one) - fu(mz));
    s.reg[0x0A3C] = 0;
    return shrub_main(ctx, recs, n, s);
}

} // namespace r3nv
