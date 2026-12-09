/*
 * R3_NATIVE: the tie main (material) pass, the second half of the light pre-pass renderer (NATIVE_RE §14.2): bucket
 * 0x23 callback 00788678 (OPD 0x00EF7BC8) and bucket 0x24 callback 0078BCCC (OPD 0x00EF7BE8). Each record redraws
 * the pre-pass meshes against the pre-pass depth: the vertex program and its fixed state come from a prebuilt block
 * the callback CALLs (007E8938, table 0x012D81C0) plus one 7-word packet of it (007E8A0C), the instance block is
 * c[36..42] / c[17] / c[19] (00783E0C), c[4] the instance's packed colour (00783868), c[21] / c[22] the material,
 * SET_RENDER_ENABLE (1E98) the pre-pass occlusion report of the record, then the material / FP step (00784F10,
 * 007848A8, 00785528) and the mesh loops (007844CC / 007846D4 / inline) into the draw leaf 007840D0.
 * 00788678's flags & 8 records go to 00787798 (not modelled: the run is unsupported).
 * RE: tmp\audit\r3\disc\d7.c (callbacks), d8.c (00783E0C, 00784F10, 007848A8, 00785528, 007844CC, 007846D4, 007E8938,
 * 007E8A0C, 00761230), d10.c (00BAE1F8, 0085C3AC), d11.c (00BAA7E0); wt\r3-native\scratch\dis_788678.txt / dis_78bccc.txt.
 */
#include "r3_native_ncs.h"

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */
void func_00783868(ppu_context* ctx);   /* (gctx r3, inst r4): 1EFC = 4, c[4] from inst +0xF8..0xFD (pure but the FIFO) */

