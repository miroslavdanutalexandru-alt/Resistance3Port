/*
 * R3_NATIVE: the shrub main buckets (NATIVE_RE §16d; tmp\audit\native\r3\R3_BUCKET_MAP.md), registrar 0078F900:
 *   0x21  007949F0 (OPD 0x00EF7C30): the shrub material pass after the pre-pass (00792D40): per flag change the
 *         prebuilt block 4 (flags & 2) or 5 (007E8938) and the vertex formats [0x00CF5874] / [0x00CF587C] with the
 *         previous flags as the mask (007E6AD8), per record packet (rec+8 >> 2) & 0x3F (007E8A0C), the material helper
 *         007916F0 (flags & 2) / 00791D40, 1738 / c[18] / c[19], unit 13 by inst+0x7C bit 1 (007614B0), the
 *         pre-pass occlusion report as conditional render (1E98), indices 0..count-1. flags & 8: 00793A80 takes the
 *         rest of the run (not modelled: unsupported).
 *   0x22  00797198 (OPD 0x00EF7C50): block 6 once, unit 4 = 0085C3AC(0x01353F80), formats [0x00CF5874] mask 0x1F per
 *         record, packet k (+ 8 with a second material), the helper 00792370, the same draw.
 *   0x25  00799988 (OPD 0x00EF7C80) / 0x26 007995E8 (OPD 0x00EF7C78): the far depth-range viewport of 00799248 (r3_native_shrub.cpp) around 007949F0 /
 *         00797198.
 * Both stop before a record when the FIFO room is under 0x8000 bytes (as 00792D40): no draws when it already is at
 * the start, unsupported when the run may cross it.
 * RE: tmp\audit\native\r3\shrub\d7949F0.txt, d797198.txt, d799988.txt, d7995E8.txt, d_mat.txt, d_mat2.txt, mat.c.
 */
#include "r3_native_shrub_mat.h"

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
inline uint32_t fmul_bits(uint32_t a, uint32_t b) { return uf(fu(a) * fu(b)); }   /* single x single: one rounding */

void c19(ppu_context* ctx, uint32_t in, uint32_t* out)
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

uint32_t room()
{
    const uint32_t c = ld32(0x012D7090u + 4 * ld32(0x012B1FD8u));
    if (!ea_ok(c)) return 0;
    const int32_t r = (int32_t)((ld32(FIFO_LIMIT) & ~0xFu) - ((ld32(c + 8) + 0xFu) & ~0xFu));
    return r < 0 ? 0u : (uint32_t)r;
}

uint32_t fp_of(ShrubMatKind kind, bool mat2, uint32_t sel, bool r7 = false)
{
    const uint32_t base = kind == SHM_16F0 ? 0xB2u : kind == SHM_1D40 ? 0x132u : 0x1C2u;
    return ld32(0x00FCAA40u + 4 * (((mat2 ? 0x40u : 0u) | (r7 ? 0x20u : 0u) | sel) + base));
}

/* an upper bound of the bytes a run writes (state + draw words, an FP ring copy per patched FP) */
uint32_t worst_bytes(uint32_t recs, uint32_t n, bool k22)
{
    uint32_t b = 0x400;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, inst = ld32(rec + 4), flags = ld16(rec + 2) >> 12;
        const ShrubMatKind kind = k22 ? SHM_2370 : (flags & 2) ? SHM_16F0 : SHM_1D40;
        const uint32_t fp = fp_of(kind, ld16(inst + 0x52) != 0xFFFF, ld32(rec + 8) & 0xFF);
        b += 0x500 + 4 * ((ld16(inst + 0x48) + 255u) >> 8);
        if (!ea_ok(fp) || ld32(fp + 0x14)) b += 0x2000;
    }
    return b;
}

/* 1680-1690, the gate (0A6C / 0A70), 00761230(1, 1, 1): units 6 / 5 / 13, c[20] = 1 */
void prologue(Ncs& s)
{
    const bool gate = ld8(ld32(0x00F1F070u) + 0x1C) != 0;
    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u; s.reg[0x1688] = 0x8000000Cu;
    s.reg[0x168C] = 0x80000010u; s.reg[0x1690] = 0x80000014u;
    if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }
    else s.reg[0x0A70] = 1;
    s.texture(6, gate ? 0x012B2914u : 0x012B2220u);
    s.texture(5, ld32(0x012C8A68u));
    s.texture(13, ld32(0x012C5E34u));
    s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
}

