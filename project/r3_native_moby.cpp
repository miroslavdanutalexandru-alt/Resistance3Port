/*
 * R3_NATIVE: the moby family (NATIVE_RE §14.4; tmp\audit\native\r3\R3_BUCKET_MAP.md). Modelled:
 *   8 / 0xF / 0x14  007D1BF8 (OPD 0x00EF7CF0): the moby pre-pass (depth / alpha-to-coverage pass), one draw per record
 *                   through the leaf 007CEB20
 *   0x2A            007D37A4: the moby main (material) pass, see moby_main below
 * The shared leaves (007CEB20, 007CFAB8, 007CF830) are r3nv::moby (r3_native_moby.h), also used by the guppy pairs.
 *   0x3C            007D4220: the blended pass, see moby_blend below
 * The per-record callback dispatcher 007D623C (0x5C, 0x30 pairs) is r3_native_decal.cpp. Not modelled (the guest
 * callback runs, the oracle does not judge the run): 0x5B, 0070F2C8 pair records, 0x4D 007D64D0.
 *
 * 007D1BF8(records, n), records 0x10: u16 +2 >> 12 flags, +4 mesh | lod, +8 the object W, (first record) +0xC low
 * byte alpha-to-coverage. Prologue: 0064 / 0068 (006BF04C), unit 5 + AA_CONTROL (a2c), 0304 / 0A70 / 0A74 / 0310 /
 * 0314 / 0318, c[25..27] = the rows of the transpose of the 4x4 at [cfg+0x10]+0xC0 (007C0C60, 007BB440, 00BAE0E4).
 * Per record (stops before a record with under 0x8000 bytes of room): c[19] = 00762F34(mesh+0x30); on a flag change
 * FP [0x00FCAA40 + 4 * (fpbase + (flags & 0xE))], VP [0x00FE8400 + 4 * (0xC8 + vfi)], formats by mesh +0xD, mask
 * [0x00F23F90 + 4 * vfi] (vfi = flags & 0xF | c8); on a material change (u16 mesh+8) c[21] / 183C / units 0-3 /
 * c[22]; a2c: the fade patch of the FP (00B9C5D0 + 00B9C3D4); 1680-1694 when the location bit [[W]+0x14] >> 31
 * changes (00BAE930); 031C; c[19]. Then 007CEB20(mesh, inst = [W], lod, vpswap = u16 [W+4] & 0x8000, skin = [W+0x18]):
 * the viewport / c[8..11] / c[7] swap to [cfg+0x14] (restored to [cfg+0x10] after the draw), a CALL of the instance's
 * cached segment ([inst+0x1C] + 4 * mesh[0xE]) or of a segment built now below [0x012D70A4] (c[18] = inst[0..0xF],
 * c[32..] = bones, 1738 / 181C / 1820, RETURN), then 1714 x 3, BEGIN 5, DRAW_INDEX_ARRAY, END.
 * Unsupported (not judged): the lighting path (W +0x1C != 0: 007D2380 / 007D22EC / 007C2EC8), an 0x13 material at a
 * flag change (007D0CB8 -> 00764608), skinned meshes the SPU fills (queue [0x012FAE48] / [0x012CAA90] under 0x1000),
 * a room near a threshold (the guest's put is only bounded here), an unreadable cached segment.
 * RE: tmp\audit\native\r3\moby\d_1bf8.txt, d_eb20.txt, d_b440.txt, d_0c60.txt, leaves2.c (00BAE930 / 00BAE0E4).
 */
#include "r3_native_moby.h"

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
inline uint32_t al16(uint32_t v) { return (v + 0xFu) & ~0xFu; }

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

/* c[id..id+3] = the rows of the transpose of the 4x4 at m (007C0C60 identity + 007BB440: dst[4c + r] = src[4r + c],
   lfs / stfs copies) */
void transposed_rows(Ncs& s, uint32_t id, uint32_t m, uint32_t rows)
{
    for (uint32_t j = 0; j < rows; j++) s.cst(id + j, ld32(m + 4 * j), ld32(m + 0x10 + 4 * j), ld32(m + 0x20 + 4 * j), ld32(m + 0x30 + 4 * j));
}

/* 007CEB20's viewport block for the view V (vpswap: V = [cfg+0x14], 0A38 = [V+0x38]; the restore: V = [cfg+0x10],
   0A38 = 1.0): c[8..11], 0A00 / 0A04 = size << [0x00410C10] | origin, 0394 / 0398, 0A20-0A3C (vcfux: u32 -> f32 round
   to nearest; vmaddfp size * [0x00410C14] + -0 = one rounding of the product; vaddfp), c[7] when [0x012B1F60] > 1 */
