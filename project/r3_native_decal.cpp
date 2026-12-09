/*
 * R3_NATIVE: the per-record callback dispatcher 007D623C (NATIVE_RE §14.18; tmp\audit\native\r3\R3_BUCKET_MAP.md).
 * Records name a callback (+0xC an OPD; the dispatcher calls [OPD] with the caller's TOC). Modelled:
 *   bucket 0x5C   007101E8  sub 0, 00711418  sub 1, 007124D8  sub 2 (alpha-tested)
 *   bucket 0x30   the typed decal pair callbacks (0x56 pairs posted by 007100D8; 00727C5C compacts a group and calls
 *                 007D623C): 0070D7B0  A, 0070E038  B, 0070E890  C (two inline texture units)
 * Any other callback (0070F2C8 of 007173A0's pairs: VMX colour cache and FP patch loops; 0x5B; 007168D4..) makes the
 * run unsupported (not judged). decal_pairs() runs the same model on an uncompacted 0x56 pair list (0x20 apart).
 *
 * The pair callbacks(gctx, a, b, flags): flags & 0x100: the prologue then the full FP header (A [0x00FCB77C], B
 * [0x00FCAA74], C [0x00FCB780]; no FP words without the prologue). A / B: 0A70 / 0A74 = 1 (A: 0A6C = 0x207), 0324 /
 * 0370 = 0. C: 0A70 = 0, 0A74 / 0310 = 1, 0314-0320 = 0x80038003 / 0x80048004 / 0x4F0F0F0F / 0x80068006, its texture
 * caches [0x012AF0DC] / [0x012AF0E0] = 0. Then 1750 / 1754 = 2 and the object loop (A ignores [a+0x120]): 1680-168C on
 * a location change; on a +0xD change 4 entries of [0x00CF588C] (byte != 0) or 2 of [0x00CF5884] then 1748 / 174C = 2,
 * VP [0x00FE8400 + 4 * (byte + 0x9A)] (C: + 0x9E); C then per unit u < 2 the material's ([0x012B6500] + 0x80 * u16
 * [obj+8]) +4u texture t (t != 0 and != the cache): 1A00 + 0x20u .. +0x18 = t[0..6], 1840 + 4u = t[7] inline; then
 * 007CEB20. flags & 0x200: the epilogue (A / B: 0A70 / 0A74 = 1 (A: 0A6C = 0x203), 1738 = 0, 174C / 1750 = 2, 0324 =
 * 0x01010101, 0370 = 0xFFF0; C: 0A70 = 1, 0310 = 0, 0A74 = 1, 1738 = 0, 174C / 1750 = 2).
 *
 * 007D623C(records, n), records 0x10: u16 +0 bucket, u16 +2, +4 a, +8 b, +0xC OPD. Per record (stops before a record
 * with under 0x8000 bytes of room, as the moby passes): flags = 2 | 0x100 (OPD != the previous one, init 0) | 0x200
 * (last record, or the next record's OPD differs) | 0x400 (bucket 0x56) | 0x800 (bucket > 0x4A) | (u16 [b+4] >> 4 &
 * 0xF) << 12 | u16 +2 << 16; [OPD](gcm context, a, b, flags). Epilogue: the context's +0x60 / +0x5C / +0x18 and the 16
 * texture caches = 0 (no words), 1740 + 4i = 2 for every i < 16, [0x012CAB00] bits 0 / 1 cleared (the caches are 0:
 * no 1AEC / 1BEC words).
 *
 * The callbacks(gctx, a, b, flags): W = [[a + 0x160 + 4 * u16 [b+0x3A]] + 4], FP = [0x00FCAA74]. flags & 0x100: the
 * prologue (blend 0328-0364 / 0A6C-0A74 / 0310-0318; 007101E8 also c[7] = [[cfg+0x10]+0x130]) then the full FP header
 * (08E4 / 1D60 / 0B40-0B64, not cached in gctx+0x5C); 007124D8 sends the header on every call. 007124D8: alpha = W ?
 * min(max([W], K0), K1) (fsel / frsp) : [0x007101D0]; alpha <= [0x007101D4] skips to the epilogue. Then 08E4 (when not
 * already in the header path), 174C / 1750 / 1754 = 2 (007101E8: 174C / 1754). Objects: list [[a+0x54]+0x24] / count
 * u16 [[a+0x54]+0x18] (or [a+0x120] / 1), mask u64 [a+0x118] (one bit per list entry {objects, n}), objects 0x40 apart
 * skipped when +0x27 & 3: 1680 / 1684 / 1688 (/ 1690) on a location change ([[b]+0x14] >> 31), on a +0xD change the
 * raw format entries (1740 + 4 * e[0] = e[3] << 8 | e[2] << 4 | e[1]; the array mask is not updated) and 00B869A8 (an
 * uncached VP upload, gctx+0x60 kept), then 007CEB20(obj, [b], 0, u16 [b+4] & 0x8000, -1). flags & 0x200: the
 * epilogue (1738, 0328, 0A70, 0310, ...; 007101E8 also c[7] = (+0x130..+0x138, 0)).
 * The colour maths (006E5780 / 00B6C39C / 007C695C) only feed the FP constants patched in memory ([fp+0x14] != 0):
 * no FIFO words.
 * RE: tmp\audit\native\r3\moby\d_623c.txt, d_01e8.txt, d_1418.txt, d_24d8.txt, d_869a8.txt, d_d7b0.txt, d_e038.txt,
 * d_e890.txt, d_f2c8.txt, decal.c (the pair posters 007100D8 / 007173A0).
 */