/* the record's draw state after the material: unit 13 toggle, 1E98, the indices */
struct Tail {
    bool u13 = true;
    void unit13(Ncs& s, uint32_t inst)
    {
        const bool bit = (ld8(inst + 0x7C) & 2) != 0;
        if (bit && u13) { shrub_unit13(s, false); u13 = false; }
        else if (!bit && !u13) { shrub_unit13(s, true); u13 = true; }
    }
};

uint32_t report_of(uint32_t rec)
{
    const uint32_t idx = ld32(rec + 8) >> 16;
    return idx < ld32(0x012C93E8u) ? ld32(0x012C93ECu) + idx : 0;
}

void cond(Ncs& s, uint32_t r) { s.reg[0x1E98] = (r ? 0x02000000u : 0x01000000u) | ((r << 4) + 0x1000u); }

void draw(Ncs& s, uint32_t inst)
{
    const uint32_t cnt = ld16(inst + 0x48);
    if (!cnt) return;
    const uint32_t ib = ld32(inst + 0x40);
    s.reg[0x181C] = ib & 0x1FFFFFFFu;
    s.reg[0x1820] = ib >> 31 | 0x10u;
    s.draw(0, cnt, false);
}

/* the room check of the loop: false = stop the model (no draws at all, or unsupported) */
bool room_ok(uint32_t recs, uint32_t n, bool k22, Ncs& s)
{
    const uint32_t r = room();
    if (r < 0x8000) return false;
    if (r - 0x8000 < worst_bytes(recs, n, k22)) { s.unsupported = true; return false; }
    return true;
}

bool main21(ppu_context* ctx, uint32_t recs, uint32_t n, Ncs& s)
{
    prologue(s);
    if (!n) return true;
    if (!room_ok(recs, n, false, s)) return !s.unsupported;
    const uint32_t mats = ld32(0x012B6500u);
    ShrubMatCache mc;
    Tail t;
    uint32_t prev = ~0u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, r17 = ld32(rec + 8), inst = ld32(rec + 4);
        const uint32_t report = report_of(rec);
        uint32_t v19[4];
        c19(ctx, inst + 0x60, v19);
        const uint32_t flags = ld16(rec + 2) >> 12, mat = mats + (uint32_t)ld16(inst + 0x50) * 0x80;
        if (flags != prev) {
            if (flags & 8) { s.unsupported = true; return false; }   /* 00793A80 */
            if (flags & 2) { s.call(4); s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), ~0u); }
            else { s.call(5); s.formats(ld32(0x00CF587Cu), ld32(0x00CF5878u), ~0u); }
            prev = flags;
        }
        s.packet((r17 >> 2) & 0x3F);
        const uint32_t m2 = ld16(inst + 0x52), mat2 = m2 == 0xFFFF ? 0 : mats + m2 * 0x80;
        shrub_material(s, mc, (flags & 2) ? SHM_16F0 : SHM_1D40, mat, mat2, inst, r17 & 0xFF);
        s.reg[0x1738] = ld32(inst + 0x44) & 0x7FFFFFFFu;
        s.cst_ea(18, inst + 0x70);
        s.cst(19, v19[0], v19[1], v19[2], v19[3]);
        t.unit13(s, inst);
        cond(s, report);
        draw(s, inst);
    }
    return true;
}

bool main22(ppu_context* ctx, uint32_t recs, uint32_t n, Ncs& s)
{
    s.call(6);
    prologue(s);
    s.texture(4, 0x01353F80u + 0x30E0u);   /* 0085C3AC(0x01353F80) */
    if (!n) return true;
    if (!room_ok(recs, n, true, s)) return !s.unsupported;
    const uint32_t mats = ld32(0x012B6500u);
    ShrubMatCache mc;
    Tail t;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, r12 = ld32(rec + 8), inst = ld32(rec + 4);
        const uint32_t report = report_of(rec), mat = mats + (uint32_t)ld16(inst + 0x50) * 0x80;
        const uint32_t m2 = ld16(inst + 0x52), mat2 = m2 == 0xFFFF ? 0 : mats + m2 * 0x80;
        s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), 0x1F);
        s.packet(((r12 >> 2) & 0x3F) + (mat2 ? 8 : 0));
        shrub_material(s, mc, SHM_2370, mat, mat2, inst, r12 & 0xFF);
        cond(s, report);
        t.unit13(s, inst);
        uint32_t v19[4];
        c19(ctx, inst + 0x60, v19);
        s.cst_ea(18, inst + 0x70);
        s.reg[0x1738] = ld32(inst + 0x44) & 0x7FFFFFFFu;
        s.cst(19, v19[0], v19[1], v19[2], v19[3]);
        draw(s, inst);
    }
    return true;
}