void viewport(Ncs& s, uint32_t V, uint32_t z38)
{
    transposed_rows(s, 8, V + 0x180, 4);
    const uint32_t x = ld32(V + 0x20), y = ld32(V + 0x24), w = ld32(V + 0x30), h = ld32(V + 0x34);
    const uint32_t sh = ld32(0x00410C10u) & 31;
    const float k = fu(ld32(0x00410C14u));
    s.reg[0x0A00] = w << sh | x;
    s.reg[0x0A04] = h << sh | y;
    s.reg[0x0394] = 0;
    s.reg[0x0398] = 0x3F800000u;
    const float sw = (float)w * k, sy = (float)h * k;
    s.reg[0x0A20] = uf((float)x + sw);
    s.reg[0x0A24] = uf((float)y + sy);
    s.reg[0x0A28] = 0;
    s.reg[0x0A2C] = 0;
    s.reg[0x0A30] = uf(sw);
    s.reg[0x0A34] = uf(sy) ^ ld32(0x00410C18u);
    s.reg[0x0A38] = z38;
    s.reg[0x0A3C] = 0;
    if (ld32(0x012B1F60u) > 1) s.cst_ea(7, V + 0x130);
}

/* the words of a segment: NV4097 packets up to RETURN (no CALL / JUMP inside, NV4097 methods only) -> the state */
bool apply_words(Ncs& s, const std::vector<uint32_t>& w)
{
    std::map<uint32_t, std::array<uint32_t, 4>> cv;
    std::map<uint32_t, uint32_t> cm;
    uint32_t load = 0;
    for (size_t i = 0; i < w.size();) {
        const uint32_t v = w[i];
        if (v == 0x00020000u) {
            for (const auto& [id, m] : cm) {
                if (m != 0xF) {
                    const auto it = s.c.find(id);
                    if (it == s.c.end()) return false;
                    for (uint32_t j = 0; j < 4; j++) if (!(m >> j & 1)) cv[id][j] = it->second[j];
                }
                s.c[id] = cv[id];
            }
            return true;
        }
        if ((v & 3) || (v & 0xA0000000u)) return false;
        const uint32_t m = v & 0xFFFC, n = (v >> 18) & 0x7FF;
        const bool ni = (v & 0x40000000u) != 0;
        if (i + 1 + n > w.size()) return false;
        for (uint32_t j = 0; j < n; j++) {
            const uint32_t mj = ni ? m : m + 4 * j, x = w[i + 1 + j];
            if (mj >= 0x2000) return false;
            if (mj == 0x1EFC) load = x;
            else if (mj >= 0x1F00 && mj < 0x1F80) {
                const uint32_t q = load * 4 + (mj - 0x1F00) / 4;
                cv[q / 4][q % 4] = x;
                cm[q / 4] |= 1u << (q % 4);
            } else if (mj == 0x1808 || mj == 0x1824 || mj == 0x1814 || mj == 0x1818 || mj == 0x17C8 || mj == 0x1800) return false;
            else if (mj != 0x0100) s.reg[mj] = x;
        }
        i += 1 + n;
    }
    return false;
}

} // namespace

namespace moby {

Leaf::Leaf(Ncs& n) : s(n), lim(ld32(FIFO_LIMIT)), cab00(ld32(0x012CAB00u)) {}

bool Leaf::start()
{
    const uint32_t c = ld32(0x012D7090u + 4 * ld32(0x012B1FD8u));
    if (!ea_ok(c)) return false;
    put0 = ld32(c + 8);
    return true;
}

int Leaf::room_ok() const
{
    uint32_t lo, hi;
    room(lo, hi);
    if (hi < 0x8000) return 0;
    return lo < 0x8000 ? -1 : 1;
}

/* the room 007D1BF8 / 007CEB20 compute: ([0x012D70A4] & ~0xF) - align16(put) (0 if negative), put in
   [put0, put0 + worst] -> {lo, hi} */
void Leaf::room(uint32_t& lo, uint32_t& hi) const
{
    const int32_t h = (int32_t)((lim & ~0xFu) - al16(put0));
    const int32_t l = (int32_t)(((lim - slack) & ~0xFu) - al16(put0 + worst));
    hi = h < 0 ? 0u : (uint32_t)h;
    lo = l < 0 || h < 0 ? 0u : (uint32_t)l;
}

/* the segment 007CEB20 builds for (mesh, inst, skin): false = the SPU fills the bones */
bool Leaf::seg_words(uint32_t mesh, uint32_t inst, int32_t skin, std::vector<uint32_t>& w) const
{
    w = {0x00141EFCu, 0x12u, ld32(inst), ld32(inst + 4), ld32(inst + 8), ld32(inst + 0xC)};
    const uint32_t list = ld32(mesh + 0x20), bones = ld32(inst + 0x10);
    if (!list) {
        w.push_back(0x00341EFCu); w.push_back(0x20u);
        for (uint32_t j = 0; j < 12; j++) w.push_back(ld32(bones + 4 * j));
    } else {
        if (ld32(skin != -1 ? 0x012FAE48u : 0x012CAA90u) < 0x1000) return false;
        const uint32_t n = ld8(mesh + 0xC);
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t b = bones + 0x30 * (uint32_t)ld16(list + 2 * i);
            w.push_back(0x00341EFCu); w.push_back(0x20u + 3 * i);
            for (uint32_t j = 0; j < 12; j++) w.push_back(ld32(b + 4 * j));
        }
    }
    const uint32_t ib = ld32(inst + 0x18);
    w.push_back(0x00041738u); w.push_back((ld32(inst + 0x14) + ld32(mesh + 4)) & 0x7FFFFFFFu);
    w.push_back(0x0008181Cu); w.push_back(ib & 0x1FFFFFFFu); w.push_back(ib >> 31 | 0x10u);
    w.push_back(0x00020000u);
    return true;
}