#include "r3_native_moby.h"

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

struct Decal {
    Ncs& s;
    moby::Leaf L;

    explicit Decal(Ncs& n) : s(n), L(n) {}

    static bool fp_upload(uint32_t f) { return ld32(f + 0x14) != 0 || ld32(f + 0xC) == 0; }

    /* the full FP header: as 00B79884 but without the gctx+0x5C cache (always sent, cache kept) */
    void fp_full(uint32_t f)
    {
        if (fp_upload(f)) L.slack += 0x4000;
        const uint32_t keep = s.fp_cur;
        s.fp_cur = ~0u;
        s.fp(f);
        s.fp_cur = keep;
    }

    void fp_prog(uint32_t f)
    {
        if (fp_upload(f)) L.slack += 0x4000;
        s.fp_program(f);
    }

    /* 00B869A8(gctx, vp): 00B79CCC's words without the gctx+0x60 cache */
    void vp_force(uint32_t p)
    {
        const uint32_t keep = s.vp_cur;
        s.vp_cur = ~0u;
        s.vp(p);
        s.vp_cur = keep;
    }

    /* a raw format entry e: 1740 + 4 * e[0] = e[3] << 8 | e[2] << 4 | e[1] */
    void fmt(uint32_t e)
    {
        s.reg[0x1740 + 4 * (uint32_t)ld8(e)] = (uint32_t)ld8(e + 3) << 8 | (uint32_t)ld8(e + 2) << 4 | ld8(e + 1);
    }

    /* E890's private texture caches [0x012AF0DC] / [0x012AF0E0] (units 0 / 1), read at the run start */
    uint32_t g0 = 0, g1 = 0;

    /* inline texture words (no gcm-context cache): 1A00 + 0x20 * u .. +0x18 = desc[0..6], 1840 + 4 * u = desc[7] */
    void tex_inline(uint32_t u, uint32_t d)
    {
        for (uint32_t w = 0; w < 7; w++) s.reg[0x1A00 + 0x20 * u + 4 * w] = ld32(d + 4 * w);
        s.reg[0x1840 + 4 * u] = ld32(d + 0x1C);
    }

