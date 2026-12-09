/*
 * R3_NATIVE: the guppy family (NATIVE_RE §14.15; tmp\audit\native\r3\guppy\R3_GUPPY_MAP.md). R3's counterpart of R2's
 * guppy emitters (§15): the guppy registrar 00803358 binds the moby callbacks (r3_native_moby.cpp, accuracy-cpu's), and
 * 0x5E 00802A60 only kicks an SPU job; what is guppy-only is the blended, depth-sorted pass. Modelled:
 *   0x56  00727C5C: the sorted pair list. Records come in pairs (0x20 bytes, n >> 1 pairs); consecutive pairs with the
 *         same OPD (+0x1C) form a group that is compacted in place to 0x10-byte records {u16 +0x14, u16 +0x16, +4,
 *         +8, +0xC} and handed to the OPD's code (records, count); then 00727AC0 (0310 / 0304 / 0A74 / 183C / 0A70 /
 *         0A68 / 0320, vertex arrays 3+ off). The model reads the pairs as they are (the guest compacts them later).
 *         Every group must be OPD 0x00EF7D08 -> 007D5500 (else the run is unsupported).
 *   007D5500(records, n): K = the floats / words at 0x007D54E4 (1.0, 1e-4, 0, 24, 0xFF, 1/255, 1/256).
 *         Prologue: the context's FP / VP / vertex-array caches cleared, units 0-15 forgotten, 1740-177C = 2,
 *         0A70 = 0, 0310 = 1, 00761230(0, 0, 0) (units 6 / 5 / 13), c[20] = 1.0 x4, the stack slots B0 / B4 = -1,
 *         B8 / BC = -1.0f, C0 = 0, sp+90..9C = row 2 of [cfg+0x10]+0x180 (column-wise, 007C2EC8).
 *         Per record (stops before a record with under 0x8000 bytes of room): sp+A0..AC from the light word
 *         [[W+0x1C]+0xC4] (or, W+0x1C == 0, whatever the slots hold: 006E5780 is a bare blr); on a blend-mode change
 *         (byte mesh+0x25) 0314 / 0318 and c[10] (mode 2: w nudged below sp+9C by the 1e-4 epsilon loop); c[19] =
 *         00762F34(mesh+0x30); formats by byte mesh+0xD; 1680-1694 on a location-bit change; VP [0x00FE8400 + 4 *
 *         (0xAE + d + ((rec+0xC >> 2) & 6))] (sp+AC <= 0) or [0x00FE8400 + 4 * (0xB4 + d)] with the light; c[20] =
 *         (material rgb (* the tint), alpha) when it moved by more than 1e-4; c[19]; 007CFAB8 (FP, units 0-4 / 7 /
 *         8 / 15, c[21], c[22], 183C); 007CEB20 (the moby draw leaf).
 *         Epilogue: c[10] = sp+90..9C, 0A70 = 1, 0310 = 0, 183C = 1, 1738 = 0, vertex arrays 3+ off, units 7 / 15
 *         released by the flags [0x012CAB00].
 * 007CEB20 / 007CFAB8: private copies of accuracy-cpu's models until r3_native_moby_leaf.h (r3nv::moby::ceb20 /
 * cfab8) lands; the copy of 007CEB20 is Prepass::leaf of r3_native_moby.cpp (a355074) verbatim.
 * Unsupported (not judged): a group of another OPD, a room near a threshold, an unreadable cached segment, skinned
 * meshes the SPU fills.
 * RE: tmp\audit\native\r3\guppy\d_7c5c.txt, d_7AC0.txt, d_5500.txt, d_FAB8.txt, g4.c, g_1230.c, d_5780.txt.
 */
#include "r3_native_ncs.h"

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
inline uint32_t al16(uint32_t v) { return (v + 0xFu) & ~0xFu; }

/* ---- private copy of the moby leaf model (r3_native_moby.cpp a355074); to be replaced by r3nv::moby::ceb20 ---- */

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

void transposed_rows(Ncs& s, uint32_t id, uint32_t m, uint32_t rows)
{
    for (uint32_t j = 0; j < rows; j++) s.cst(id + j, ld32(m + 4 * j), ld32(m + 0x10 + 4 * j), ld32(m + 0x20 + 4 * j), ld32(m + 0x30 + 4 * j));
}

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