/* 007CEB20 with ctx 0 (the current gcm context) */
bool Leaf::ceb20(uint32_t mesh, uint32_t inst, uint32_t lod, bool vpswap, int32_t skin)
{
    const uint32_t cfg = ld32(0x00F1F070u);
    if (vpswap) viewport(s, ld32(cfg + 0x14), ld32(ld32(cfg + 0x14) + 0x38));
    const uint32_t cache = ld32(inst + 0x1C), slot = cache + ((ld8(mesh + 0xE) << 2) & 0x3FC);
    uint32_t val = 0;
    if (cache) {
        const auto it = slots.find(slot);
        val = it != slots.end() ? it->second : ld32(slot);
    }
    std::vector<uint32_t> w;
    if (val) {
        const auto it = segs.find(val);
        if (it != segs.end()) w = it->second;
        else {
            const uint32_t ea = (val & 0x7FFFFFFFu) + ld32(0x012D6F54u);
            for (uint32_t i = 0; i < 0x1000; i++) {
                if (!ea_ok(ea + 4 * i)) return false;
                w.push_back(ld32(ea + 4 * i));
                if (w.back() == 0x00020000u) break;
            }
        }
    } else {
        const uint32_t list = ld32(mesh + 0x20);
        const uint32_t size = al16(al16(list ? ld8(mesh + 0xC) * 0x38u : 0x38u) + 0x47);
        uint32_t lo, hi;
        room(lo, hi);
        if (lo > size + 0x8400) {
            if (!seg_words(mesh, inst, skin, w)) return false;
            lim = (lim - size) & ~0xFu;
            val = (lim - ld32(0x012D6F54u)) | 0x80000000u;
            segs[val] = w;
            if (cache) slots[slot] = val;
        } else if (hi > size + 0x8400) return false;          /* the guest's put decides: not modelled */
    }
    if (val && !apply_words(s, w)) return false;
    s.reg[0x1714] = 0;
    const uint32_t first = ld32(mesh) + ld16(mesh + 0x10 + 4 * lod), cnt = ld16(mesh + 0x12 + 4 * lod);
    s.draw(first, cnt, false);
    worst += 4 * ((cnt + 255) / 256);
    if (vpswap) viewport(s, ld32(cfg + 0x10), 0x3F800000u);
    return true;
}

/* 1AEC / 1BEC = 0 when the unit's cache (gcm context +0x38 / +0x58) is set: the cache clears; texture state is
   unpredicted in this framework (as Ncs::texture) */
static void unbind(Ncs& s, uint32_t unit)
{
    if (s.tex[unit]) { s.tex[unit] = 0; s.unp = true; }
}