    /* the object loop; sub = the callback (0: 007101E8, 1: 00711418, 2: 007124D8, 3: 0070D7B0, 4: 0070E038,
       5: 0070E890) */
    bool objects(uint32_t sub, uint32_t a, uint32_t b)
    {
        const bool typed = sub >= 3;
        const uint32_t S = ld32(a + 0x54);
        uint32_t list = ld32(S + 0x24), count = ld16(S + 0x18);
        if (sub != 3 && ld32(a + 0x120)) { list = ld32(a + 0x120); count = 1; }
        uint64_t mask = (uint64_t)ld32(a + 0x118) << 32 | ld32(a + 0x11C);
        uint32_t prev_loc = ~0u, prev_fmt = ~0u;
        const uint32_t inst = ld32(b);
        const bool vpswap = (ld16(b + 4) & 0x8000) != 0;
        for (uint32_t i = 0; mask && i < count; i++, list += 8, mask >>= 1) {
            if (!(mask & 1)) continue;
            const uint32_t objs = ld32(list), n = ld32(list + 4);
            for (uint32_t j = 0; j < n; j++) {
                const uint32_t obj = objs + 0x40 * j;
                if (ld8(obj + 0x27) & 3) continue;
                L.worst += 0x200;
                const uint32_t loc = ld32(inst + 0x14) >> 31;
                if (loc != prev_loc) {
                    prev_loc = loc;
                    const uint32_t v = loc << 31;
                    s.reg[0x1680] = v; s.reg[0x1684] = v + 8; s.reg[0x1688] = v + 0xC;
                    if (sub == 0) s.reg[0x1690] = v + 0x14;
                    if (typed) s.reg[0x168C] = v + 0x10;
                }
                const uint32_t fb = ld8(obj + 0xD);
                if (fb != prev_fmt) {
                    prev_fmt = fb;
                    uint32_t vp;
                    if (sub == 0) {
                        if (fb) {
                            const uint32_t t = ld32(0x00CF588Cu);
                            fmt(t); fmt(t + 4); fmt(t + 8); fmt(t + 0x10);
                            vp = ld32(0x00FE8400u + 0x314);
                        } else {
                            const uint32_t t = ld32(0x00CF5884u);
                            fmt(t);
                            s.reg[0x1744] = 2; s.reg[0x1750] = 2;
                            fmt(t + 8);
                            s.reg[0x1750] = 2;
                            vp = ld32(0x00FE8400u + 0x310);
                        }
                    } else {
                        if (fb) {
                            const uint32_t t = ld32(0x00CF588Cu);
                            fmt(t); fmt(t + 4); fmt(t + 8);
                            if (typed) fmt(t + 0xC);
                        } else {
                            const uint32_t t = ld32(0x00CF5884u);
                            fmt(t); fmt(t + 4);
                            s.reg[0x1748] = 2;
                            if (typed) s.reg[0x174C] = 2;
                        }
                        vp = ld32(0x00FE8400u + 4 * (fb + (sub == 5 ? 0x9Eu : 0x9Au)));
                    }
                    L.worst += 0x600 + 16u * ld16(vp) + 0x20u * ld16(vp + 0x16);
                    vp_force(vp);
                }
                if (sub == 5) {
                    const uint32_t mat = ld32(0x012B6500u) + 0x80u * ld16(obj + 8);
                    const uint32_t t0 = ld32(mat), t1 = ld32(mat + 4);
                    if (t0 && t0 != g0) { tex_inline(0, t0); g0 = t0; }
                    if (t1 && t1 != g1) { tex_inline(1, t1); g1 = t1; }
                    L.worst += 0x60;
                }
                if (!L.ceb20(obj, inst, 0, vpswap, -1)) return false;
            }
        }
        return true;
    }

    static void blend_state(Ncs& s, uint32_t eq, uint32_t ref, uint32_t dst)
    {
        s.reg[0x0328] = 1;
        s.reg[0x0330] = eq; s.reg[0x0334] = ref; s.reg[0x0338] = 0xFF;
        s.reg[0x0350] = eq; s.reg[0x0354] = ref; s.reg[0x0358] = 0xFF;
        s.reg[0x032C] = 0xFF; s.reg[0x034C] = 0xFF;
        s.reg[0x033C] = 0x1E00; s.reg[0x0340] = 0x1E00; s.reg[0x0344] = dst;
        s.reg[0x035C] = 0x1E00; s.reg[0x0360] = 0x1E00; s.reg[0x0364] = dst;
    }

    void c7(uint32_t last)
    {
        const uint32_t V = ld32(ld32(0x00F1F070u) + 0x10) + 0x130;
        s.cst(7, ld32(V), ld32(V + 4), ld32(V + 8), last ? ld32(V + 0xC) : 0u);
    }

