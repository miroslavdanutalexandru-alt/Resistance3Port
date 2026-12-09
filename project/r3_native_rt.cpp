/*
 * R3_NATIVE: the RT-subsystem pass of bucket 0x19 (NATIVE_RE §16e; tmp\audit\native\r3\R3_BUCKET_MAP.md, R2 0xC
 * 00660678's twin). 00BAE198 (OPD 0x00EF7BA8) = 00778978(view 0x012C80A0, records, n).
 *
 * Records (appended by 007782D8 / 00775AF8 through 006C14E0): +4 the mesh (stride 0x40, (+0x27 & 7) == 0), +8 the
 * object slot S: S+4 the instance, S+8 the RT entry (its mask +0xD0..0xDC selected the slot).
 * Prologue: 1834 = 0x900, 0324 / 0370 = 0, 0A70 = 1, 0308 / 030C = {0x206, [view+0x92C]}, 0A68 = 1,
 * 1D8C = 0xFFFFFFFF. Per record (the room stop of the moby pre-pass first: ([0x012D70A4] & ~0xF) -
 * align16(put) < 0x8000 stops the loop):
 *   on an RT entry change (the cache starts at 0): 00B7DA10(gctx, entry+0x124) the surface (0200-021C, 022C,
 *   0280-028C, 02B8, 1D88, 1D7C = 0xFFFF0000 | (AA bits of +0xC != 0), 0194 / 0198, 018C, 01B4 / 01B8); the viewport
 *   from the u16 size w = entry+0xF0, h = +0xF2 (lvlx / vsrw 16; vslw [0x00778958]; vcfux, vmaddfp
 *   x [0x0077895C] + -0, vxor [0x00778960]): 0A00 / 0A04 = w / h << 16, 0394 = 0, 0398 = 1.0, 0A20 = w k, 0A24 = h k,
 *   0A28 / 0A2C = 0, 0A30 = w k, 0A34 = h k ^ sign, 0A38 = 1.0, 0A3C = 0; 08C0 / 08C4 = w / h << 16; 1D94 = 1 (CLEAR
 *   depth); c[8..11] = the rows of the transpose of the 4x4 at entry+0 (007C0C60, 007BB440, 00BAA69C); 0A78 / 0A7C:
 *   t = clamp(fmuls([entry+0xBC], [0x00778964]), [0x00778968] (fsel), [0x00778970] (fsub / frsp / fsel)),
 *   0A78 = fmadds(t, [view+0x928] - [view+0x924], [view+0x924]), 0A7C = 2 fmadds(t, [view+0x920] - [view+0x91C],
 *   [view+0x91C]);
 *   1680-1694 when the location bit [inst+0x14] >> 31 changes;
 *   183C = (mat+0x23 & 2) == 0 every record (mat = [0x012B6500] + 0x80 u16 mesh+8);
 *   on a change of a = (mat+0x21 == 0): a = 0 -> FP [0x00FCABA0], 0304 = 1, VP base 0x9E; a = 1 -> FP [0x00FCAA74],
 *   0304 = 0, VP base 0x9A (00B79884);
 *   a = 0 and a material change: unit 0 = [mat] (inline 1A00 / 1840 against the gcm context's unit-0 cache);
 *   on a change of (mesh+0xD, VP base): formats ([0x00CF5884] / [0x00CF5880], mask 3 >> a, when mesh+0xD == 0, else
 *   [0x00CF588C] / [0x00CF5888], mask 0xF >> a) (007E6AD8), VP [0x00FE8400 + 4 (base + mesh+0xD)] (00B79CCC);
 *   007CEB20(mesh, inst, mesh+0xF - 1, no swap, skin -1, ctx 0) (moby::Leaf).
 * The restore after the loop (00B7DA10(0x012B25B0), the view [[rec0+8]+0xC] viewport / c[8..11], 0A68 / 1D8C / 1834
 * / 183C / 0324 / 0370 / 0304 / 1738, arrays >= 3 off) follows the last draw: not judged, not modelled.
 * Unsupported (not judged): an undecided room, a mesh with LOD byte +0xF == 0, the moby leaf's own cases (SPU-filled
 * bones, an unreadable cached segment, a segment build near the room threshold).
 * RE: tmp\audit\native\r3\d778978.txt (capstone), rt\dec_19.c (00775AF8), rt\dB7DA10.txt, rt\dBAA69C.txt,
 * moby\d_b440.txt / d_0c60.txt.
 */