bool cfab8(Leaf& L, FabCache& c, uint32_t W, uint32_t mat, uint32_t matid, uint32_t p4, uint32_t p5, uint32_t light)
{
    Ncs& s = L.s;
    const uint32_t p5pos = (int64_t)(int32_t)p5 > 0 ? 1u : 0u;                       /* neg / sradi 63 / neg */
    const uint32_t col = p5pos * 0x20u + (p4 & 0xFF);
    uint32_t fpv = ld32(0x00FCAA40u + 4 * (col + 0x1C2));
    const bool unit7 = (p4 & 6) != 0 && ld32(W + 0x20) != 0;
    const bool unit15 = unit7 && ld32(W + 0x24) != 0;
    /* u16 [W+4] & 0x2000 (007CFBCC..007CFE88): FP [0x00FCAA40 + 4 (0x1B2 + 8 unit15 + 4 (p5 > 0) + 2 (p4 & 0x10) +
       unit7)]; 007C883C / 007C65E8 build 10 + 10 rows and 00BAA570 patches them into that FP's ucode in memory
       (no FIFO words; the guest's memory side effect, as with the other constant patches) */
    if (ld16(W + 4) & 0x2000)
        fpv = ld32(0x00FCAA40u + 4 * (0x1B2u + 8 * unit15 + 4 * p5pos + 2 * ((p4 & 0x10) != 0) + unit7));
    const bool newmat = matid != c.mat;
    bool ch = newmat || fpv != c.fp || unit15 || !(fu(ld32(W + 0x30)) == fu(c.f30)) || !(fu(ld32(W + 0x3C)) == fu(c.f3c));
    if (p5) {
        if (light) {                                     /* the lit FP [0x00FCB548] and the light table on unit 8 */
            fpv = ld32(0x00FCB548u);
            ch = true;
            s.texture(8, 0x012CAB30u);
        }
        if (!ch) {                                       /* 00B9C3D4 */
            if (ld32(fpv + 0x14) != 0 || ld32(fpv + 0xC) == 0) L.slack += 0x4000;
            s.fp_program(fpv);
        }
    }
    if (ch) {
        if (unit7) {                                     /* 00BAB91C(gctx, base, [mat+0x40], unit): base + 0x20 * idx */
            s.texture(7, ld32(W + 0x20) + ld32(mat + 0x40) * 0x20u);
            L.cab00 |= 1;
            if (unit15) {
                s.texture(15, ld32(W + 0x24) + ld32(mat + 0x40) * 0x20u);
                fpv = ld32(0x00FCAA40u + 4 * (col + 0x242));
                L.cab00 |= 2;
            } else if (L.cab00 & 2) { unbind(s, 15); L.cab00 &= ~2u; }
        } else {
            if (L.cab00 & 1) { unbind(s, 7); L.cab00 &= ~1u; }
            if (L.cab00 & 2) { unbind(s, 15); L.cab00 &= ~2u; }
        }
        c.fp = fpv;
        if (ld32(fpv + 0x14) != 0 || ld32(fpv + 0xC) == 0) L.slack += 0x4000;
        s.fp(fpv);                                       /* 00B79884 (after the in-memory constant patches) */
        /* c[21] = (mat+0x30, fmuls(mat+0x34, W+0x2C), mat+0x60, 0): lfs / fmuls / stfs, one rounding */
        s.cst(21, ld32(mat + 0x30), uf(fu(ld32(mat + 0x34)) * fu(ld32(W + 0x2C))), ld32(mat + 0x60), 0);
        if (newmat) {
            c.mat = matid;
            for (uint32_t u = 0; u < 4; u++) s.texture(u, ld32(mat + 4 * u));
            s.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0u, 0u);
            const uint32_t cull = (ld8(mat + 0x23) & 2u) == 0;
            if (cull != c.cull) { c.cull = cull; s.reg[0x183C] = cull; }
        }
    }
    s.texture(4, ld32(W + 0xC));
    return true;
}

/* fsel(frsp(a - b), a, b) with a, b >= 0 singles: a when a - b >= 0 (the exact difference of two singles never
   rounds to a zero of the wrong sign), b when either is NaN */
static float fsel_max(float a, float b)
{
    const float d = (float)((double)a - (double)b);
    return d >= 0.0f ? a : b;
}

void c20(Ncs& s, uint32_t mesh, uint32_t W, uint32_t mat, uint32_t abc[3])
{
    float v[3] = {fu(ld32(mat + 0x24)), fu(ld32(mat + 0x28)), fu(ld32(mat + 0x2C))};
    if (!(ld8(mat + 0x23) & 0x10)) {
        const uint32_t idx = (ld16(W + 4) & 0x200) ? ld8(mesh + 0x28) : 0u;
        const uint32_t t = ld32(W + 8) + idx * 0x10u;
        for (uint32_t j = 0; j < 3; j++) v[j] = v[j] * fu(ld32(t + 4 * j));
    }
    float d[3];
    for (uint32_t j = 0; j < 3; j++) d[j] = fu(uf(fu(abc[j]) - v[j]) & 0x7FFFFFFFu);   /* fsubs, fabs */
    const float m = fsel_max(fsel_max(d[0], d[1]), d[2]);
    if (!(m > fu(ld32(0x00400DD8u)))) return;                                             /* fcmpu, bgt */
    s.cst(20, uf(v[0]), uf(v[1]), uf(v[2]), 0x3F800000u);
    for (uint32_t j = 0; j < 3; j++) abc[j] = uf(v[j]);
}

} // namespace moby

namespace {

struct Prepass {
    ppu_context* ctx;
    Ncs& s;
    moby::Leaf L;

    Prepass(ppu_context* c, Ncs& n) : ctx(c), s(n), L(n) {}