/* 00799988 / 007995E8: 00799248's far depth-range viewport (see shrub_far) */
void far_viewport(Ncs& s)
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
}

} // namespace

void shrub_material(Ncs& s, ShrubMatCache& c, ShrubMatKind kind, uint32_t mat, uint32_t mat2, uint32_t inst, uint32_t sel, bool r7)
{
    const uint32_t fp = fp_of(kind, mat2 != 0, sel, r7), matid = ld16(inst + 0x50);
    if (kind != SHM_2370) {   /* c[4] = {x, y, x, x * k2}, x / y = u16 inst+0x68 / 0x6A * k1 (vcfux, vmaddfp -0) */
        const uint32_t k1 = ld32(0x00791318u), k2 = ld32(0x0079131Cu);
        const uint32_t x = fmul_bits(uf((float)ld16(inst + 0x68)), k1), y = fmul_bits(uf((float)ld16(inst + 0x6A)), k1);
        s.cst(4, x, y, x, fmul_bits(x, k2));
    }
    const bool mdiff = matid != c.mat, fdiff = fp != c.fp;
    if (r7) s.fp_program(fp);   /* 007913F8(inst, 1, fp, changed): 08E4 when not re-bound below (same state when it is) */
    bool changed = mdiff || fdiff;
    if (changed) {
        c.fp = fp;   /* 00B9C5D0 (00792370) / 00BAB4F4 patch the FP's constants (ring FPs: unpredicted 08E4) */
        if (kind == SHM_1D40) s.fp(fp);
        if (mdiff) {
            c.mat = matid;
            for (uint32_t u = 0; u < 4; u++) s.texture(u, ld32(mat + 4 * u));
            s.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);
            s.reg[0x183C] = (ld8(inst + 0x56) & 2) == 0;
        }
    }
    s.cst(21, ld32(mat + 0x30), fmul_bits(ld32(mat + 0x34), ld32(inst + 0x6C)), 0, 0);
    if (!mat2) c.mat2 = ~0u;
    else {
        const uint32_t m2 = ld16(inst + 0x52);
        if (m2 != c.mat2 || fdiff) {
            changed = true;
            if (m2 != c.mat2) for (uint32_t u = 0; u < 4; u++) s.texture(8 + u, ld32(mat2 + 4 * u));
        }
        c.mat2 = m2;
        const uint32_t lm = ld8(inst + 0x58);
        s.texture(0xC, lm == 0xFF ? 0x012B2220u : ld32(0x012B65E0u) + lm * 0x20);
    }
    if (changed) s.fp(fp);
    if (kind == SHM_16F0) {
        const uint32_t t4 = ld32(0x012B65A8u) + (uint32_t)ld16(inst + 0x4E) * 0x40;
        s.texture(4, t4);
        s.texture(0xE, t4 + 0x20);
    }
    if (sel & 6) s.texture(7, ld32(0x012B6600u) + (uint32_t)ld8(inst + 0x59) * 0x80 + ld32(mat + 0x40) * 0x20);   /* 00BAE1F8 / 00BAA7E0 */
    else if (s.tex[7]) { s.tex[7] = 0; s.unp = true; }                                                              /* 1AEC = 0 */
}

bool shrub_main_21(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { return main21(ctx, recs, n, s); }
bool shrub_main_22(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { return main22(ctx, recs, n, s); }
bool shrub_far_25(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { far_viewport(s); return main21(ctx, recs, n, s); }
bool shrub_far_26(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { far_viewport(s); return main22(ctx, recs, n, s); }

} // namespace r3nv
