/*
 * R3_NATIVE: the tie pre-pass family, buckets 2 / 4 / 0xD: callback 007867A0 (OPD 0x00EF7BC0), run through the bucket
 * dispatcher's kind-1 override (NATIVE_RE §11b / §14). The R3 counterpart of R2's 0066B024 (r2_native.cpp
 * ncs_bucket2), with the R3 differences: the instance block is c[36..39] (R2 c[32..35]), c[19] comes from 00762F34
 * (the mesh's packed position scale), the material's depth / cull words are 031C / 183C, and the alpha-to-coverage
 * variant (first record's +0xC bit 0): texture unit 5 = the coverage mask texture 0x012B22C0, FP table base 0x2E7
 * (else 0x2D7), VP / vertex-format index flags | 8, AA_CONTROL (1D7C) = 0xFFFF0011 when MSAA, and the FP slot-8 fade
 * patch every record (00B9C5D0, then 00B9C3D4 re-points 08E4 at a ring copy: unpredicted).
 * RE: tmp\audit\r3\disc\d6.c + r3native\dis_7867a0.txt (007867A0), r3native\p1s.c (00B79884, 00B79CCC, 007E6AD8,
 * 00B7DDA4, 00BAE2A4, 00B9C3D4), d8.c (00BAE0E4: 3 rows), 007840D0 (the draw leaf), 00762F34 / 007BC720 (pure leaves).
 */
#include "r3_native_ncs.h"

void func_00762F34(ppu_context* ctx);   /* out[4] (r3) = the s16 x4 at r4 * 1 / [0x012B64D0] (pure leaf) */
void func_007BC720(ppu_context* ctx);   /* out[3][4] (r3) = r4 3x4 rows by r5 3x3, w kept (pure leaf) */

namespace r3nv {

namespace {

void leaf_out(ppu_context* ctx, void (*fn)(ppu_context*), uint32_t r4, uint32_t r5, uint32_t rows, uint32_t* out)
{
    const uint32_t r1 = (uint32_t)ctx->gpr[1];
    const uint32_t out_ea = (r1 - 0x800) & ~0xFu;
    ppu_context c2 = *ctx;
    c2.gpr[1] = (r1 - 0x400) & ~0xFu;
    c2.gpr[3] = out_ea;
    c2.gpr[4] = r4;
    c2.gpr[5] = r5;
    fn(&c2);
    for (uint32_t i = 0; i < rows * 4; i++) out[i] = ld32(out_ea + 4 * i);
}

/* 007840D0(mesh, lod, inst): direct (181C / 1820 = the instance's index buffer, then the 256-index chunks) or, with the
   instance's patch slot [inst+0xB4] and room in the deferred list, a reserved hole patched later */
void leaf(Ncs& s, uint32_t mesh, uint32_t lod, uint32_t inst)
{
    const uint32_t off = ld16(mesh + 0x10 + 4 * lod), cnt = ld16(mesh + 0x12 + 4 * lod);
    if (ld32(inst + 0xB4) != 0 && s.pl_cur < s.pl_end) {
        s.pl_cur += 8;
        s.reg.erase(0x181C);
        s.reg.erase(0x1820);
        s.draw(0, cnt, true);
        return;
    }
    if (!cnt) return;
    const uint32_t ib = ld32(inst + 0xDC);
    s.reg[0x181C] = ib & 0x1FFFFFFFu;
    s.reg[0x1820] = ib >> 31 | 0x10u;
    s.draw(ld32(mesh) + off, cnt, false);
}

} // namespace

bool tie_prepass(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s)
{
    if (!n) return true;
    const uint32_t cfg = ld32(0x00F1F070u), pool = ld32(0x012C8D18u);
    if (ld8(cfg + 0x1C) == 0 || ld32(pool + ((ld32(recs + 8) >> 8) & 0xFFFF00u) + 0xB0) == 0) return true;

    const bool a2c = ld32(recs + 0xC) & 1;
    const bool msaa = ((ld32(ld32(ld32(cfg + 0x10) + 0x3C) + 0xC) >> 12) & 0xF) != 0;
    const uint32_t c8 = a2c ? 8u : 0u, fpbase = a2c ? 0x2E7u : 0x2D7u;
    if (a2c) {
        s.texture(5, 0x012B22C0u);
        if (msaa) s.reg[0x1D7C] = 0xFFFF0011u;
    }
    /* prologue: 00BAE2A4 (1680-168C), state, c[20], c[17] */
    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u; s.reg[0x1688] = 0x8000000Cu; s.reg[0x168C] = 0x80000010u;
    s.reg[0x0304] = 0; s.reg[0x0A70] = 1; s.reg[0x0A74] = 1; s.reg[0x183C] = 1;
    s.reg[0x1E98] = 0x01001000u;
    s.reg[0x0310] = 1; s.reg[0x0314] = 0x80030001u; s.reg[0x0318] = 0;
    s.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);
    s.cst_ea(17, 0x00F23A78u);

    const uint32_t rep_n = ld32(0x012C8D20u), rep_base = ld32(0x012C8D24u), mat_base = ld32(0x012B6500u);
    uint32_t prev_flags = ~0u, prev_mat = ~0u, prev_031c = ~0u, prev_183c = 1, prev_e6 = 0, prev_m30 = ~0u, fpv = 0;