    bool run(uint32_t recs, uint32_t n)
    {
        const uint32_t cfg = ld32(0x00F1F070u);
        const bool a2c = (ld32(recs + 0xC) & 0xFF) != 0;
        const bool msaa = ((ld32(ld32(ld32(cfg + 0x10) + 0x3C) + 0xC) >> 12) & 0xF) != 0;
        const uint32_t c8 = a2c ? 8u : 0u, fpbase = a2c ? 0x2E7u : 0x2D7u;
        s.reg[0x0064] = 0x470u; s.reg[0x0068] = 0;
        if (a2c) {
            s.texture(5, 0x012B22C0u);
            if (msaa) s.reg[0x1D7C] = 0xFFFF0011u;
        }
        s.reg[0x0304] = 0; s.reg[0x0A70] = 1; s.reg[0x0A74] = 1;
        s.reg[0x0310] = 1; s.reg[0x0314] = 0x80030001u; s.reg[0x0318] = 0;
        transposed_rows(s, 25, ld32(cfg + 0x10) + 0xC0, 3);
        if (!n) return true;
        if (!L.start()) { s.unsupported = true; return false; }
        const uint32_t mat_base = ld32(0x012B6500u);
        uint32_t prev_flags = ~0u, prev_mat = ~0u, prev_cull = ~0u, prev_loc = ~0u, fpv = 0;
        L.worst = 0x400;
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t rec = recs + 0x10 * i;
            const uint32_t lod = ld32(rec + 4) & 0xF, mesh = ld32(rec + 4) & ~0xFu, W = ld32(rec + 8);
            const uint32_t flags = ld16(rec + 2) >> 12;
            const uint32_t matid = ld16(mesh + 8), mat = mat_base + matid * 0x80;
            const bool is13 = ld8(mat + 0x22) == 0x13;
            L.worst += 0x800 + 4 * 16;
            if (flags != prev_flags || is13) {
                const uint32_t p = ld32(0x00FE8400u + 4 * (0xC8 + ((flags & 0xF) | c8)));
                L.worst += 0x600 + 16u * ld16(p) + 0x20u * ld16(p + 0x16);
            }
            if (a2c) L.slack += 0x4000;                         /* an FP ring copy (00B9C3D4) may carve below the limit */
            const int room = L.room_ok();
            if (room == 0) return true;                       /* the loop stops before this record */
            if (room < 0) { s.unsupported = true; return false; }
            if (ld32(W + 0x1C) != 0) { s.unsupported = true; return false; }   /* the lighting path */
            uint32_t v19[4];
            c19_leaf(ctx, mesh + 0x30, v19);
            if (flags != prev_flags || is13) {
                if (is13) { s.unsupported = true; return false; }               /* 007D0CB8 -> 00764608 */
                prev_flags = flags;
                const uint32_t vfi = (flags & 0xF) | c8;
                fpv = ld32(0x00FCAA40u + 4 * (fpbase + (flags & 0xE)));
                s.vp(ld32(0x00FE8400u + 4 * (vfi + 0xC8)));
                s.fp(fpv);
                if (ld8(mesh + 0xD) == 0) s.formats(ld32(0x00CF5884u), ld32(0x00CF5880u), ld32(0x00F23F90u + 4 * vfi));
                else s.formats(ld32(0x00CF588Cu), ld32(0x00CF5888u), ld32(0x00F23F90u + 4 * vfi));
            }
            if (matid != prev_mat) {
                s.cst(21, ld32(mat + 0x30), ld32(mat + 0x34), ld32(mat + 0x60), 0);
                const uint32_t cull = (ld8(mat + 0x23) & 2) == 0;
                if (cull != prev_cull) { s.reg[0x183C] = cull; prev_cull = cull; }
                if (flags & 8) s.texture(0, ld32(mat));
                if (!(flags & 2)) s.texture(1, ld32(mat + 4));
                if (!(flags & 4)) {
                    s.texture(2, ld32(mat + 8));
                    s.texture(3, ld32(mat + 0xC));
                    s.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);
                }
                prev_mat = matid;
            }
            if (a2c) s.fp_program(fpv);                       /* 00B9C5D0 fade patch + 00B9C3D4 */
            const uint32_t loc = ld32(ld32(W) + 0x14) >> 31;
            if (loc != prev_loc) {
                prev_loc = loc;
                const uint32_t b = loc << 31;
                s.reg[0x1680] = b; s.reg[0x1684] = b + 8; s.reg[0x1688] = b + 0xC;
                s.reg[0x168C] = b + 0x10; s.reg[0x1690] = b + 0x14; s.reg[0x1694] = b + 0x18;
            }
            s.reg[0x031C] = (0x80u + (ld8(mat + 0x38) & 0x7F)) << 24;
            s.cst(19, v19[0], v19[1], v19[2], v19[3]);
            if (!L.ceb20(mesh, ld32(W), lod, (ld16(W + 4) & 0x8000) != 0, (int32_t)ld32(W + 0x18))) {
                s.unsupported = true;
                return false;
            }
        }
        return true;
    }
};