    /* 007101E8 */
    bool sub0(uint32_t a, uint32_t b, uint32_t flags)
    {
        const uint32_t fp = ld32(0x00FCAA74u);
        if (flags & 0x100) {
            c7(1);
            blend_state(s, 0x207, 0, 0x1E01);
            s.reg[0x0A70] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;
            s.reg[0x0314] = 0x03020302u; s.reg[0x0318] = 0x03030303u;
            fp_full(fp);
        } else fp_prog(fp);
        s.reg[0x174C] = 2; s.reg[0x1754] = 2;
        if (!objects(0, a, b)) return false;
        if (flags & 0x200) {
            s.reg[0x1738] = 0; s.reg[0x174C] = 2; s.reg[0x1750] = 2; s.reg[0x1754] = 2;
            s.reg[0x0328] = 0; s.reg[0x0A70] = 1; s.reg[0x0310] = 0;
            c7(0);
        }
        return true;
    }

    /* 00711418 */
    bool sub1(uint32_t a, uint32_t b, uint32_t flags)
    {
        const uint32_t fp = ld32(0x00FCAA74u);
        if (flags & 0x100) {
            blend_state(s, 0x207, 0xFD, 0x1E01);
            s.reg[0x0A70] = 1; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;
            s.reg[0x0314] = 0x03020302u; s.reg[0x0318] = 0x03030303u;
            fp_full(fp);
        } else fp_prog(fp);
        s.reg[0x174C] = 2; s.reg[0x1750] = 2; s.reg[0x1754] = 2;
        if (!objects(1, a, b)) return false;
        if (flags & 0x200) {
            s.reg[0x1738] = 0; s.reg[0x174C] = 2; s.reg[0x1750] = 2;
            s.reg[0x0328] = 0; s.reg[0x0A70] = 1; s.reg[0x0310] = 0;
        }
        return true;
    }

    /* 007124D8's alpha: W ? fsel / frsp clamp of [W] into [K0 (NaN, negatives), K1] : [0x007101D0] */
    static float alpha(uint32_t W)
    {
        if (!W) return fu(ld32(0x007101D0u));
        double k0, k1;
        const uint64_t q0 = (uint64_t)ld32(0x007101D8u) << 32 | ld32(0x007101DCu);
        const uint64_t q1 = (uint64_t)ld32(0x007101E0u) << 32 | ld32(0x007101E4u);
        memcpy(&k0, &q0, 8); memcpy(&k1, &q1, 8);
        const double x = fu(ld32(W));
        const float f1 = (float)(x >= 0.0 ? x : k0);
        const float f2 = (float)((double)f1 - k1);
        return (float)(f2 >= 0.0f ? k1 : (double)f1);
    }

    /* 007124D8 */
    bool sub2(uint32_t a, uint32_t b, uint32_t flags, uint32_t W)
    {
        const uint32_t fp = ld32(0x00FCAA74u);
        if (flags & 0x100) {
            blend_state(s, 0x205, 0xFD, 0x1E00);
            s.reg[0x0A70] = 0; s.reg[0x0A74] = 1; s.reg[0x0A6C] = 0x204; s.reg[0x0310] = 1;
            s.reg[0x0314] = 0x03020302u; s.reg[0x0318] = 0x03030303u;
        }
        fp_full(fp);
        const float al = alpha(W), th = fu(ld32(0x007101D4u));
        if (!(al < th || al == th)) {                    /* fcmpu, cror lt | eq: NaN draws */
            fp_prog(fp);
            s.reg[0x174C] = 2; s.reg[0x1750] = 2; s.reg[0x1754] = 2;
            if (!objects(2, a, b)) return false;
        }
        if (flags & 0x200) {
            s.reg[0x0328] = 0; s.reg[0x0A70] = 1; s.reg[0x0A74] = 1; s.reg[0x0A6C] = 0x203;
            s.reg[0x0310] = 0; s.reg[0x1738] = 0;
        }
        return true;
    }