#include "r3_native_moby.h"
#include <cmath>

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
inline double du(uint32_t hi, uint32_t lo) { const uint64_t u = (uint64_t)hi << 32 | lo; double d; memcpy(&d, &u, 8); return d; }

enum : uint32_t { RT_VIEW = 0x012C80A0u, RT_K = 0x00778958u };

/* 00B7DA10(gctx, S): the render surface */
void surface(Ncs& s, uint32_t S)
{
    static const uint8_t r200[8] = {0x04, 0x08, 0x0C, 0x10, 0x20, 0x40, 0x24, 0x14};
    for (uint32_t j = 0; j < 8; j++) s.reg[0x0200 + 4 * j] = ld32(S + r200[j]);
    s.reg[0x022C] = ld32(S + 0x44);
    s.reg[0x0280] = ld32(S + 0x18); s.reg[0x0284] = ld32(S + 0x1C);
    s.reg[0x0288] = ld32(S + 0x28); s.reg[0x028C] = ld32(S + 0x2C);
    s.reg[0x02B8] = ld32(S + 0x4C);
    s.reg[0x1D88] = ld32(S + 0x50);
    s.reg[0x1D7C] = 0xFFFF0000u | (((ld32(S + 0xC) >> 12) & 0xF) != 0 ? 1u : 0u);
    s.reg[0x0194] = ld32(S + 0x30); s.reg[0x0198] = ld32(S + 0x48);
    s.reg[0x018C] = ld32(S + 0x34);
    s.reg[0x01B4] = ld32(S + 0x38); s.reg[0x01B8] = ld32(S + 0x3C);
}

/* the per-entry block of 00778978 (0077909C..00779304) */
void entry_setup(Ncs& s, uint32_t e)
{
    surface(s, e + 0x124);
    const uint32_t sh = ld32(RT_K) & 31, w = ld16(e + 0xF0), h = ld16(e + 0xF2);
    const float k = fu(ld32(RT_K + 4));
    s.reg[0x0A00] = w << sh;
    s.reg[0x0A04] = h << sh;
    s.reg[0x0394] = 0;
    s.reg[0x0398] = 0x3F800000u;
    const float sw = (float)w * k, sy = (float)h * k;   /* vcfux exact for u16, vmaddfp + -0: one rounding */
    s.reg[0x0A20] = uf(sw);
    s.reg[0x0A24] = uf(sy);
    s.reg[0x0A28] = 0;
    s.reg[0x0A2C] = 0;
    s.reg[0x0A30] = uf(sw);
    s.reg[0x0A34] = uf(sy) ^ ld32(RT_K + 8);
    s.reg[0x0A38] = 0x3F800000u;
    s.reg[0x0A3C] = 0;
    s.reg[0x08C0] = w << 16;
    s.reg[0x08C4] = h << 16;
    s.reg[0x1D94] = 1;
    for (uint32_t j = 0; j < 4; j++) s.cst(8 + j, ld32(e + 4 * j), ld32(e + 0x10 + 4 * j), ld32(e + 0x20 + 4 * j), ld32(e + 0x30 + 4 * j));
    /* polygon offset: fmuls, fsel(t, t, f30), frsp, fsel(frsp(t - f29), f29, t), fsubs, fmadds, fadds */
    const double f30 = du(ld32(RT_K + 0x10), ld32(RT_K + 0x14)), f29 = du(ld32(RT_K + 0x18), ld32(RT_K + 0x1C));
    float t = fu(ld32(e + 0xBC)) * fu(ld32(RT_K + 0xC));
    t = t >= 0.0f ? t : (float)f30;
    t = (float)((double)t - f29) >= 0.0f ? (float)f29 : t;
    const float a0 = fu(ld32(RT_VIEW + 0x91C)), a1 = fu(ld32(RT_VIEW + 0x920)), b0 = fu(ld32(RT_VIEW + 0x924)), b1 = fu(ld32(RT_VIEW + 0x928));
    const float fa = std::fmaf(t, a1 - a0, a0), fb = std::fmaf(t, b1 - b0, b0);
    s.reg[0x0A78] = uf(fb);
    s.reg[0x0A7C] = uf(fa + fa);
}