/* 007D37A4(records, n), bucket 0x2A (OPD 0x00EF7CF8): the moby main (material) pass.
   Prologue: 0A6C = 0x202 / 0A70 = 0 (cfg +0x1C set) or 0A70 = 1; 00761230(1, 1, 0): units 6 / 5 / 13; 007E8938(8)
   (CALL of block 8: VP + fixed state); c[20] = 1.0. Per record (the room stop as the pre-pass): on a flag change
   ((u16 +2 >> 12) & 0xE) with bit 8 the rest goes to 007D2998 (lighting: unsupported), else formats ([0x00CF588C] /
   [0x00CF5888] when bit 2, else [0x00CF5884] / [0x00CF5880], mask ~0); c[19] = 00762F34(mesh+0x30) (via 0x012CAB10);
   1680-1694 on a location change; 007E8A0C(((+0xC >> 2) & 0x3E) | mesh[0xD]); 007CF830 (c[20]); c[19]; 007CFAB8(W,
   mat, matid, +0xC & 0xFF, 0); unit 13 by u16 [W+4] & 0x1800 (007614B0: [0x012C5E34] when clear, 0x012B2200 when
   set, on a change); 007CEB20. Epilogue: 0A6C = 0x203, 0A70 = 1, 183C = 1, 1738 = 0, 1740 + 4i = 2 for the enabled
   arrays i >= 3, units 7 / 15 off when [0x012CAB00] says cfab8 bound them. The guest's loops 1 / 2 (break on flag
   bits 0xC / 8) share one body: one loop with the bit-8 hand-off is the same */
struct Main {
    ppu_context* ctx;
    Ncs& s;
    moby::Leaf L;
    moby::FabCache fc;

    Main(ppu_context* c, Ncs& n) : ctx(c), s(n), L(n) {}

    void epilogue()
    {
        s.reg[0x0A6C] = 0x203; s.reg[0x0A70] = 1; s.reg[0x183C] = 1; s.reg[0x1738] = 0;
        const uint32_t va = s.va_mask;
        s.va_mask = (uint16_t)(va & 7);
        for (uint32_t i = 3; i < 16; i++)
            if (va >> i & 1) s.reg[0x1740 + 4 * i] = 2;
        if (L.cab00 & 1) { if (s.tex[7]) { s.tex[7] = 0; s.unp = true; } L.cab00 &= ~1u; }
        if (L.cab00 & 2) { if (s.tex[15]) { s.tex[15] = 0; s.unp = true; } L.cab00 &= ~2u; }
    }

    bool run(uint32_t recs, uint32_t n)
    {
        const bool gate = ld8(ld32(0x00F1F070u) + 0x1C) != 0;
        if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }
        else s.reg[0x0A70] = 1;
        s.texture(6, gate ? 0x012B2914u : 0x012B2220u);
        s.texture(5, ld32(0x012C8A68u));
        s.texture(13, 0x012B2200u);
        s.call(8);
        s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
        uint32_t abc[3] = {0x3F800000u, 0x3F800000u, 0x3F800000u};
        bool lit13 = false;                              /* the callback's local +0x90 */
        if (n && !L.start()) { s.unsupported = true; return false; }
        const uint32_t mat_base = ld32(0x012B6500u);
        uint32_t prev_flags = ~0u, prev_loc = ~0u;
        L.worst = 0x400;
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t rec = recs + 0x10 * i;
            L.worst += 0x800 + 4 * 16;
            const int room = L.room_ok();
            if (room == 0) break;
            if (room < 0) { s.unsupported = true; return false; }
            const uint32_t lod = ld32(rec + 4) & 0xF, mesh = ld32(rec + 4) & ~0xFu, W = ld32(rec + 8);
            const uint32_t r28 = ld32(rec + 0xC);
            const uint32_t flags = (ld16(rec + 2) >> 12) & 0xE;
            if (flags != prev_flags) {
                if (flags & 8) { s.unsupported = true; return false; }   /* 007D2998 */
                if (flags & 2) s.formats(ld32(0x00CF588Cu), ld32(0x00CF5888u), ~0u);
                else s.formats(ld32(0x00CF5884u), ld32(0x00CF5880u), ~0u);
                prev_flags = flags;
            }
            uint32_t k19[4];
            c19_leaf(ctx, mesh + 0x30, k19);
            const uint32_t loc = (ld32(ld32(W) + 0x14) >> 31) & 1u;
            if (loc != prev_loc) {
                prev_loc = loc;
                const uint32_t b = loc << 31;
                s.reg[0x1680] = b; s.reg[0x1684] = b + 8; s.reg[0x1688] = b + 0xC;
                s.reg[0x168C] = b + 0x10; s.reg[0x1690] = b + 0x14u; s.reg[0x1694] = b + 0x18;
            }
            const uint32_t matid = ld16(mesh + 8), mat = mat_base + matid * 0x80;
            s.packet(((r28 >> 2) & 0x3E) | ld8(mesh + 0xD));
            moby::c20(s, mesh, W, mat, abc);
            s.cst(19, k19[0], k19[1], k19[2], k19[3]);
            if (!moby::cfab8(L, fc, W, mat, matid, r28 & 0xFF, 0, 0)) { s.unsupported = true; return false; }
            if (ld16(W + 4) & 0x1800) {
                if (lit13) { s.texture(13, 0x012B2200u); lit13 = false; }
            } else if (!lit13) { s.texture(13, ld32(0x012C5E34u)); lit13 = true; }
            if (!L.ceb20(mesh, ld32(W), lod, (ld16(W + 4) & 0x8000) != 0, (int32_t)ld32(W + 0x18))) {
                s.unsupported = true;
                return false;
            }
        }
        epilogue();
        return true;
    }
};