    for (uint32_t i = 0; i < n; i++) {
        const uint32_t rec = recs + 0x10 * i;
        const uint32_t mw = ld32(rec + 4), meshes = mw & ~0xFu, lod = mw & 0xF;
        const uint32_t inst = pool + ((ld32(rec + 8) >> 8) & 0xFFFF00u);
        const uint32_t mtab = ld32(inst + 0xF0) + (uint32_t)ld8(meshes + 0xC) * 4;
        const uint32_t matid = ld16(mtab), mat2id = ld16(mtab + 2);
        const uint32_t idx = ld32(rec + 8) & 0xFFFF;
        const uint32_t report = idx < rep_n ? rep_base + idx : 0;
        const uint32_t flags = ld16(rec + 2) >> 12, mask = ld32(rec + 0xC) >> 16;
        const uint32_t mat = mat_base + matid * 0x80;

        if (flags != prev_flags) {
            if (ld8(mat + 0x22) == 0x13) { s.unsupported = true; return false; }   /* 00764608 path: not modelled */
            s.formats(ld32(0x00CF5864u), ld32(0x00CF5860u), ld32(0x00F23A9Cu + 4 * (flags | c8)));
            s.vp(ld32(0x00FE8400u + ((flags | c8) + 0x4C) * 4));
            fpv = ld32(0x00FCAA40u + (fpbase + flags) * 4);
            s.fp(fpv);
            prev_flags = flags;
        }
        const uint32_t e6 = ld16(inst + 0xE6);
        if (e6 != prev_e6) { s.reg[0x1834] = 0x901 - e6; prev_e6 = e6; }
        if (a2c) s.fp_program(fpv);   /* 00B9C5D0 fade patch + 00B9C3D4 */
        const uint32_t m30 = ld16(meshes + 0x30);
        if (m30 != prev_m30) {
            uint32_t v[4];
            leaf_out(ctx, func_00762F34, meshes + 0x30, 0, 1, v);
            s.cst(19, v[0], v[1], v[2], v[3]);
            prev_m30 = m30;
        }
        {
            uint32_t v[12];
            leaf_out(ctx, func_007BC720, inst + 0x80, ld32(inst + 0xB0), 3, v);
            for (uint32_t j = 0; j < 3; j++) s.cst(25 + j, v[4 * j], v[4 * j + 1], v[4 * j + 2], v[4 * j + 3]);
        }
        for (uint32_t j = 0; j < 4; j++) s.cst_ea(36 + j, inst + 0x40 + 0x10 * j);
        if (matid != prev_mat) {
            const uint32_t b = ld8(mat + 0x38), w031c = (0x7Fu - (b & 0x7F)) << 24;
            if (w031c != prev_031c) { s.reg[0x031C] = w031c; prev_031c = w031c; }
            const uint32_t cf = (ld8(mat + 0x23) & 2) == 0;
            if (cf != prev_183c) { s.reg[0x183C] = cf; prev_183c = cf; }
            if (flags & 8) s.texture(0, ld32(mat));
            if (!(flags & 2)) {
                s.cst(21, ld32(mat + 0x30), ld32(mat + 0x34), 0, 0);
                s.texture(1, ld32(mat + 4));
                if (!(flags & 4)) {
                    s.texture(2, ld32(mat + 8));
                    s.texture(3, ld32(mat + 0xC));
                    s.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);
                }
            }
            prev_mat = matid;
        }
        if (report) s.clr(1);
        if (!(flags & 1)) {
            uint32_t m = mask << 1 | 1;
            for (uint32_t mesh = meshes; m; m >>= 1, mesh += 0x40) {
                if (!(m & 1)) continue;
                s.reg[0x1738] = (ld32(inst + 0xD4) + (uint32_t)ld16(mesh + 4) * 0x14) & 0x7FFFFFFFu;
                leaf(s, mesh, lod, inst);
            }
        } else {
            const uint32_t mat2 = mat_base + mat2id * 0x80;
            if (!(flags & 2)) {
                s.texture(9, ld32(mat2 + 4));
                const uint32_t ka = ld16(meshes + 0xA);
                s.texture(0xC, ka == 0xFFFF ? 0x012B2220u : ld32(0x012B65E0u) + ka * 0x20);
                if (!(flags & 4)) s.texture(0xB, ld32(mat2 + 0xC));
            }
            uint32_t m = mask << 1 | 1;
            for (uint32_t mesh = meshes; m; m >>= 1, mesh += 0x40) {
                if (!(m & 1)) continue;
                const uint32_t r1738 = (ld32(inst + 0xD4) + (uint32_t)ld16(mesh + 4) * 0x14) & 0x7FFFFFFFu;
                const uint32_t s4 = ld32(inst + 0xD8) + (uint32_t)ld16(mesh + 6) * 4;
                s.reg[0x1738] = r1738;
                s.reg[0x1690] = (s4 & 0x80000000u) | ((s4 - r1738) & 0x1FFFFFFFu);
                leaf(s, mesh, lod, inst);
            }
        }
        if (report) s.rep(((report << 4) + 0x1000u) | 0x1000000u);
    }
    return true;
}

} // namespace r3nv