namespace r3nv {

namespace {

struct Trk { uint32_t mat = 0xFFFF, mat2 = 0xFFFF, fp = 0; };

inline uint32_t fmul_bits(uint32_t a, uint32_t b)
{
    float x, y;
    memcpy(&x, &a, 4); memcpy(&y, &b, 4);
    const float r = x * y;   /* lfs / fmul / frsp of two singles: the double product is exact, one rounding */
    uint32_t u;
    memcpy(&u, &r, 4);
    return u;
}

inline void st32(uint32_t ea, uint32_t v) { uint8_t* p = vm_base + ea; p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* 00783868(gctx, inst): run on a copied context with a scratch gcm context whose +8 cursor is scratch below r1 */
void c4(ppu_context* ctx, Ncs& s, uint32_t inst)
{
    const uint32_t r1 = (uint32_t)ctx->gpr[1];
    const uint32_t g = (r1 - 0xC00) & ~0xFu, buf = (r1 - 0xB00) & ~0xFu;
    st32(g + 8, buf);
    ppu_context c2 = *ctx;
    c2.gpr[1] = (r1 - 0x400) & ~0xFu;
    c2.gpr[3] = g;
    c2.gpr[4] = inst;
    func_00783868(&c2);
    if (ld32(buf) != 0x00141EFCu || ld32(buf + 4) != 4) { s.unp = true; return; }
    s.cst(4, ld32(buf + 8), ld32(buf + 0xC), ld32(buf + 0x10), ld32(buf + 0x14));
}

/* 00761230(1, 1, 1): units 6 / 5 / 13 (each only when the context's cache differs) */
void prologue(Ncs& s)
{
    const bool gate = ld8(ld32(0x00F1F070u) + 0x1C) != 0;
    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u; s.reg[0x1688] = 0x8000000Cu; s.reg[0x168C] = 0x80000010u;
    if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }
    else s.reg[0x0A70] = 1;
    s.texture(6, gate ? 0x012B2914u : 0x012B2220u);
    s.texture(5, ld32(0x012C8A68u));
    s.texture(13, ld32(0x012C5E34u));
}

/* 00783E0C(inst, mesh): c[36..39], c[40..42], c[17], c[19] = 00762F34(mesh + 0x30) */
void instance(ppu_context* ctx, Ncs& s, uint32_t inst, uint32_t mesh)
{
    uint32_t v[4];
    leaf_out(ctx, func_00762F34, mesh + 0x30, 0, 1, v);
    for (uint32_t j = 0; j < 7; j++) s.cst_ea(36 + j, inst + 0x40 + 0x10 * j);
    s.cst_ea(17, inst + 0xC0);
    s.cst(19, v[0], v[1], v[2], v[3]);
}

/* 1E98: the record's pre-pass occlusion report (slot [0x012C8D24] + idx when idx < [0x012C8D20]) or render always */
void cond(Ncs& s, uint32_t rec)
{
    const uint32_t idx = ld32(rec + 8) & 0xFFFF;
    const uint32_t r = idx < ld32(0x012C8D20u) ? ld32(0x012C8D24u) + idx : 0;
    s.reg[0x1E98] = (r ? 0x02000000u : 0x01000000u) | ((r << 4) + 0x1000u);
}

/* the material / FP step: 00784F10 (v 0, FP 0x132), 007848A8 (v 1, FP 0xB2, units 4 / 0xE from inst+0xE4),
   00785528 (v 2, FP 0x1C2, FP 0 -> sel & ~0x10) */
void material(Ncs& s, Trk& t, int v, uint32_t inst, uint32_t matid, uint32_t mat2id, uint32_t sel, uint32_t lm)
{
    const uint32_t hi = mat2id != 0xFFFF ? 0x40u : 0u, base = v == 0 ? 0x132u : v == 1 ? 0xB2u : 0x1C2u;
    uint32_t fp = ld32(0x00FCAA40u + 4 * ((hi | sel) + base));
    if (v == 2 && fp == 0) { sel &= ~0x10u; fp = ld32(0x00FCAA40u + 4 * ((hi | sel) + base)); }
    const uint32_t fp0 = t.fp, mats = ld32(0x012B6500u), mat = mats + matid * 0x80;
    bool b = matid != t.mat || fp0 != fp;
    if (b) {
        t.fp = fp;   /* the FP constant patches (00BAB4F4 / 00B9C5D0, 0x012C5F28 rows) only reach a ring copy */
        if (matid != t.mat) {
            t.mat = matid;
            for (uint32_t u = 0; u < 4; u++) s.texture(u, ld32(mat + 4 * u));
            s.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);
            s.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0;
        }
    }
    s.cst(21, ld32(mat + 0x30), fmul_bits(ld32(mat + 0x34), ld32(inst + 0xF4)), 0, 0);
    if (mat2id == 0xFFFF) t.mat2 = 0xFFFF;
    else {
        if (mat2id != t.mat2) {   /* the guest also re-selects the FP on an FP change; b is already set then */
            b = true;
            const uint32_t mat2 = mats + mat2id * 0x80;
            for (uint32_t u = 0; u < 4; u++) s.texture(8 + u, ld32(mat2 + 4 * u));
            t.mat2 = mat2id;
        }
        s.texture(0xC, lm == 0xFFFF ? 0x012B2220u : ld32(0x012B65E0u) + lm * 0x20);
    }
    if (b) s.fp(fp);
    if (v == 1) {
        const uint32_t t4 = ld32(0x012B65A8u) + (uint32_t)ld16(inst + 0xE4) * 0x40;
        s.texture(4, t4);
        s.texture(0xE, t4 + 0x20);
    }
    if (sel & 6) s.texture(7, ld32(inst + 0xE0) + ld32(mat + 0x40) * 0x20);   /* 00BAE1F8 / 00BAA7E0 */
    else if (s.tex[7]) { s.tex[7] = 0; s.unp = true; }                        /* 1AEC = 0 */
}

/* the mesh loop: 1738 = the instance's vertex stream of the mesh, 1690 (mode 1: [inst+0xD8] + 4 * mesh+6 (007848A8 path,
   007846D4); mode 2: 007844CC's [inst+0xD0] stream; mode 0: none), then 007840D0 */
void meshes(Ncs& s, uint32_t m0, uint32_t mask, uint32_t lod, uint32_t inst, int mode)
{
    uint32_t m = mask << 1 | 1;
    for (uint32_t mesh = m0; m; m >>= 1, mesh += 0x40) {
        if (!(m & 1)) continue;
        const uint32_t r1738 = (ld32(inst + 0xD4) + (uint32_t)ld16(mesh + 4) * 0x14) & 0x7FFFFFFFu;
        s.reg[0x1738] = r1738;
        if (mode) {
            uint32_t s4;
            if (mode == 1) s4 = ld32(inst + 0xD8) + (uint32_t)ld16(mesh + 6) * 4;
            else {
                const uint32_t i4 = ld16(inst + 0xE4) == 0xFFFF ? (uint32_t)ld16(mesh + 4) * 4 : ((uint32_t)ld16(mesh + 4) - ld16(mesh + 6)) * 4;
                s4 = ld32(inst + 0xD0) + i4;
            }
            s.reg[0x1690] = (s4 & 0x80000000u) | ((s4 - r1738) & 0x1FFFFFFFu);
        }
        leaf(s, mesh, lod, inst);
    }
}

struct RecView {
    uint32_t flags, m0, lod, inst, matid, mat2id, sel, k, mask, lm;
    RecView(uint32_t rec, uint32_t pool)
    {
        const uint32_t mw = ld32(rec + 4), w0c = ld32(rec + 0xC);
        flags = ld16(rec + 2) >> 12;
        m0 = mw & ~0xFu; lod = mw & 0xF;
        inst = pool + ((ld32(rec + 8) >> 8) & 0xFFFF00u);
        const uint32_t mtab = ld32(inst + 0xF0) + (uint32_t)ld8(m0 + 0xC) * 4;
        matid = ld16(mtab); mat2id = ld16(mtab + 2);
        sel = w0c & 0x1F; k = (w0c >> 2) & 7; mask = w0c >> 16;
        lm = ld16(m0 + 0xA);
    }
};

} // namespace