/* the VMX selects of 007D4220's max (vcmpgefp t, 0 under VSCR[NJ]: a denormal t counts as 0, NaN as false) */
inline bool vge0(float t) { return t > -1.17549435e-38f; }

/* 007D4220(records, n), bucket 0x3C (OPD 0x00EF7D00): the moby blended pass. Prologue: 0A70 = 0, 0310 = 1, 0314 /
   0318 = 0x302 / 0x03030303; 00761230(1, 1, 0); 007E8938(9); c[20] = 1.0; c[10] = the third column of the view
   ([[cfg+0x10]+0x180] +8 / +0x18 / +0x28 / +0x38) with w nudged: w - 1e-4 (fsubs), and when that rounds back to w the
   doubling loop at 007D4460 (transcribed). Per record (the room stop as the pre-pass): formats by mesh[0xD] = k on a
   change ([0x00CF5884 + 8k] / [0x00CF5880 + 8k], mask ~0); 1680-1694 on a location change; 007E8A0C(((+0xC >> 2) & 6)
   + k); c[20] = (v, alpha) when max |prev - (v, alpha)| > 1e-4, v as 007CF830, alpha = (+0xC >> 8) / 256 (vcfux /
   vmaddfp / fmuls: exact) or 1.0, the max by fsel (scalar chain) and vcmpgefp / vsel (vector chain); c[19];
   007CFAB8(W, mat, matid, +0xC & 0xFF, 1, light 0); unit 13; 007CEB20. Epilogue: c[10] unnudged, 0A70 = 1, 0310 = 0,
   183C = 1, 1738 = 0, the arrays i >= 3 off, units 7 / 15 as the main pass */
struct Blend {
    ppu_context* ctx;
    Ncs& s;
    moby::Leaf L;
    moby::FabCache fc;
    float prev[4] = {1.0f, 1.0f, 1.0f, 1.0f};           /* f31 / f30 / f29 / f28 */

    Blend(ppu_context* c, Ncs& n) : ctx(c), s(n), L(n) {}

    static float nudge(float w)
    {
        const float k1 = fu(ld32(0x007953ACu));
        float f1 = k1, f2 = w - f1, f4 = 0, f5 = 0;
        const float f3 = w;
        if (!(f2 != f3)) {
            for (;;) {
                f5 = f1 + f1; f4 = f2; f1 = f2 - f5;
                if (f1 != f3) break;
                f4 = f1; f1 = f5 + f5; f2 = f4 - f1; f5 = f1;
                if (!(f2 == f3)) break;
            }
            f2 = f4 - f5;
        }
        return f2;
    }

    void tint(uint32_t mesh, uint32_t W, uint32_t mat, uint32_t hi)
    {
        float v[4] = {fu(ld32(mat + 0x24)), fu(ld32(mat + 0x28)), fu(ld32(mat + 0x2C)), fu(ld32(0x007953A8u))};
        if (hi) v[3] = (float)hi * fu(ld32(0x007953B0u));                         /* exact: hi < 2^24, x 2^-8 */
        if (!(ld8(mat + 0x23) & 0x10)) {
            const uint32_t idx = (ld16(W + 4) & 0x200) ? ld8(mesh + 0x28) : 0u;
            const uint32_t t = ld32(W + 8) + idx * 0x10u;
            for (uint32_t j = 0; j < 3; ++j) v[j] = v[j] * fu(ld32(t + 4 * j));
        }
        float d[4];
        for (uint32_t j = 0; j < 4; j++) d[j] = fu(uf(prev[j] - v[j]) & 0x7FFFFFFFu);
        const float t9 = d[0] - d[1];
        float sm = t9 >= 0.0f ? d[0] : d[1], vm = vge0(t9) ? d[0] : d[1];
        const float t6 = sm - d[2];
        vm = vge0(t6) ? vm : d[2];
        sm = t6 >= 0.0f ? sm : d[2];
        const float t5 = sm - d[3];
        vm = vge0(t5) ? vm : d[3];
        if (!(vm > fu(ld32(0x007953ACu)))) return;                                /* vcmpgtfp., beq cr6 */
        s.cst(20, uf(v[0]), uf(v[1]), uf(v[2]), uf(v[3]));
        for (uint32_t j = 0; j < 4; j++) prev[j] = v[j];
    }