/* the per-run state of the leaf: the room bounds and the segment slots / segments built in this run */
struct Leaf {
    uint32_t lim = 0, slack = 0, put0 = 0, worst = 0;
    std::map<uint32_t, uint32_t> slots;
    std::map<uint32_t, std::vector<uint32_t>> segs;

    void room(uint32_t& lo, uint32_t& hi) const
    {
        const int32_t h = (int32_t)((lim & ~0xFu) - al16(put0));
        const int32_t l = (int32_t)(((lim - slack) & ~0xFu) - al16(put0 + worst));
        hi = h < 0 ? 0u : (uint32_t)h;
        lo = l < 0 || h < 0 ? 0u : (uint32_t)l;
    }

    bool seg_words(uint32_t mesh, uint32_t inst, int32_t skin, std::vector<uint32_t>& w) const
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
};

/* 007CEB20(mesh, inst, lod, vpswap, skin, ctx 0) */
bool ceb20(Leaf& L, Ncs& s, uint32_t mesh, uint32_t inst, uint32_t lod, bool vpswap, int32_t skin)
{
    const uint32_t cfg = ld32(0x00F1F070u);
    if (vpswap) viewport(s, ld32(cfg + 0x14), ld32(ld32(cfg + 0x14) + 0x38));
    const uint32_t cache = ld32(inst + 0x1C), slot = cache + ((ld8(mesh + 0xE) << 2) & 0x3FC);
    uint32_t val = 0;
    if (cache) {
        const auto it = L.slots.find(slot);
        val = it != L.slots.end() ? it->second : ld32(slot);
    }
    std::vector<uint32_t> w;
    if (val) {
        const auto it = L.segs.find(val);
        if (it != L.segs.end()) w = it->second;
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
        L.room(lo, hi);
        if (lo > size + 0x8400) {
            if (!L.seg_words(mesh, inst, skin, w)) return false;
            L.lim = (L.lim - size) & ~0xFu;
            val = (L.lim - ld32(0x012D6F54u)) | 0x80000000u;
            L.segs[val] = w;
            if (cache) L.slots[slot] = val;
        } else if (hi > size + 0x8400) return false;
    }
    if (val && !apply_words(s, w)) return false;
    s.reg[0x1714] = 0;
    const uint32_t first = ld32(mesh) + ld16(mesh + 0x10 + 4 * lod), cnt = ld16(mesh + 0x12 + 4 * lod);
    s.draw(first, cnt, false);
    L.worst += 4 * ((cnt + 255) / 256);
    if (vpswap) viewport(s, ld32(cfg + 0x10), 0x3F800000u);
    return true;
}

/* ---- the guppy pass ---- */

enum : uint32_t {
    FPT = 0x00FCAA40u, VPT = 0x00FE8400u, KTAB = 0x007D54E4u, GUP_CODE = 0x007D5500u,
    TEXFLAGS = 0x012CAB00u, MATS_PTR = 0x012B6500u,
};

struct Gup {
    ppu_context* ctx;
    Ncs& s;
    Leaf L;
    uint32_t flags = 0;          /* [0x012CAB00]: bit 0 unit 7, bit 1 unit 15 bound by 007CFAB8 */
    uint32_t a0[4] = {};         /* 007D5500's sp+A0..AC (they outlive the call: the same frame for every group) */
    uint32_t K[7] = {};

    /* 007CFAB8's stack arguments (sp+B0 / B4 / C0; B8 / BC stay -1.0f) */
    uint32_t b0 = ~0u, b4 = ~0u, c0 = 0;

    Gup(ppu_context* c, Ncs& n) : ctx(c), s(n) {}

    /* a texture bind (00B7DDA4 / 00BAB91C): not predicted; the unit's words of an earlier token are dropped */
    void tex(uint32_t u, uint32_t t)
    {
        if (s.tex[u] != t) {
            for (uint32_t j = 0; j < 8; j++) s.reg.erase(0x1A00 + 0x20 * u + 4 * j);
            s.reg.erase(0x1840 + 4 * u);
        }
        s.texture(u, t);
    }