    /* 0070D7B0 (3) / 0070E038 (4): the typed decal pair callbacks A / B (bucket 0x30 records of a 0x56 pair). The
       FP header only in the prologue (no FP words otherwise) */
    bool sub_ab(uint32_t sub, uint32_t a, uint32_t b, uint32_t flags)
    {
        if (flags & 0x100) {
            s.reg[0x0A70] = 1; s.reg[0x0A74] = 1;
            if (sub == 3) s.reg[0x0A6C] = 0x207;
            s.reg[0x0324] = 0; s.reg[0x0370] = 0;
            fp_full(ld32(sub == 3 ? 0x00FCB77Cu : 0x00FCAA74u));
        }
        s.reg[0x1750] = 2; s.reg[0x1754] = 2;
        if (!objects(sub, a, b)) return false;
        if (flags & 0x200) {
            s.reg[0x0A70] = 1; s.reg[0x0A74] = 1;
            if (sub == 3) s.reg[0x0A6C] = 0x203;
            s.reg[0x1738] = 0; s.reg[0x174C] = 2; s.reg[0x1750] = 2;
            s.reg[0x0324] = 0x01010101u; s.reg[0x0370] = 0xFFF0u;
        }
        return true;
    }

    /* 0070E890 (5): pair callback C, the two inline texture units from the object's material */
    bool sub_c(uint32_t a, uint32_t b, uint32_t flags)
    {
        if (flags & 0x100) {
            s.reg[0x0A70] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;
            g0 = g1 = 0;
            s.reg[0x0314] = 0x80038003u; s.reg[0x0318] = 0x80048004u;
            s.reg[0x031C] = 0x4F0F0F0Fu; s.reg[0x0320] = 0x80068006u;
            fp_full(ld32(0x00FCB780u));
        }
        s.reg[0x1750] = 2; s.reg[0x1754] = 2;
        if (!objects(5, a, b)) return false;
        if (flags & 0x200) {
            s.reg[0x0A70] = 1; s.reg[0x0310] = 0; s.reg[0x0A74] = 1;
            s.reg[0x1738] = 0; s.reg[0x174C] = 2; s.reg[0x1750] = 2;
        }
        return true;
    }

    /* stride 0x10: 007D623C's records; 0x20: an uncompacted 0x56 pair list (00727C5C compacts it before the call) */
    bool run(uint32_t recs, uint32_t n, uint32_t stride = 0x10)
    {
        if (n && !L.start()) { s.unsupported = true; return false; }
        g0 = ld32(0x012AF0DCu); g1 = ld32(0x012AF0E0u);
        uint32_t prev = 0;
        L.worst = 0x400;
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t rec = recs + stride * i;
            L.worst += 0x400;
            const int room = L.room_ok();
            if (room == 0) break;
            if (room < 0) { s.unsupported = true; return false; }
            const uint32_t opd = ld32(rec + 0xC), a = ld32(rec + 4), b = ld32(rec + 8);
            uint32_t flags = 2;
            if (opd != prev) { prev = opd; flags = 0x102; }
            if (i + 1 >= n || ld32(rec + stride + 0xC) != prev) flags |= 0x200;
            const uint32_t W = ld32(ld32(a + 0x160 + 4 * (uint32_t)ld16(b + 0x3A)) + 4);
            bool ok;
            switch (ld32(opd)) {
            case 0x007101E8u: ok = sub0(a, b, flags); break;
            case 0x00711418u: ok = sub1(a, b, flags); break;
            case 0x007124D8u: ok = sub2(a, b, flags, W); break;
            case 0x0070D7B0u: ok = sub_ab(3, a, b, flags); break;
            case 0x0070E038u: ok = sub_ab(4, a, b, flags); break;
            case 0x0070E890u: ok = sub_c(a, b, flags); break;
            default: ok = false; break;
            }
            if (!ok) { s.unsupported = true; return false; }
        }
        s.vp_cur = 0; s.fp_cur = 0; s.va_mask = 0;
        for (uint32_t u = 0; u < 16; u++) s.tex[u] = 0;
        for (uint32_t i = 0; i < 16; i++) s.reg[0x1740 + 4 * i] = 2;
        L.cab00 &= ~3u;
        return true;
    }
};

} // namespace

bool decal_custom(ppu_context* /*ctx*/, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    Decal d(s);
    return d.run(recs, n);
}

bool decal_pairs(Ncs& s, uint32_t pairs, uint32_t n)
{
    Decal d(s);
    return d.run(pairs, n, 0x20);
}

} // namespace r3nv