    bool run(uint32_t recs, uint32_t n)
    {
        s.reg[0x0A70] = 0; s.reg[0x0310] = 1; s.reg[0x0314] = 0x302; s.reg[0x0318] = 0x03030303u;
        const bool gate = ld8(ld32(0x00F1F070u) + 0x1C) != 0;
        s.texture(6, gate ? 0x012B2914u : 0x012B2220u);
        s.texture(5, ld32(0x012C8A68u));
        s.texture(13, 0x012B2200u);
        s.call(9);
        s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
        const uint32_t V = ld32(ld32(0x00F1F070u) + 0x10) + 0x180;
        const uint32_t c10[4] = {ld32(V + 8), ld32(V + 0x18), ld32(V + 0x28), ld32(V + 0x38)};
        s.cst(10, c10[0], c10[1], c10[2], uf(nudge(fu(c10[3]))));
        bool lit13 = false;
        if (n && !L.start()) { s.unsupported = true; return false; }
        const uint32_t mat_base = ld32(0x012B6500u);
        uint32_t prev_k = ~0u, prev_loc = ~0u;
        L.worst = 0x400;
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t rec = recs + 0x10 * i;
            L.worst += 0x800 + 4 * 20;
            const int room = L.room_ok();
            if (room == 0) break;
            if (room < 0) { s.unsupported = true; return false; }
            const uint32_t lod = ld32(rec + 4) & 0xF, mesh = ld32(rec + 4) & ~0xFu, W = ld32(rec + 8);
            const uint32_t rc = ld32(rec + 0xC);
            uint32_t k19[4];
            c19_leaf(ctx, mesh + 0x30, k19);
            const uint32_t matid = ld16(mesh + 8), mat = mat_base + matid * 0x80;
            const uint32_t fk = ld8(mesh + 0xD);
            if (fk != prev_k) {
                prev_k = fk;
                s.formats(ld32(0x00CF5824u + 8 * (fk + 0xC)), ld32(0x00CF5820u + 8 * (fk + 0xC)), ~0u);
            }
            const uint32_t bl = (ld32(ld32(W) + 0x14) >> 31) & 1u;
            if (bl != prev_loc) {
                prev_loc = bl;
                const uint32_t b = bl << 31;
                s.reg[0x1680] = b; s.reg[0x1684] = b + 8u; s.reg[0x1688] = b + 0xCu;
                s.reg[0x168C] = b + 0x10u; s.reg[0x1690] = b + 0x14u; s.reg[0x1694] = b + 0x18u;
            }
            s.packet(((rc >> 2) & 6) + fk);
            tint(mesh, W, mat, rc >> 8);
            s.cst(19, k19[0], k19[1], k19[2], k19[3]);
            if (!moby::cfab8(L, fc, W, mat, matid, rc & 0xFF, 1, 0)) { s.unsupported = true; return false; }
            if (ld16(W + 4) & 0x1800) {
                if (lit13) { s.texture(13, 0x012B2200u); lit13 = false; }
            } else if (!lit13) { s.texture(13, ld32(0x012C5E34u)); lit13 = true; }
            if (!L.ceb20(mesh, ld32(W), lod, (ld16(W + 4) & 0x8000) != 0, (int32_t)ld32(W + 0x18))) {
                s.unsupported = true;
                return false;
            }
        }
        s.cst(10, c10[0], c10[1], c10[2], c10[3]);
        s.reg[0x0A70] = 1; s.reg[0x0310] = 0; s.reg[0x183C] = 1; s.reg[0x1738] = 0;
        const uint32_t va = s.va_mask;
        s.va_mask = (uint16_t)(va & 7);
        for (uint32_t i = 3; i < 16; i++)
            if (va >> i & 1) s.reg[0x1740 + 4 * i] = 2;
        if (L.cab00 & 1) { if (s.tex[7]) { s.tex[7] = 0; s.unp = true; } L.cab00 &= ~1u; }
        if (L.cab00 & 2) { if (s.tex[15]) { s.tex[15] = 0; s.unp = true; } L.cab00 &= ~2u; }
        return true;
    }
};

} // namespace

bool moby_blend(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    Blend b(ctx, s);
    return b.run(recs, n);
}

bool moby_main(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    Main m(ctx, s);
    return m.run(recs, n);
}

bool moby_prepass(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    Prepass p(ctx, s);
    return p.run(recs, n);
}

} // namespace r3nv