bool tie_main_23(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    prologue(s);
    s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
    const uint32_t pool = ld32(0x012C8D18u);
    Trk t;
    uint32_t prev_flags = ~0u;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i;
        const RecView r(rec, pool);
        if (r.flags != prev_flags) {
            if (r.flags & 8) { s.unsupported = true; return false; }   /* 00787798 */
            if (!(r.flags & 2)) { s.call(1); s.formats(ld32(0x00CF586Cu), ld32(0x00CF5868u), 0xFFFFFFFFu); }
            else { s.call(0); s.formats(ld32(0x00CF5864u), ld32(0x00CF5860u), 0xFFFFFFFFu); }
            prev_flags = r.flags;
        }
        s.reg[0x1834] = 0x901 - ld16(r.inst + 0xE6);
        instance(ctx, s, r.inst, r.m0);
        s.packet(r.k);
        c4(ctx, s, r.inst);
        cond(s, rec);
        if (r.flags & 2) {
            material(s, t, 1, r.inst, r.matid, r.mat2id, r.sel, r.lm);
            meshes(s, r.m0, r.mask, r.lod, r.inst, 1);
        } else {
            material(s, t, 0, r.inst, r.matid, r.mat2id, r.sel, r.lm);
            meshes(s, r.m0, r.mask, r.lod, r.inst, 2);
        }
    }
    return true;
}

bool tie_main_24(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    prologue(s);
    s.texture(4, 0x01353F80u + 0x30E0u);   /* 0085C3AC(0x01353F80) */
    const uint32_t pool = ld32(0x012C8D18u);
    Trk t;
    uint32_t prev_key = 0xFFFF;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i;
        const RecView r(rec, pool);
        const uint32_t key = r.mat2id != 0xFFFF;
        if (key != prev_key) {
            s.call(key ? 3 : 2);
            s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
            prev_key = key;
        }
        s.reg[0x1834] = 0x901 - ld16(r.inst + 0xE6);
        instance(ctx, s, r.inst, r.m0);
        cond(s, rec);
        s.packet(r.k);
        if (!key) {
            s.formats(ld32(0x00CF585Cu), ld32(0x00CF5858u), 0xFFFFFFFFu);
            material(s, t, 2, r.inst, r.matid, r.mat2id, r.sel, r.lm);
            c4(ctx, s, r.inst);
            meshes(s, r.m0, r.mask, r.lod, r.inst, 0);
        } else {
            s.formats(ld32(0x00CF5864u), ld32(0x00CF5860u), 0xFFFFFFFFu);
            material(s, t, 2, r.inst, r.matid, r.mat2id, r.sel, r.lm);
            c4(ctx, s, r.inst);   /* 007846D4 */
            meshes(s, r.m0, r.mask, r.lod, r.inst, 1);
        }
    }
    return true;
}

} // namespace r3nv
