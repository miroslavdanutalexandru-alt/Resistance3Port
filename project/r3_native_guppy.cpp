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
 * 007CEB20 / 007CFAB8: the shared models r3nv::moby::Leaf::ceb20 / cfab8 (r3_native_moby.h, accuracy-cpu's), with
 * p5 = 6 and light = sp+A0 when lit.
 * Unsupported (not judged): a group of another OPD, a room near a threshold, an unreadable cached segment, skinned
 * meshes the SPU fills.
 * RE: tmp\audit\native\r3\guppy\d_7c5c.txt, d_7AC0.txt, d_5500.txt, d_FAB8.txt, g4.c, g_1230.c, d_5780.txt.
 */
#include "r3_native_moby.h"

#include <cstring>

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* c[19] = 00762F34(in): run on a copy of the context with its output below the stack */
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

/* ---- the guppy pass ---- */

enum : uint32_t {
    FPT = 0x00FCAA40u, VPT = 0x00FE8400u, KTAB = 0x007D54E4u, GUP_CODE = 0x007D5500u,
    MATS_PTR = 0x012B6500u,
};

struct Gup {
    ppu_context* ctx;
    Ncs& s;
    moby::Leaf L;                /* the shared 007CEB20 state; L.cab00 = [0x012CAB00] (bit 0 unit 7, bit 1 unit 15) */
    moby::FabCache fc;           /* 007CFAB8's caches: sp+B0 / C0 / B4 / B8 / BC */
    uint32_t sp = 0;             /* 007D5500's r1 */
    uint32_t a0[4] = {};         /* 007D5500's sp+A0..AC (they outlive the call: the same frame for every group) */
    uint32_t K[7] = {};

    Gup(ppu_context* c, Ncs& n) : ctx(c), s(n), L(n) {}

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
        fc = moby::FabCache{};
        const uint32_t m = ld32(cfg + 0x10) + 0x180;
        const uint32_t s90[4] = {ld32(m + 8), ld32(m + 0x18), ld32(m + 0x28), ld32(m + 0x38)};
        const float k0 = fu(K[0]), k1 = fu(K[1]), k2 = fu(K[2]), k5 = fu(K[5]), k6 = fu(K[6]);
        float pr = k0, pg = k0, pb = k0, pa = k0;
        uint32_t pmode = ~0u, pfmt = ~0u, ploc = ~0u;
        L.worst += 0x400;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t p = recs + 0x20 * i;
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
            uint32_t t0[16];
            memcpy(t0, s.tex, sizeof t0);
            const bool fab = moby::cfab8(L, fc, W, mat, matid, lowb, 6, light ? sp + 0xA0 : 0);
            /* the shared Ncs::texture leaves the unit's older predicted words (e.g. release()'s 1AEC = 0) in place */
            for (uint32_t u = 0; u < 16; u++)
                if (s.tex[u] != t0[u]) {
                    for (uint32_t j = 0; j < 8; j++) s.reg.erase(0x1A00 + 0x20 * u + 4 * j);
                    s.reg.erase(0x1840 + 4 * u);
                }
            if (!fab ||
                !L.ceb20(mesh, ld32(W), lod, (ld16(W + 4) & 0x8000) != 0, (int32_t)ld32(W + 0x18))) {
                s.unsupported = true;
                return false;
            }
        }
        s.cst(10, s90[0], s90[1], s90[2], s90[3]);
        s.reg[0x0A70] = 1; s.reg[0x0310] = 0; s.reg[0x183C] = 1; s.reg[0x1738] = 0;
        vertex_arrays_off();
        if (L.cab00 & 1) { release(7); L.cab00 &= ~1u; }
        if (L.cab00 & 2) { release(15); L.cab00 &= ~2u; }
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
            sp = (uint32_t)ctx->gpr[1] - 0x90 - 0x1E0;
            if (!ea_ok(sp) || !L.start()) { s.unsupported = true; return false; }
            L.worst = 0x400;
            for (uint32_t j = 0; j < 4; j++) a0[j] = ld32(sp + 0xA0 + 4 * j);
            for (uint32_t j = 0; j < 7; j++) K[j] = ld32(KTAB + 4 * j);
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
