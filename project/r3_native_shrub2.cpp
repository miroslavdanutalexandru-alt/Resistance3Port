/*
 * R3_NATIVE: the shrub family's blended / special buckets (NATIVE_RE §16; r3_native_shrub.cpp has the main pass 3 / 5 /
 * 0xE and bucket 7; native-re's r3_native_shrub_main.cpp has 0x21 / 0x22 / 0x25 / 0x26). Modelled here:
 *   0x3E  00796880 (OPD 0x00EF7C48): one fixed VP / FP ([0x00FE8584] / [0x00FCAD00]), blend SRC_ALPHA /
 *         ONE_MINUS_SRC_ALPHA, units 6 / 5 / 13 the defaults (00761230(0, 0, 0)), formats [0x00CF5874] mask 3, c[20]
 *         {1, 1, 1, alpha} from the record byte +9, c[10] the eps-adjusted camera row (007C2EC8), unit 0 = [material]
 *         on a material change, c[18] / 1738 / c[19] and the index draw per record. No reports.
 *   0x38  007953B8 (OPD 0x00EF7C38): blend as 0x3E, 1680-1690, 00761230(1, 1, 0), c[20] / c[10] as 0x3E; per change of
 *         the record flag bit 2: formats [0x00CF5874] + block 4 (set) or [0x00CF587C] + block 5, mask ~0 (007E6AD8);
 *         per record the alpha, packet (rec+8 >> 2) & 0x3F (007E8A0C), the material 007916F0 (bit set) / 00791D40
 *         with r7 = 1 (shrub_material), then the 0x3E tail. No 183C, reports or unit 13 toggle.
 *   0x39  00797A50 (OPD 0x00EF7C58): as 0x38 plus 183C = 1, block 6 and formats mask 0x1F once, unit 4 = 0085C3AC
 *         (0x01353F80); per record the material 00792370 with r7 = 1 (no second material).
 * RE: tmp\audit\native\r3\shrub\d796880.txt, d7953B8.txt, d797A50.txt (capstone), 00B79CCC / 00B79884 / 00761230 /
 * 007C2EC8 disassembled there; 007913F8 (the r7 path of the material helpers) via ppcd3.py.
 */
#include "r3_native_shrub_mat.h"

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

constexpr uint32_t K3E = 0x007953A8u;   /* +0 1.0 (alpha of a 0 byte), +4 eps (c[10].w), +8 1/256 (alpha scale) */
constexpr uint32_t ONE = 0x3F800000u;

uint32_t room_now()
{
    const uint32_t c = ld32(0x012D7090u + 4 * ld32(0x012B1FD8u));
    if (!ea_ok(c)) return 0;
    const int32_t r = (int32_t)((ld32(FIFO_LIMIT) & ~0xFu) - ((ld32(c + 8) + 0xFu) & ~0xFu));
    return r < 0 ? 0u : (uint32_t)r;
}

/* 00761230(a, b, c): unit 6 = a && config gate ? 0x012B2914 : 0x012B2220, unit 5 = b ? [0x012C8A68] : 0x012B2200,
   unit 13 = c ? [0x012C5E34] : 0x012B2200 (each only when the context's cache differs) */
void units(Ncs& s, bool a, bool b, bool c)
{
    s.texture(6, a && ld8(ld32(0x00F1F070u) + 0x1C) != 0 ? 0x012B2914u : 0x012B2220u);
    s.texture(5, b ? ld32(0x012C8A68u) : 0x012B2200u);
    s.texture(13, c ? ld32(0x012C5E34u) : 0x012B2200u);
}

/* c[10] = cfg2 +0x188 / +0x198 / +0x1A8 (007C2EC8) and +0x1B8 - e, e = eps doubled until the difference shows; an
   infinite w never ends in the guest */
bool c10(Ncs& s, uint32_t k)
{
    const uint32_t cfg = ld32(ld32(0x00F1F070u) + 0x10) + 0x180;
    const float w = fu(ld32(cfg + 0x38));
    float e = fu(ld32(k + 4)), r = w - e;
    for (uint32_t j = 0; r == w; j++) {
        if (j == 400) return false;
        e = e + e;
        r = w - e;
    }
    s.cst(10, ld32(cfg + 8), ld32(cfg + 0x18), ld32(cfg + 0x28), uf(r));
    return true;
}

/* c[20] = {1, 1, 1, a ? a * [k+8] : [k]} when the record's byte +9 or the previous one is nonzero */
void alpha(Ncs& s, uint32_t k, uint32_t a, uint32_t& prev)
{
    if (!(a | prev)) return;
    prev = a;
    const float al = a ? (float)a * fu(ld32(k + 8)) : fu(ld32(k));
    s.cst(20, ONE, ONE, ONE, uf(al));
}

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

/* the per-record tail: c[18] = inst+0x70, 1738 = inst+0x44, c[19] = 00762F34(inst+0x60), indices 0..u16 +0x48 of the
   index buffer +0x40 */