uint32_t vp_bytes(uint32_t p) { return p ? 0x600u + 16u * ld16(p) + 0x20u * ld16(p + 0x16) : 0x600u; }

} // namespace

bool rt_shadow_19(ppu_context* /*ctx*/, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    s.reg[0x1834] = 0x900;
    s.reg[0x0324] = 0; s.reg[0x0370] = 0;
    s.reg[0x0A70] = 1;
    s.reg[0x0308] = 0x206; s.reg[0x030C] = ld32(RT_VIEW + 0x92C);
    s.reg[0x0A68] = 1;
    s.reg[0x1D8C] = 0xFFFFFFFFu;
    if (!n) return true;
    moby::Leaf L(s);
    if (!L.start()) { s.unsupported = true; return false; }
    L.worst = 0x400;
    const uint32_t mats = ld32(0x012B6500u);
    uint32_t prev_entry = 0, prev_loc = ~0u, prev_a = ~0u, prev_mat = ~0u, prev_md = ~0u, prev_base = ~0u, base = ~0u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i, S = ld32(rec + 8), entry = ld32(S + 8), inst = ld32(S + 4);
        const uint32_t mesh = ld32(rec + 4), matid = ld16(mesh + 8), mat = mats + matid * 0x80, md = ld8(mesh + 0xD);
        const uint32_t a = ld8(mat + 0x21) == 0 ? 1u : 0u;
        const uint32_t fpv = ld32(a ? 0x00FCAA74u : 0x00FCABA0u);
        L.worst += 0x800 + 0x40 + 0x200;
        if (a != prev_a || md != prev_md) L.worst += 0x100 + vp_bytes(ld32(0x00FE8400u + 4 * ((a ? 0x9Au : 0x9Eu) + md)));
        if (a != prev_a && (ld32(fpv + 0x14) != 0 || ld32(fpv + 0xC) == 0)) L.slack += 0x4000;   /* FP ring copy */
        const int room = L.room_ok();
        if (room == 0) return true;
        if (room < 0) { s.unsupported = true; return false; }
        if (entry != prev_entry) {
            prev_entry = entry;
            entry_setup(s, entry);
        }
        const uint32_t loc = ld32(inst + 0x14) >> 31;
        if (loc != prev_loc) {
            prev_loc = loc;
            const uint32_t b = loc << 31;
            s.reg[0x1680] = b; s.reg[0x1684] = b + 8; s.reg[0x1688] = b + 0xC;
            s.reg[0x168C] = b + 0x10; s.reg[0x1690] = b + 0x14; s.reg[0x1694] = b + 0x18;
        }
        s.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0 ? 1u : 0u;
        if (a != prev_a) {
            prev_a = a;
            s.fp(fpv);
            s.reg[0x0304] = a ? 0u : 1u;
            base = a ? 0x9Au : 0x9Eu;
        }
        if (!a && matid != prev_mat) {
            prev_mat = matid;
            s.texture(0, ld32(mat));
        }
        if (md != prev_md || base != prev_base) {
            prev_md = md;
            prev_base = base;
            if (md == 0) s.formats(ld32(0x00CF5884u), ld32(0x00CF5880u), 3u >> a);
            else s.formats(ld32(0x00CF588Cu), ld32(0x00CF5888u), 0xFu >> a);
            s.vp(ld32(0x00FE8400u + 4 * (base + md)));
        }
        const uint32_t lb = ld8(mesh + 0xF);
        if (!lb) { s.unsupported = true; return false; }
        if (!L.ceb20(mesh, inst, lb - 1, false, -1)) { s.unsupported = true; return false; }
    }
    return true;
}

} // namespace r3nv