    /* release unit u (7 / 15) when bound: 1AEC / 1BEC = 0 */
    void release(uint32_t u)
    {
        if (!s.tex[u]) return;
        s.reg[0x1A0C + 0x20 * u] = 0;
        s.tex[u] = 0;
    }

    /* 007CFAB8(W, mat, matid, lowb, 6, &B0, &C0, &B4, &B8, &BC, light) */
    void cfab8(uint32_t W, uint32_t mat, uint32_t matid, uint32_t lowb, bool light)
    {
        uint32_t fp = ld32(FPT + 4 * (0x1E2 + lowb));
        const bool r21 = (lowb & 6) && ld32(W + 0x20);
        const bool r19 = r21 && ld32(W + 0x24);
        if (ld16(W + 4) & 0x2000) fp = ld32(FPT + 4 * (0x1B2 + 8 * r19 + 4 + 2 * ((lowb & 0x10) != 0) + r21));
        const bool matchg = matid != b0;
        bool changed = matchg || fp != c0 || r19 || fu(ld32(W + 0x30)) != -1.0f || fu(ld32(W + 0x3C)) != -1.0f;
        if (light) {
            fp = ld32(FPT + 4 * 0x2C2);
            changed = true;
            tex(8, 0x012CAB30u);
        }
        if (!changed) {
            s.fp_program(fp);
            tex(4, ld32(W + 0xC));
            return;
        }
        if (r21) {
            tex(7, ld32(W + 0x20) + 0x20 * ld32(mat + 0x40));
            flags |= 1;
            if (r19) {
                tex(15, ld32(W + 0x24) + 0x20 * ld32(mat + 0x40));
                flags |= 2;
                fp = ld32(FPT + 4 * (0x262 + lowb));
            } else if (flags & 2) { release(15); flags &= ~2u; }
        } else {
            if (flags & 1) { release(7); flags &= ~1u; }
            if (flags & 2) { release(15); flags &= ~2u; }
        }
        c0 = fp;
        s.fp(fp);
        s.cst(21, ld32(mat + 0x30), uf(fu(ld32(mat + 0x34)) * fu(ld32(W + 0x2C))), ld32(mat + 0x60), 0);
        if (matchg) {
            b0 = matid;
            for (uint32_t u = 0; u < 4; u++) tex(u, ld32(mat + 4 * u));
            s.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);
            const uint32_t cull = (ld8(mat + 0x23) & 2) == 0;
            if (cull != b4) { b4 = cull; s.reg[0x183C] = cull; }
        }
        tex(4, ld32(W + 0xC));
    }

    /* mode 2's c[10].w: the first value below w the epsilon steps reach (single-precision fadds / fsubs) */
    static bool nudge(float f3, float k1, float& x)
    {
        float f1 = k1, f2 = f3 - f1, f7, f8;
        if (f2 != f3) { x = f2; return true; }
        for (int it = 0; it < 4096; it++) {
            f8 = f1 + f1; f7 = f2; f1 = f2 - f8;
            if (f1 != f3) { x = f7 - f8; return true; }
            f7 = f1; f1 = f8 + f8; f2 = f7 - f1; f8 = f1;
            if (f2 != f3) { x = f7 - f8; return true; }
        }
        return false;
    }

    /* 007D5500(recs, count): pair p = recs + 0x20 * i (the guest's compacted record i holds pair i's +4 / +8 / +0xC) */
    bool group(uint32_t recs, uint32_t count)
    {
        const uint32_t cfg = ld32(0x00F1F070u);
        s.vp_cur = 0; s.fp_cur = 0; s.va_mask = 0;
        for (uint32_t u = 0; u < 16; u++) { s.tex[u] = 0; s.reg[0x1740 + 4 * u] = 2; }
        s.reg[0x0A70] = 0;
        s.reg[0x0310] = 1;
        tex(6, 0x012B2220u);
        tex(5, 0x012B2200u);
        tex(13, 0x012B2200u);
        s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
        b0 = ~0u; b4 = ~0u; c0 = 0;
        const uint32_t m = ld32(cfg + 0x10) + 0x180;
        const uint32_t s90[4] = {ld32(m + 8), ld32(m + 0x18), ld32(m + 0x28), ld32(m + 0x38)};
        const float k0 = fu(K[0]), k1 = fu(K[1]), k2 = fu(K[2]), k5 = fu(K[5]), k6 = fu(K[6]);
        float pr = k0, pg = k0, pb = k0, pa = k0;
        uint32_t pmode = ~0u, pfmt = ~0u, ploc = ~0u;
        L.worst += 0x400;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t p = recs + 0x20 * i;
            L.slack += 0x4000;                        /* an FP ring copy (00B9C3D4) may carve below the limit */
            {
                const uint32_t d0 = ld8((ld32(p + 4) & ~0xFu) + 0xD), r6 = (ld32(p + 0xC) >> 2) & 6;
                const uint32_t va = ld32(VPT + 4 * (0xAE + d0 + r6)), vb = ld32(VPT + 4 * (0xB4 + d0));
                const uint32_t sa = 16u * ld16(va) + 0x20u * ld16(va + 0x16), sb = 16u * ld16(vb) + 0x20u * ld16(vb + 0x16);
                L.worst += 0x1600 + (sa > sb ? sa : sb);
            }
            uint32_t lo, hi;
            L.room(lo, hi);
            if (hi < 0x8000) break;                   /* the loop stops before this record */
            if (lo < 0x8000) { s.unsupported = true; return false; }
            const uint32_t w4 = ld32(p + 4), W = ld32(p + 8), r26 = ld32(p + 0xC);
            const uint32_t lod = w4 & 0xF, mesh = w4 & ~0xFu, lowb = r26 & 0xFF, r22 = r26 >> 8;
            if (const uint32_t Lp = ld32(W + 0x1C)) {
                const uint32_t x = ld32(Lp + 0xC4), mk = K[4];
                const auto sc = [&](uint32_t v) { return uf((float)v * k5); };   /* vcfux, vmaddfp with -0: one rounding */
                a0[3] = sc(x >> (K[3] & 31));
                a0[0] = sc((x << 16 | x >> 16) & mk);
                a0[1] = sc((x << 24 | x >> 8) & mk);
                a0[2] = sc(x & mk);
            }
            const uint32_t mode = ld8(mesh + 0x25);
            if (mode != pmode) {
                pmode = mode;
                if (mode == 2) {
                    float x;
                    if (!nudge(fu(s90[3]), k1, x)) { s.unsupported = true; return false; }
                    s.reg[0x0314] = 0x03020302u; s.reg[0x0318] = 0x00010001u;
                    s.cst(10, s90[0], s90[1], s90[2], uf(x));
                } else {
                    s.reg[0x0314] = 0x302u; s.reg[0x0318] = 0x03030303u;
                    s.cst(10, s90[0], s90[1], s90[2], s90[3]);
                }
            }
            uint32_t v19[4];
            c19_leaf(ctx, mesh + 0x30, v19);
            const uint32_t matid = ld16(mesh + 8), mat = ld32(MATS_PTR) + matid * 0x80, d = ld8(mesh + 0xD);
            if (d != pfmt) {
                pfmt = d;
                s.formats(ld32(0x00CF5824u + 8 * (d + 0xC)), ld32(0x00CF5820u + 8 * (d + 0xC)), 0xFFFF);
            }
            const uint32_t loc = ld32(ld32(W) + 0x14) >> 31;
            if (loc != ploc) {
                ploc = loc;
                const uint32_t b = loc << 31;
                s.reg[0x1680] = b; s.reg[0x1684] = b + 8; s.reg[0x1688] = b + 0xC;
                s.reg[0x168C] = b + 0x10; s.reg[0x1690] = b + 0x14; s.reg[0x1694] = b + 0x18;
            }
            const bool light = !(fu(a0[3]) <= k2);
            const uint32_t vp = ld32(VPT + 4 * (light ? 0xB4 + d : 0xAE + d + ((r26 >> 2) & 6)));
            s.vp(vp);
            float r = fu(ld32(mat + 0x24)), g = fu(ld32(mat + 0x28)), b = fu(ld32(mat + 0x2C));
            if (!(ld8(mat + 0x23) & 0x10)) {
                const uint32_t t = ld32(W + 8) + 16 * ((ld16(W + 4) & 0x200) ? ld8(mesh + 0x28) : 0u);
                r *= fu(ld32(t)); g *= fu(ld32(t + 4)); b *= fu(ld32(t + 8));
            }
            const float a = r22 ? (float)r22 * k6 : k0;
            const uint32_t abits = r22 ? uf(a) : K[0];
            const float dr = fabsf(pr - r), dg = fabsf(pg - g), db = fabsf(pb - b), da = fabsf(pa - a);
            float mx = ((double)dr - (double)dg >= 0) ? dr : dg;    /* fsel / vsel: NaN takes the second */
            mx = ((double)mx - (double)db >= 0) ? mx : db;
            mx = ((double)mx - (double)da >= 0) ? mx : da;
            if (mx > k1) {
                pr = r; pg = g; pb = b; pa = a;
                s.cst(20, uf(r), uf(g), uf(b), abits);
            }
            s.cst(19, v19[0], v19[1], v19[2], v19[3]);
            cfab8(W, mat, matid, lowb, light);
            if (!ceb20(L, s, mesh, ld32(W), lod, (ld16(W + 4) & 0x8000) != 0, (int32_t)ld32(W + 0x18))) {
                s.unsupported = true;
                return false;
            }
        }
        s.cst(10, s90[0], s90[1], s90[2], s90[3]);
        s.reg[0x0A70] = 1; s.reg[0x0310] = 0; s.reg[0x183C] = 1; s.reg[0x1738] = 0;
        vertex_arrays_off();
        if (flags & 1) { release(7); flags &= ~1u; }
        if (flags & 2) { release(15); flags &= ~2u; }
        return true;
    }

    /* vertex arrays 3+ of the context's mask: 1740 + 4i = 2, mask &= 7 */
    void vertex_arrays_off()
    {
        for (uint32_t i = 3; i < 16; i++) if (s.va_mask >> i & 1) s.reg[0x1740 + 4 * i] = 2;
        s.va_mask &= 7;
    }

    bool run(uint32_t recs, uint32_t n)
    {
        const uint32_t end = recs + 0x20 * (n >> 1);
        for (uint32_t p = recs; p < end; p += 0x20) {
            const uint32_t opd = ld32(p + 0x1C);
            if (!ea_ok(opd) || ld32(opd) != GUP_CODE) { s.unsupported = true; return false; }
        }
        if (recs < end) {
            const uint32_t c = ld32(0x012D7090u + 4 * ld32(0x012B1FD8u));
            const uint32_t sp = (uint32_t)ctx->gpr[1] - 0x90 - 0x1E0;
            if (!ea_ok(c) || !ea_ok(sp)) { s.unsupported = true; return false; }
            L.put0 = ld32(c + 8);
            L.lim = ld32(FIFO_LIMIT);
            L.worst = 0x400;
            for (uint32_t j = 0; j < 4; j++) a0[j] = ld32(sp + 0xA0 + 4 * j);
            for (uint32_t j = 0; j < 7; j++) K[j] = ld32(KTAB + 4 * j);
            flags = ld32(TEXFLAGS);
        }
        for (uint32_t p = recs; p < end;) {
            const uint32_t opd = ld32(p + 0x1C);
            uint32_t q = p + 0x20;
            while (q < end && ld32(q + 0x1C) == opd) q += 0x20;
            if (!group(p, (q - p) / 0x20)) return false;
            p = q;
        }
        /* 00727AC0 */
        s.reg[0x0310] = 0; s.reg[0x0304] = 0; s.reg[0x0A74] = 1; s.reg[0x183C] = 1; s.reg[0x0A70] = 1;
        s.reg[0x0A68] = 0; s.reg[0x0320] = 0x80068006u;
        vertex_arrays_off();
        return true;
    }
};

} // namespace

bool guppy_sorted(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    Gup g(ctx, s);
    return g.run(recs, n);
}

} // namespace r3nv
