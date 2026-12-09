/*
 * R3_NATIVE: the SKY record-run callbacks, buckets 0x32-0x37 (NATIVE_RE §14.4; R3_BUCKET_MAP.md). The R3 port of R2's
 * 0x1A-0x1F (r2_native_sky.cpp on wip/r2-native-misc, NATIVE_RE §13); the registrar is 0076D470, sky = 0x012C5C60,
 * dat = [sky], FP table 0x00FCAA40, VP table 0x00FE8400.
 *   0076DDE0  0x32        dome    rec0 only: c32..35 = 16 words at [rec+8], c42, one DRAW_ARRAYS triangle strip
 *   0076E4EC  0x35        clouds  rec0 only: the dome draw, blend by [m+0x40], c36..41 from 0076E2F8 (lifted), tex 4-6
 *   0076EE18  0x33 / 0x36 items   per record: 00BADA2C (per-item FP + units 8 / 9, c32..35, tex 0, DRAW_INDEX_ARRAY)
 *   0076F190  0x34 / 0x37 items   0076EE18 with blend (0, 1, 0x302, 0x303) and FP +0x15C (slot 5 patched from sky+0xA0)
 * Differences from R2: the FP patch slots are 6-9 / 5 / 0x13-0x14 (R2 1-4 / 0); the patches rewrite the program's
 * ucode in place, which the R3 model does not hash, so a patched FP ([fp+0x14] != 0) leaves 08E4 UNPREDICTED; the item
 * leaf 00BADA2C binds a per-item FP (00764590 lookup) with texture units 8 / 9 and disables them again after the draw;
 * the epilogues restore 183C / 0A70 / 0310 after the last draw (not judged). No FIFO room checks in any of them.
 * RE: tmp\audit\native\r3\sky\dis_sky.txt (the four callbacks), dis_sky2.txt (0076E2F8, 00BADA2C, 00764590), dsky.c.
 * Nothing is written to guest memory except free stack below r1 (0076E2F8 / 00764590 on a copied context).
 */
#include "r3_native_ncs.h"

void func_0076E2F8(ppu_context* ctx);   /* out[3][4] (r3) from the sky layer r5 / r6 and f1 (pure leaf, math lib) */
void func_00764590(ppu_context* ctx);   /* r3 = the FP of the u64 key at r4 in table r3 (bsearch, pure leaf) */