void inst_draw(ppu_context* ctx, Ncs& s, uint32_t inst)
{
    uint32_t v19[4];
    c19_leaf(ctx, inst + 0x60, v19);
    s.cst_ea(18, inst + 0x70);
    s.reg[0x1738] = ld32(inst + 0x44) & 0x7FFFFFFFu;
    s.cst(19, v19[0], v19[1], v19[2], v19[3]);
    const uint32_t cnt = ld16(inst + 0x48);
    if (cnt) {
        const uint32_t ib = ld32(inst + 0x40);
        s.reg[0x181C] = ib & 0x1FFFFFFFu;
        s.reg[0x1820] = ib >> 31 | 0x10u;
        s.draw(0, cnt, false);
    }
}

/* whether the per-record room check (stop under 0x8000 bytes) can fire inside the run: 1 never, 0 before the first
   record, -1 maybe */
int room_verdict(uint32_t recs, uint32_t n, uint32_t prologue)
{
    const uint32_t room = room_now();
    if (room < 0x8000) return 0;
    uint64_t b = prologue;
    for (uint32_t i = 0; i < n; i++) b += 0x100 + 4 * ((ld16(ld32(recs + 0x10 * i + 4) + 0x48) + 255u) >> 8);
    return (uint64_t)room - 0x8000 >= b ? 1 : -1;
}

uint32_t vp_bytes(uint32_t p) { return 0x80 + 16u * ld16(p) + 0x20u * ld16(p + 0x16); }

/* as room_verdict, with the material helpers' worst case (textures, constants, an FP ring copy) per record */
int room_verdict_mat(uint32_t recs, uint32_t n)
{
    const uint32_t room = room_now();
    if (room < 0x8000) return 0;
    uint64_t b = 0x600;
    for (uint32_t i = 0; i < n; i++) b += 0x2600 + 4 * ((ld16(ld32(recs + 0x10 * i + 4) + 0x48) + 255u) >> 8);
    return (uint64_t)room - 0x8000 >= b ? 1 : -1;
}

/* 0x38 / 0x39 (shared shape): bucket 0x39 = k39 */
bool shrub_3839(ppu_context* ctx, uint32_t recs, uint32_t n, Ncs& s, bool k39)
{
    const int rv = room_verdict_mat(recs, n);
    s.reg[0x0A70] = 0; s.reg[0x0310] = 1; s.reg[0x0314] = 0x302; s.reg[0x0318] = 0x03030303u;
    if (k39) {
        s.reg[0x183C] = 1; s.call(6);
        s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), 0x1F);
    }
    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u; s.reg[0x1688] = 0x8000000Cu;
    s.reg[0x168C] = 0x80000010u; s.reg[0x1690] = 0x80000014u;
    units(s, true, true, false);
    s.cst(20, ONE, ONE, ONE, ONE);
    if (k39) s.texture(4, 0x01353F80u + 0x30E0u);   /* 0085C3AC(0x01353F80) */
    if (!c10(s, K3E)) { s.unsupported = true; return false; }
    if (!n || rv == 0) return true;
    if (rv < 0) { s.unsupported = true; return false; }
    const uint32_t mats = ld32(0x012B6500u);
    ShrubMatCache mc;
    uint32_t prev_a = 0, prev_f = ~0u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, inst = ld32(rec + 4), w8 = ld32(rec + 8);
        alpha(s, K3E, (w8 >> 8) & 0xFF, prev_a);
        const uint32_t mat = mats + (uint32_t)ld16(inst + 0x50) * 0x80;
        ShrubMatKind kind = SHM_2370;
        if (!k39) {
            const uint32_t f = (ld16(rec + 2) >> 12) & 2;
            if (f != prev_f) {
                prev_f = f;
                if (f) { s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), ~0u); s.call(4); }
                else { s.formats(ld32(0x00CF587Cu), ld32(0x00CF5878u), ~0u); s.call(5); }
            }
            kind = f ? SHM_16F0 : SHM_1D40;
        }
        s.packet((w8 >> 2) & 0x3F);
        shrub_material(s, mc, kind, mat, 0, inst, w8 & 0xFF, true);
        inst_draw(ctx, s, inst);
    }
    return true;
}

} // namespace

bool shrub_3e(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    const uint32_t vp = ld32(0x00FE8584u), fp = ld32(0x00FCAD00u);
    const int rv = room_verdict(recs, n, 0x400 + vp_bytes(vp));
    s.vp(vp);
    s.fp(fp);
    s.reg[0x0A70] = 0; s.reg[0x0310] = 1; s.reg[0x0314] = 0x302; s.reg[0x0318] = 0x03030303u; s.reg[0x183C] = 1;
    units(s, false, false, false);
    s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), 3);
    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u;
    s.cst(20, ONE, ONE, ONE, ONE);
    if (!c10(s, K3E)) { s.unsupported = true; return false; }
    if (!n || rv == 0) return true;
    if (rv < 0) { s.unsupported = true; return false; }
    const uint32_t mats = ld32(0x012B6500u);
    uint32_t prev_a = 0, prev_mat = ~0u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, inst = ld32(rec + 4);
        alpha(s, K3E, (ld32(rec + 8) >> 8) & 0xFF, prev_a);
        const uint32_t matid = ld16(inst + 0x50);
        if (matid != prev_mat) {
            prev_mat = matid;
            s.texture(0, ld32(mats + matid * 0x80));
        }
        inst_draw(ctx, s, inst);
    }
    return true;
}

bool shrub_38(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { return shrub_3839(ctx, recs, n, s, false); }
bool shrub_39(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { return shrub_3839(ctx, recs, n, s, true); }

} // namespace r3nv