namespace r3nv {

namespace {

constexpr uint32_t SKY = 0x012C5C60u, FPTAB = 0x00FCAA40u, VPTAB = 0x00FE8400u;

void c32(Ncs& s, uint32_t m)
{
    for (uint32_t j = 0; j < 4; j++) s.cst_ea(32 + j, m + 16 * j);
}

/* the dome / cloud draw: 1714 x3 = 0, TRIANGLE_STRIP, DRAW_ARRAYS 0+100, 100+100, 200+58, then 1808 = 0 */
void dome_draw(Ncs& s)
{
    s.reg[0x1714] = 0;
    static const uint32_t w[3] = {0xFF000000u, 0xFF000100u, 0x57000200u};
    s.draw_arrays(6, w, 3);
}

/* 00BADA2C(item, m): returns whether it bound a per-item FP (the caller then rebinds its own) */
bool item(ppu_context* ctx, Ncs& s, uint32_t it, uint32_t m)
{
    uint32_t ifp;
    {
        const uint32_t r1 = (uint32_t)ctx->gpr[1];
        ppu_context c2 = *ctx;
        c2.gpr[1] = (r1 - 0x800) & ~0xFu;
        c2.gpr[3] = 0x012B6500u;
        c2.gpr[4] = it + 0x28;
        func_00764590(&c2);
        ifp = (uint32_t)c2.gpr[3];
    }
    const uint32_t t8 = ld32(it + 0x20), t9 = ld32(it + 0x24);
    if (ifp) {
        s.fp(ifp);   /* slots 0x13 / 0x14 patched from sky+0xF0 / sky+0x100 when present: [ifp+0x14] != 0 -> unp */
        if (t8) s.texture(8, t8);
        if (t9) s.texture(9, t9);
    }
    c32(s, m);
    s.texture(0, ld32(it + 8));
    s.reg[0x1714] = 0;
    s.draw(ld32(it), ld16(it + 4), false);
    if (!ifp) return false;
    if (t8 && s.tex[8]) { s.reg[0x1B0C] = 0; s.tex[8] = 0; }
    if (t9 && s.tex[9]) { s.reg[0x1B2C] = 0; s.tex[9] = 0; }
    return true;
}

bool items(ppu_context* ctx, uint32_t recs, uint32_t n, Ncs& s, bool add)
{
    const uint32_t dat = ld32(SKY);
    s.reg[0x183C] = 0;
    s.reg[0x0A70] = 0;
    s.reg[0x0310] = 1;
    s.reg[0x0314] = add ? 0x03020000u : 0x302u;
    s.reg[0x0318] = add ? 0x03030001u : 0x03030303u;
    s.formats(ld32(0x00CF5854u), ld32(0x00CF5850u), ~0u);
    const uint32_t v = ld32(dat + 0xF8), ib = ld32(dat + 0xFC);
    s.reg[0x1680] = v; s.reg[0x1684] = v + 8; s.reg[0x1688] = v + 0xC;
    s.vp(ld32(VPTAB + 0x70));
    s.reg[0x181C] = ib & 0x1FFFFFFFu;
    s.reg[0x1820] = ib >> 31 | 0x10u;
    const uint32_t skyfp = ld32(FPTAB + (add ? 0x15C : 0x158));
    bool rebind = true;
    for (uint32_t i = 0; i < n; i++) {   /* while (i != n), like R2 */
        const uint32_t rec = recs + 0x10 * i;
        if (rebind) s.fp(skyfp);           /* add: slot 5 patched from sky+0xA0 first */
        rebind = item(ctx, s, ld32(rec + 4), ld32(rec + 8));
    }
    return true;
}

} // namespace

bool sky_dome(ppu_context* /*ctx*/, uint32_t /*bucket*/, uint32_t recs, uint32_t /*n*/, Ncs& s)
{
    s.reg[0x183C] = 0;
    s.reg[0x0A70] = 0;
    s.formats(ld32(0x00CF584Cu), ld32(0x00CF5848u), 3);
    const uint32_t vb = ld32(SKY + 4);
    s.reg[0x1680] = vb; s.reg[0x1684] = vb + 0x10;
    s.vp(ld32(VPTAB + 0x68));
    c32(s, ld32(recs + 8));
    s.cst_ea(42, SKY + 0x90);
    s.fp(ld32(FPTAB + 0x14C));   /* slots 6-9 patched from sky+0xB0 */
    dome_draw(s);
    return true;
}

bool sky_clouds(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t /*n*/, Ncs& s)
{
    const uint32_t m = ld32(recs + 8), dat = ld32(SKY);
    s.reg[0x183C] = 0;
    s.reg[0x0A70] = 0;
    uint32_t fp;
    if (ld32(m + 0x40)) {
        s.reg[0x0310] = 1; s.reg[0x0314] = 0x302u; s.reg[0x0318] = 0x03030303u;
        fp = ld32(FPTAB + 0x150);
    } else {
        s.reg[0x0310] = 0;
        fp = ld32(FPTAB + 0x154);
    }
    s.formats(ld32(0x00CF584Cu), ld32(0x00CF5848u), ~0u);
    const uint32_t vb = ld32(SKY + 4);
    s.reg[0x1680] = vb; s.reg[0x1684] = vb + 0x10; s.reg[0x1688] = vb + 0x14;
    s.vp(ld32(VPTAB + 0x6C));
    c32(s, m);
    /* 0076E2F8 x2 into r1+0x70 / r1+0xA0 of the callback's frame: 6 rows, c36..41 (1EFC = 0x24) */
    const uint32_t r1 = (uint32_t)ctx->gpr[1], out = (r1 - 0x1000) & ~0xFu;
    uint64_t f1 = (uint64_t)ld32(SKY + 0x10) << 32 | ld32(SKY + 0x14);
    for (uint32_t h = 0; h < 2; h++) {
        ppu_context c2 = *ctx;
        c2.gpr[1] = (r1 - 0x800) & ~0xFu;
        c2.gpr[3] = out + 0x30 * h;
        c2.gpr[5] = SKY + (h ? 0x40 : 0x28);
        c2.gpr[6] = dat + (h ? 0x7C : 0x60);
        memcpy(&c2.fpr[1], &f1, 8);
        func_0076E2F8(&c2);
    }
    for (uint32_t j = 0; j < 6; j++) s.cst_ea(36 + j, out + 16 * j);
    s.cst_ea(42, SKY + 0x90);
    s.fp(fp);                    /* slots 6-9 patched from sky+0xB0 */
    s.texture(4, ld32(dat + 0xE8));
    s.texture(5, ld32(dat + 0xEC));
    s.texture(6, ld32(dat + 0xF0));
    dome_draw(s);
    return true;
}

bool sky_items(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { return items(ctx, recs, n, s, false); }
bool sky_items_add(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { return items(ctx, recs, n, s, true); }

} // namespace r3nv
