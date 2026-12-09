/* R3 NCS harness: the bucket-0x19 RT pass (project\r3_native_rt.cpp, NATIVE_RE §16e), frames 340-349, and bucket 0x1A
 * (00779E00, NATIVE_RE §16f), frames 350-359. Included by
 * ncs_harness.cpp after ncs_harness_moby.inc (it reuses mb_common / mb_mesh / mb_inst / mb_run); main() calls
 * rt_frames(fresh, ok), rt1a_frames(fresh, ok) and rt1c_frames(fresh, ok) (bucket 0x1C 0077AED0, frames 360-369). 00BAE198 (OPD 0x00EF7BA8) -> 00778978(view 0x012C80A0, records, n). */
enum : uint32_t { RT_E = 0x20D00000, RT_S = 0x20D80000, RT_VIEW = 0x012C80A0 };

/* RT entry k: +0..0x3F the 4x4 (c[8..11] transposed), +0xBC the polygon-offset scale, +0xF0 / +0xF2 u16 size,
   +0x124 the surface (00B7DA10 reads +4..+0x50) */
static uint32_t rt_entry(uint32_t k, uint32_t w, uint32_t h, float po, uint32_t aa = 0)
{
    const uint32_t e = RT_E + k * 0x400;
    for (uint32_t j = 0; j < 16; j++) W32(e + 4 * j, fbits(0.25f * j * (k + 1) - 2.0f + k));
    W32(e + 0xBC, fbits(po));
    W16(e + 0xF0, w); W16(e + 0xF2, h);
    for (uint32_t j = 0; j < 0x15; j++) W32(e + 0x124 + 4 * j, 0x0A000000u + (k << 16) + j * 0x111);
    W32(e + 0x124 + 0xC, 0x00000121u | (aa << 12) | (k << 20));
    return e;
}

/* object slot k: +0 object, +4 instance, +8 RT entry, +0xC view */
static uint32_t rt_slot(uint32_t k, uint32_t inst, uint32_t entry)
{
    const uint32_t s = RT_S + k * 0x10;
    W32(s, MB_W + k * 0x40); W32(s + 4, inst); W32(s + 8, entry); W32(s + 0xC, CFG2);
    return s;
}

struct RtRec { uint32_t mesh, slot; };

static void rt_recs(const std::vector<RtRec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 3); W16(r + 2, 0x19);
        W32(r + 4, v[i].mesh);
        W32(r + 8, v[i].slot);
        W32(r + 0xC, 0);
    }
}

/* the 0x19 tables on top of mb_common(): FPs [0x00FCABA0] (alpha) / [0x00FCAA74], VPs [0x00FE8400 + 4 (0x9A / 0x9E +
   mesh+0xD)], the view's polygon-offset ranges and alpha ref, material +0x21 (0: no alpha test) */
static void rt_setup(bool ring)
{
    W32(0x00FCABA0, fpobj(30, ring ? 12 : 0)); W32(0x00FCAA74, fpobj(31, 0));
    static const uint32_t ids_r[3] = {12, 13, 40}, ids_q[2] = {50, 51};
    for (uint32_t i = 0; i < 8; i++) W32(0x00FE8400 + 4 * (0x9A + i), vpobj(14 + i % 4, 3 + i % 4, i & 1 ? 3 : 2, i & 1 ? ids_r : ids_q));
    W32(RT_VIEW + 0x91C, fbits(1.0f)); W32(RT_VIEW + 0x920, fbits(4.5f));
    W32(RT_VIEW + 0x924, fbits(0.125f)); W32(RT_VIEW + 0x928, fbits(3.3f));
    W32(RT_VIEW + 0x92C, 0x7F);
    for (uint32_t m = 0; m < 10; m++) W8(MATS + m * 0x80 + 0x21, m % 3 == 1 ? 0 : 0x40 + m);
    /* format tables with arrays 0-3 (so the masks 3 >> a / 0xF >> a differ) */
    W32(0x00CF5884, VATAB + 0x500); W32(0x00CF5880, 5); W32(0x00CF588C, VATAB + 0x540); W32(0x00CF5888, 5);
    for (uint32_t j = 0; j < 5; j++) {
        W8(VATAB + 0x500 + 4 * j, j == 4 ? 6 : j); W8(VATAB + 0x501 + 4 * j, 1 + j); W8(VATAB + 0x502 + 4 * j, 2 + j % 3); W8(VATAB + 0x503 + 4 * j, 0x0C + 4 * j);
        W8(VATAB + 0x540 + 4 * j, 3 - (j & 3) + (j == 4 ? 4 : 0)); W8(VATAB + 0x541 + 4 * j, 2 + j); W8(VATAB + 0x542 + 4 * j, 1 + j % 4); W8(VATAB + 0x543 + 4 * j, 0x14 + 2 * j);
    }
}

/* mesh k with LOD count lc (+0xF) */
static uint32_t rt_mesh(uint32_t k, uint32_t mat, uint32_t nb, bool list, uint32_t md, uint32_t slot, uint32_t cnt0, uint32_t lc)
{
    const uint32_t m = mb_mesh(k, mat, nb, list, md, slot, cnt0);
    W8(m + 0xF, lc);
    return m;
}

void func_00BAE198(ppu_context* ctx);

template <class Fresh> static void rt_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_RT = 0x00EF7BA8 };
    uint32_t k = 340;
    /* 340: two entries (surface / viewport / scissor / clear / c[8..11] / polygon offset), back to the first one;
       alpha (mat +0x21 != 0: FP 0x00FCABA0, 0304 = 1, unit 0 per material) and opaque materials (0x00FCAA74), format
       tables by mesh +0xD (VP base + mesh +0xD), location bit changes, cached / uncached / CPU-skinned segments, LODs */
    {
        Opt o; o.ring_fp = false; fresh(o); mb_common(); rt_setup(false);
        const uint32_t MA = rt_mesh(0, 0, 0, false, 0, 1, 0x24, 1), MB = rt_mesh(1, 1, 3, true, 1, 2, 0x60, 2),
                       MC = rt_mesh(2, 2, 0, false, 0, 3, 0x30, 3), MD = rt_mesh(3, 3, 5, true, 1, 1, 0x100, 1),
                       ME = rt_mesh(4, 4, 0, false, 0, 2, 0x48, 4);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        const uint32_t EA = rt_entry(0, 1024, 1024, 37.5f), EB = rt_entry(1, 512, 256, 100.0f, 2);
        const uint32_t SA = rt_slot(0, IA, EA), SB = rt_slot(1, IB, EA), SC = rt_slot(2, IC, EB), SD = rt_slot(3, IA, EB);
        rt_recs({{MA, SA}, {MA, SA}, {MB, SB}, {MC, SA}, {MD, SC}, {ME, SD}, {MA, SC}, {MC, SB}, {MB, SA}, {MD, SA}});
        ok &= mb_run(k++, 0x19, 10, OPD_RT, func_00BAE198);
    }
    /* 341: a first record with no entry (no setup), a negative polygon-offset scale (fsel -> 0), unit 0 already the
       material's texture, odd sizes, ring FPs (08E4 unpredicted), opaque <-> alpha toggles with the same mesh +0xD */
    {
        Opt o; fresh(o); mb_common(); rt_setup(true);
        const uint32_t MA = rt_mesh(0, 1, 0, false, 0, 1, 0x24, 1), MB = rt_mesh(1, 0, 0, false, 0, 2, 0x30, 1),
                       MC = rt_mesh(2, 4, 2, true, 1, 3, 0x50, 2);
        W32(GCTX + 0x1C, R32(MATS + 0 * 0x80));
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, true);
        const uint32_t EA = rt_entry(0, 333, 777, -5.0f, 1), EB = rt_entry(1, 2048, 64, 0.0f);
        const uint32_t S0 = rt_slot(0, IA, 0), SA = rt_slot(1, IA, EA), SB = rt_slot(2, IB, EB);
        rt_recs({{MA, S0}, {MB, S0}, {MB, SA}, {MA, SA}, {MB, SB}, {MC, SB}, {MA, SB}, {MC, SA}});
        ok &= mb_run(k++, 0x19, 8, OPD_RT, func_00BAE198);
    }
    /* 342: no records: prologue only */
    {
        Opt o; fresh(o); mb_common(); rt_setup(false);
        rt_recs({});
        ok &= mb_run(k++, 0x19, 0, OPD_RT, func_00BAE198);
    }
    /* 343: FIFO room under 0x8000 at the start: the loop stops before the first record (restore only) */
    {
        Opt o; fresh(o); mb_common(); rt_setup(false);
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t MA = rt_mesh(0, 0, 0, false, 0, 1, 0x24, 1);
        const uint32_t SA = rt_slot(0, mb_inst(0, true, false), rt_entry(0, 64, 64, 1.0f));
        rt_recs({{MA, SA}, {MA, SA}});
        ok &= mb_run(k++, 0x19, 2, OPD_RT, func_00BAE198);
    }
    /* 344: room just above 0x8000: undecided -> unsupported */
    {
        Opt o; fresh(o); mb_common(); rt_setup(false);
        W32(0x012D70A4, FIFO + 0x8800);
        const uint32_t MA = rt_mesh(0, 0, 0, false, 0, 1, 0x24, 1);
        const uint32_t SA = rt_slot(0, mb_inst(0, true, false), rt_entry(0, 64, 64, 1.0f));
        rt_recs({{MA, SA}, {MA, SA}, {MA, SA}});
        ok &= mb_run(k++, 0x19, 3, OPD_RT, func_00BAE198);
    }
    /* 345: a mesh with LOD byte 0 at the second record: unsupported */
    {
        Opt o; fresh(o); mb_common(); rt_setup(false);
        const uint32_t MA = rt_mesh(0, 0, 0, false, 0, 1, 0x24, 1), MB = rt_mesh(1, 2, 0, false, 0, 2, 0x24, 0);
        const uint32_t SA = rt_slot(0, mb_inst(0, true, false), rt_entry(0, 64, 64, 1.0f));
        rt_recs({{MA, SA}, {MB, SA}});
        ok &= mb_run(k++, 0x19, 2, OPD_RT, func_00BAE198);
    }
    /* 346: three entries alternating every record (each change re-sends the whole block), a scale past the clamp
       (t = 1), only opaque materials (no unit 0), one instance */
    {
        Opt o; o.ring_fp = false; fresh(o); mb_common(); rt_setup(false);
        const uint32_t MA = rt_mesh(0, 1, 0, false, 1, 1, 0x24, 2), MB = rt_mesh(1, 4, 0, false, 0, 2, 0x31, 1);
        const uint32_t IA = mb_inst(0, true, true);
        const uint32_t EA = rt_entry(0, 128, 128, 500.0f), EB = rt_entry(1, 256, 512, 200.0f, 3), EC = rt_entry(2, 96, 4000, 0.5f);
        const uint32_t SA = rt_slot(0, IA, EA), SB = rt_slot(1, IA, EB), SC = rt_slot(2, IA, EC);
        rt_recs({{MA, SA}, {MB, SB}, {MA, SC}, {MB, SA}, {MA, SB}, {MB, SC}});
        ok &= mb_run(k++, 0x19, 6, OPD_RT, func_00BAE198);
    }
}

/* ---- bucket 0x1A: 00BAE1C8 (OPD 0x00EF7BB0) -> 00779E00(view 0x012C80A0, records, n), frames 350-359 */
enum : uint32_t { RT1A_E = 0x20DA0000, RT1A_S = 0x20DB0000 };

struct Rt1aOpt { bool aa = true, v938 = true, v93c = false, v93d = false, ring = false; uint32_t thr = 5000, sel = 0, icnt = 36;
                 uint32_t x = 16, y = 8, w = 1264, h = 697; float fx = 1.2f, fy = 0.9f, k = 0.25f; };

/* S (the record's +8's +0x10): x / y / w / h, fov angles, z, k; the gate, the surface 0x012B2754, MSAA bits, the
   view's flags, the FPs [0x00FCAA40 + 4 * (0x6A..0x6C / 0x6E)], the VPs [0x00FE8800] / [0x00FE843C], formats
   [0x00CF582C] / [0x00CF5828], the units-0 descriptors, the stencil index buffer */
static void rt1a_setup(const Rt1aOpt& o)
{
    W32(0x012B1FDC, 2); W32(0x012B1FE0, 0);
    const uint32_t S = RT1A_S + 0x100, P = RT1A_S;
    W32(P + 0x10, S);
    W32(S + 0x10, fbits(o.fx)); W32(S + 0x14, fbits(o.fy));
    W32(S + 0x20, o.x); W32(S + 0x24, o.y); W32(S + 0x30, o.w); W32(S + 0x34, o.h);
    W32(S + 0x48, fbits(0.0625f)); W32(S + 0x160, fbits(o.k));
    for (uint32_t j = 0; j < 0x15; j++) W32(0x012B2754 + 4 * j, 0x0B000000u + j * 0x313);
    W32(0x012B2754 + 0xC, 0x00000121u | (o.aa ? 2u << 12 : 0u));
    W32(0x012B25BC, o.aa ? 0x4000u : 0x0121u);
    W32(RT_VIEW + 0x930, o.thr); W32(RT_VIEW + 0x938, o.v938 ? 1 : 0);
    W8(RT_VIEW + 0x93C, o.v93c ? 1 : 0); W8(RT_VIEW + 0x93D, o.v93d ? 1 : 0);
    for (uint32_t j = 0; j < 0x40; j++) W32(RT_VIEW + 0xA0 + 4 * j, fbits(0.5f * j - 3.0f));
    W32(0x00FCABE8, fpobj(40, o.ring ? 14 : 0)); W32(0x00FCABEC, fpobj(41, 0)); W32(0x00FCABF0, fpobj(42, o.ring ? 12 : 0));
    W32(0x00FCABF8, fpobj(43, 0));
    static const uint32_t ids_c[2] = {30, 31}, ids_d[3] = {4, 9, 60};
    W32(0x00FE8800, vpobj(24, 5, 2, ids_c)); W32(0x00FE843C, vpobj(25, 3, 3, ids_d));
    W32(0x00CF582C, VATAB + 0x600); W32(0x00CF5828, 3);
    for (uint32_t j = 0; j < 3; j++) { W8(VATAB + 0x600 + 4 * j, j * 2); W8(VATAB + 0x601 + 4 * j, 2 + j); W8(VATAB + 0x602 + 4 * j, 3); W8(VATAB + 0x603 + 4 * j, 0x0C); }
    for (uint32_t w = 0; w < 8; w++) { W32(0x012B2954 + 4 * w, 0x55550000u + w); W32(0x012B2974 + 4 * w, 0x66660000u + w); }
    W32(0x012B34AC, 0x80000000u | 0x00345000u); W32(0x012B34A4, o.icnt);
    W32(0x012B5210, o.sel);
}

/* entry k: the rectangle x / y / w / h (u16 +0xE0..+0xE6), the scissor restore +0xE8..+0xEE, t +0xF4, FP byte +0xF7,
   +0xF8 float, +0x100 1680, +0x104 unit 5, +0x40 7 rows */
static uint32_t rt1a_e(uint32_t k, uint32_t x, uint32_t y, uint32_t w, uint32_t h, bool same, uint32_t t, uint32_t f7, float f8)
{
    const uint32_t e = RT1A_E + k * 0x200;
    W16(e + 0xE0, x); W16(e + 0xE2, y); W16(e + 0xE4, w); W16(e + 0xE6, h);
    W16(e + 0xE8, 3 + k); W16(e + 0xEA, 7 + k); W16(e + 0xEC, same ? w : 800 + k); W16(e + 0xEE, same ? h : 600 - k);
    W16(e + 0xF4, t); W8(e + 0xF7, f7); W32(e + 0xF8, fbits(f8));
    W32(e + 0x100, 0x00050000u + k * 0x40);
    for (uint32_t w2 = 0; w2 < 8; w2++) W32(e + 0x104 + 4 * w2, 0x77000000u + (k << 8) + w2);
    for (uint32_t w2 = 0; w2 < 28; w2++) W32(e + 0x40 + 4 * w2, fbits(0.125f * w2 + k));
    return e;
}

static void rt1a_recs(const std::vector<uint32_t>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 3); W16(r + 2, 0x1A);
        W32(r + 4, v[i]); W32(r + 8, RT1A_S); W32(r + 0xC, 0);
    }
    if (v.empty()) W32(RECS + 8, RT1A_S);
}

void func_00BAE1C8(ppu_context* ctx);

template <class Fresh> static void rt1a_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_1A = 0x00EF7BB0 };
    uint32_t k = 350;
    /* 350: MSAA, the stencil path for big rectangles (area > [view+0x930]) and the small ones (0328 / 0348 = 0), same
       and different scissor sizes, the 033C order by +0xF8 vs 0.001, 0x93C (1FD8 / 1D6C / 1D70), FP 0x6A / 0x6C by
       +0xF7, t changes and repeats, quads from an offset origin */
    {
        Opt o; fresh(o); mb_common();
        Rt1aOpt r; r.v93c = true; rt1a_setup(r);
        const uint32_t E0 = rt1a_e(0, 100, 50, 200, 100, false, 1, 0, 0.5f), E1 = rt1a_e(1, 20, 30, 10, 20, false, 1, 1, 0.5f),
                       E2 = rt1a_e(2, 300, 200, 640, 360, true, 2, 0, 0.5f), E3 = rt1a_e(3, 17, 9, 101, 77, false, 2, 1, 0.0001f),
                       E4 = rt1a_e(4, 1000, 600, 255, 90, false, 3, 0, -1.0f);
        rt1a_recs({E0, E1, E2, E3, E4, E1, E0});
        ok &= mb_run(k++, 0x1A, 7, OPD_1A, func_00BAE1C8);
    }
    /* 351: no MSAA (unit 0 0x012B2954, no stencil), [view+0x938] == 0 (0380 = 1), [0x012B5210] (FP 0x6B), ring FPs,
       origin 0, rectangles left of / above the origin (the u16 wrap), other fov / k */
    {
        Opt o; fresh(o); mb_common();
        Rt1aOpt r; r.aa = false; r.v938 = false; r.sel = 1; r.ring = true; r.x = 0; r.y = 0; r.w = 1280; r.h = 720;
        r.fx = 2.0f; r.fy = 0.3f; r.k = -1.5f; rt1a_setup(r);
        const uint32_t E0 = rt1a_e(0, 0, 0, 1280, 720, true, 0, 1, 0.5f), E1 = rt1a_e(1, 5, 3, 40, 40, false, 4, 0, 0.5f);
        rt1a_recs({E0, E1, E0});
        ok &= mb_run(k++, 0x1A, 3, OPD_1A, func_00BAE1C8);
    }
    /* 352: MSAA and [view+0x938] with 0x93D (the 033C order fixed), index counts 0 (256), ring FPs (0x6A / 0x6C),
       rectangles left of the origin (x - Sx < 0) */
    {
        Opt o; fresh(o); mb_common();
        Rt1aOpt r; r.v93d = true; r.icnt = 0; r.ring = true; r.thr = 100; r.x = 64; r.y = 32; rt1a_setup(r);
        const uint32_t E0 = rt1a_e(0, 10, 5, 300, 200, false, 7, 0, 1.0f), E1 = rt1a_e(1, 70, 40, 12, 9, false, 7, 1, 1.0f),
                       E2 = rt1a_e(2, 0, 0, 30, 40, false, 8, 1, 0.5f);
        rt1a_recs({E0, E1, E2, E1});
        ok &= mb_run(k++, 0x1A, 4, OPD_1A, func_00BAE1C8);
    }
    /* 353: index count 300 (the 1824 count wraps to 44), MSAA, threshold 0 (all rectangles stencilled) */
    {
        Opt o; fresh(o); mb_common();
        Rt1aOpt r; r.icnt = 300; r.thr = 0; rt1a_setup(r);
        const uint32_t E0 = rt1a_e(0, 100, 50, 2, 3, false, 1, 0, 0.5f), E1 = rt1a_e(1, 120, 70, 2, 3, true, 1, 0, 0.5f);
        rt1a_recs({E0, E1, E0});
        ok &= mb_run(k++, 0x1A, 3, OPD_1A, func_00BAE1C8);
    }
    /* 354: no records: prologue only */
    {
        Opt o; fresh(o); mb_common();
        Rt1aOpt r; rt1a_setup(r);
        rt1a_recs({});
        ok &= mb_run(k++, 0x1A, 0, OPD_1A, func_00BAE1C8);
    }
    /* 355 / 356: the gate closed ([0x012B1FDC] & 2 == 0; [0x012B1FE0] & 0x100): no words */
    for (uint32_t g = 0; g < 2; g++) {
        Opt o; fresh(o); mb_common();
        Rt1aOpt r; rt1a_setup(r);
        if (g == 0) W32(0x012B1FDC, 1); else W32(0x012B1FE0, 0x100);
        const uint32_t E0 = rt1a_e(0, 100, 50, 200, 100, false, 1, 0, 0.5f);
        rt1a_recs({E0, E0});
        ok &= mb_run(k++, 0x1A, 2, OPD_1A, func_00BAE1C8);
    }
    /* 357: no MSAA with [view+0x938] set and threshold 0: "[view+0x938] && MSAA" is false, so neither the stencil nor
       the 0328 / 0348 = 0 branch is taken (the area alone would stencil every rectangle) */
    {
        Opt o; fresh(o); mb_common();
        Rt1aOpt r; r.aa = false; r.thr = 0; rt1a_setup(r);
        const uint32_t E0 = rt1a_e(0, 100, 50, 200, 100, false, 1, 0, 0.5f), E1 = rt1a_e(1, 300, 200, 64, 32, true, 2, 1, 0.5f);
        rt1a_recs({E0, E1, E0});
        ok &= mb_run(k++, 0x1A, 3, OPD_1A, func_00BAE1C8);
    }
}

/* ---- bucket 0x1C: OPD 0x00EF7BA0 -> 0077AED0(records, n), the RT copy quad (NATIVE_RE §16g), frames 360-369 */
enum : uint32_t { RT1C_S = 0x20DC0000, RT1C_T = 0x20DC1000 };

struct Rt1cOpt { uint32_t x = 16, y = 8, w = 1264, h = 697, z = 0x3D800000u, aa = 2, vamask = 0x0003; bool tex_cached = false, vp_cached = false, ring = false; };

/* S (the record's +8's +0x10) x / y / w / h / z; the surface view+0x940 (+4..+0x50) and 0x012B25B0; the unit-0
   descriptor [view+0x9C8] and the context's cache; FP [0x00FCABF4]; VP [0x00FE8800] */
static void rt1c_setup(const Rt1cOpt& o)
{
    const uint32_t S = RT1C_S + 0x100, P = RT1C_S;
    W32(P + 0x10, S);
    W32(S + 0x20, o.x); W32(S + 0x24, o.y); W32(S + 0x30, o.w); W32(S + 0x34, o.h); W32(S + 0x48, o.z);
    for (uint32_t j = 0; j < 0x15; j++) W32(RT_VIEW + 0x940 + 4 * j, 0x0C000000u + j * 0x515);
    W32(RT_VIEW + 0x940 + 0xC, 0x00000121u | (o.aa << 12));
    for (uint32_t j = 0; j < 0x15; j++) W32(0x012B25B0 + 4 * j, 0x0D000000u + j * 0x101);
    for (uint32_t w = 0; w < 8; w++) W32(RT1C_T + 4 * w, 0x44440000u + w * 0x11);
    W32(RT_VIEW + 0x9C8, RT1C_T);
    W32(GCTX + 0x1C, o.tex_cached ? RT1C_T : 0);
    W32(0x00FCABF4, fpobj(44, o.ring ? 10 : 0));
    static const uint32_t ids_c[2] = {30, 31};
    W32(0x00FE8800, vpobj(24, 5, 2, ids_c));
    if (o.vp_cached) W32(GCTX + 0x60, R32(0x00FE8800));
    W16(GCTX + 0x18, o.vamask);
    W32(RECS + 8, RT1C_S);
}

void func_0077AED0(ppu_context* ctx);

template <class Fresh> static void rt1c_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_1C = 0x00EF7BA0 };
    uint32_t k = 360;
    /* 360: MSAA surface, offset origin, a new unit-0 descriptor, the VP and FP loaded */
    { Opt o; fresh(o); mb_common(); Rt1cOpt r; rt1c_setup(r); ok &= mb_run(k++, 0x1C, 1, OPD_1C, func_0077AED0); }
    /* 361: no MSAA, origin 0 with a 25-bit x (vcfux rounding) and w > 0xFFFF, the descriptor and VP cached, arrays 0 / 2 /
       4-7 on before (the formats' disables) */
    {
        Opt o; fresh(o); mb_common();
        Rt1cOpt r; r.x = 0x1000001; r.y = 0; r.w = 0x12345; r.h = 720; r.aa = 0; r.tex_cached = true; r.vp_cached = true; r.vamask = 0x00F5;
        rt1c_setup(r); ok &= mb_run(k++, 0x1C, 1, OPD_1C, func_0077AED0);
    }
    /* 362: a ring FP (08E4 unpredicted), z = -0, an empty rectangle, n = 0 (unused) */
    {
        Opt o; fresh(o); mb_common();
        Rt1cOpt r; r.x = 640; r.y = 352; r.w = 0; r.h = 0; r.z = 0x80000000u; r.ring = true; r.aa = 4;
        rt1c_setup(r); ok &= mb_run(k++, 0x1C, 0, OPD_1C, func_0077AED0);
    }
}

/* ---- bucket 0x12: OPD 0x00EF7B90 -> 00774700(records, n), the RT downsample / edge fill (NATIVE_RE §16h), frames 370-389 */
enum : uint32_t { RT12_S = 0x20DD0000, RT12_SF = 0x20DD1000, RT12_G = 0x012C5DB0, RT12_P = 0x012B2160 };

struct Rt12Opt { uint32_t x = 16, y = 8, w = 1264, h = 697, z = 0x3D800000u, aa = 2, g4 = 0, g38 = 1, g8 = 3, io = 0;
                 uint32_t pbase = 0x30000000, psize = 0x01000000, pcur = 0x1234, pres = 0x40;
                 float fx = 1.2f, fy = 0.9f; bool u0_cached = false, u2_cached = false, vp_cached = false, ring = false; };

/* S (x / y / w / h / z, fov +0x10 / +0x14, +0 / +4 near / far, +0x100 / +0x180 matrices); G (0x012C5DB0: +4 the
   downsample flag, +8 the FP index, +0xC..+0x34 FP constants, +0x38 the blur flag, +0x170 / +0x174 the surfaces with
   their unit descriptors at +0x54); the pool P; the units 0x012B2934 / 0x012B2854 / 0x012C5D90; the surface
   0x012B25B0 and its MSAA bits; FPs [0x00FCAA74], [0x00FCAA40 + 4 ([G+8] + 0x5D)], [0x00FCABDC] / [0x00FCABE0]; VP
   [0x00FE8800] */
static void rt12_setup(const Rt12Opt& o)
{
    const uint32_t S = RT12_S + 0x100, Q = RT12_S, G = RT12_G;
    W32(Q + 0x10, S);
    W32(S + 0, fbits(0.5f)); W32(S + 4, fbits(3000.0f));
    W32(S + 0x10, fbits(o.fx)); W32(S + 0x14, fbits(o.fy));
    W32(S + 0x20, o.x); W32(S + 0x24, o.y); W32(S + 0x30, o.w); W32(S + 0x34, o.h); W32(S + 0x48, o.z);
    for (uint32_t j = 0; j < 16; j++) { W32(S + 0x100 + 4 * j, fbits(0.25f * j - 1.0f)); W32(S + 0x180 + 4 * j, fbits(1.5f - 0.125f * j)); }
    W32(G + 4, o.g4); W32(G + 8, o.g8);
    for (uint32_t j = 3; j < 14; j++) W32(G + 4 * j, fbits(0.1f * j + 0.05f));
    W32(G + 0x38, o.g38); W32(G + 0x40, 2);
    const uint32_t SA = RT12_SF, SB = RT12_SF + 0x100;
    for (uint32_t j = 0; j < 0x1D; j++) { W32(SA + 4 * j, 0x0E000000u + j * 0x713); W32(SB + 4 * j, 0x0F000000u + j * 0x295); }
    W32(SA + 0xC, 0x00000121u | (o.aa << 12)); W32(SB + 0xC, 0x00000129u);
    W32(SA + 0x54 + 0x14, 0xABCDEF12u); W32(SB + 0x54 + 0x14, 0x5A5A5A5Au);
    W32(G + 0x170, SA); W32(G + 0x174, SB);
    W32(RT12_P + 0, o.pbase); W32(RT12_P + 4, o.psize); W32(RT12_P + 8, o.pcur); W32(RT12_P + 0xC, o.pres);
    W32(0x012D6F50, o.io);
    for (uint32_t w = 0; w < 8; w++) {
        W32(0x012B2934 + 4 * w, 0x34340000u + w * 0x1111);
        W32(0x012B2854 + 4 * w, 0x85850000u + w * 0x10101 ^ (w == 2 ? 0x00A00000u : 0) ^ (w == 5 ? 0x0F0F0000u : 0));
        W32(0x012C5D90 + 4 * w, 0x5D5D0000u + w * 0x202);
    }
    for (uint32_t j = 0; j < 0x15; j++) W32(0x012B25B0 + 4 * j, 0x0D000000u + j * 0x101);
    W32(0x012B25BC, 0x00000121u | (o.aa << 12));
    W32(GCTX + 0x1C, o.u0_cached ? 0x012B2934u : 0); W32(GCTX + 0x24, o.u2_cached ? 0x012C5D90u : 0);
    W32(0x00FCAA74, fpobj(45, 0));
    W32(0x00FCAA40 + 4 * (o.g8 + 0x5D), fpobj(46, o.ring ? 9 : 0));
    W32(0x00FCABDC, fpobj(47, 0)); W32(0x00FCABE0, fpobj(48, o.ring ? 11 : 0));
    static const uint32_t ids_c[2] = {30, 31};
    W32(0x00FE8800, vpobj(24, 5, 2, ids_c));
    if (o.vp_cached) W32(GCTX + 0x60, R32(0x00FE8800));
    W32(RECS + 8, Q);
}

void func_00774700(ppu_context* ctx);

template <class Fresh> static void rt12_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_12 = 0x00EF7B90 };
    uint32_t k = 370;
    auto run = [&](const Rt12Opt& r) { Opt o; o.ring_fp = r.ring; fresh(o); mb_common(); rt12_setup(r); ok &= mb_run(k++, 0x12, 1, OPD_12, func_00774700); };
    /* 370: MSAA (c28 from the mapping), edge strips (x != 0), the blur pass ([G+0x38]), units 0 / 2 loaded */
    { Rt12Opt r; run(r); }
    /* 371: no MSAA, x = 0 (no strips), no blur, units 0 / 2 and the VP cached, another FP index */
    { Rt12Opt r; r.x = 0; r.y = 0; r.w = 1280; r.h = 720; r.aa = 0; r.g38 = 0; r.g8 = 7; r.u0_cached = true; r.u2_cached = true; r.vp_cached = true; run(r); }
    /* 372: x / h with bit 15 (sext16 in the strips), odd sizes (16-alignment, pitch), the io base, other fov */
    { Rt12Opt r; r.x = 0x18003; r.y = 5; r.w = 37; r.h = 0x9001; r.fx = 2.0f; r.fy = 0.3f; r.io = 0x00100000; r.psize = 0x40000000; r.pcur = 0x81; r.aa = 1; run(r); }
    /* 373: the pool one byte short: no words */
    { Rt12Opt r; r.w = 64; r.h = 32; r.pcur = 0x100; r.pres = 0x20; r.psize = 0x100 + 0x20 + 2048 + 2048 + 0x80 + 0x80 - 1; run(r); }
    /* 374: the pool exactly enough (blur on) for a 1 x 1 target; 007403A4's 16 x 16 (pitch 64) then has no room: EA 0
       (offset -io) */
    { Rt12Opt r; r.w = 1; r.h = 1; r.pcur = 0x100; r.pres = 0x20; r.psize = 0x100 + 0x20 + 1 + 1 + 0x80 + 0x80; r.io = 0x00200000; run(r); }
    /* 375: [P+8] + [P+0xC] past [P+4] (negative room): no words */
    { Rt12Opt r; r.pcur = 0x01000000; r.pres = 0x10; run(r); }
    /* 376: the downsample chain ([G+4]): unsupported */
    { Rt12Opt r; r.g4 = 1; run(r); }
    /* 377: ring FPs (08E4 unpredicted), a 25-bit x (vcfux rounding), w > 0xFFFF (the u16 quad corner), z = -0, MSAA
       bits 0x8 only (the & 0xF test) */
    { Rt12Opt r; r.aa = 8; r.ring = true; r.x = 0x1000001; r.w = 0x10101; r.h = 3; r.z = 0x80000000u; run(r); }
    /* 378: w / h = 0 (log2 of 0, 1 / 0 in the mapping), the blur pass */
    { Rt12Opt r; r.w = 0; r.h = 0; r.x = 7; r.g38 = 1; run(r); }
}

/* ---- bucket 0x11: OPD 0x00EF7A88 -> 00738BC0(records, n), the full-screen resolve quad (NATIVE_RE §16j), frames 390-399 */
enum : uint32_t { RT11_OBJ = 0x20DE0000 };

struct Rt11Opt { uint32_t x = 16, y = 8, w = 1264, h = 697, aa = 2, saa = 1, vamask = 0x0003, fpslots = 0, fp70slots = 0; float a = 0.5f, b = 3000.0f;
                 bool vp_cached = false, u1_cached = true; };

/* obj ([rec+4]: +0 / +4 near / far, +0x20 / 24 / 30 / 34 x / y / w / h); the surfaces 0x012B27FC / 0x012B26AC (the block
   0x012B25B0, +0xC the MSAA bits, +0x258 the surface's own); unit 1 0x012B2954; FPs [0x00FCAA40 + 0x70] (patched only)
   and [0x00FCAA40 + 0x1F8]; VP [0x00FE8420] */
static void rt11_setup(const Rt11Opt& o)
{
    const uint32_t O = RT11_OBJ;
    W32(O + 0, fbits(o.a)); W32(O + 4, fbits(o.b));
    W32(O + 0x20, o.x); W32(O + 0x24, o.y); W32(O + 0x30, o.w); W32(O + 0x34, o.h);
    for (uint32_t j = 0; j < 0xB0; j++) W32(0x012B25B0 + 4 * j, 0x0B000000u + j * 0x10203);
    W32(0x012B25BC, 0x00000121u | (o.aa << 12));
    W32(0x012B2808, 0x00000129u | (o.saa << 12));
    for (uint32_t w = 0; w < 8; w++) W32(0x012B2954 + 4 * w, 0x29540000u + w * 0x3031);
    W32(GCTX + 0x20, o.u1_cached ? 0x012B2954u : 0);
    W32(0x00FCAA40 + 0x70, fpobj(49, o.fp70slots));
    W32(0x00FCAA40 + 0x1F8, fpobj(50, o.fpslots));
    static const uint32_t ids_c[2] = {33, 34};
    W32(0x00FE8420, vpobj(25, 6, 2, ids_c));
    if (o.vp_cached) W32(GCTX + 0x60, R32(0x00FE8420));
    W16(GCTX + 0x18, o.vamask);
    W32(RECS + 4, O);
}

void func_00738BC0(ppu_context* ctx);

template <class Fresh> static void rt11_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_11 = 0x00EF7A88 };
    uint32_t k = 390;
    auto run = [&](const Rt11Opt& r, uint32_t gate = 0) { Opt o; o.ring_fp = r.fpslots != 0; fresh(o); mb_common(gate); rt11_setup(r); ok &= mb_run(k++, 0x11, 1, OPD_11, func_00738BC0); };
    /* 390: MSAA (x / w doubled, the +-0.5 offsets), unit 1 "cached" (still written), the VP loaded */
    { Rt11Opt r; run(r); }
    /* 391: no MSAA (the surface's own bits set), a 25-bit x (vcfux rounding), w > 0xFFFF, the VP cached, arrays 0 / 2 / 4-7 */
    { Rt11Opt r; r.aa = 0; r.saa = 4; r.x = 0x1000001; r.y = 0; r.w = 0x12345; r.h = 720; r.vp_cached = true; r.vamask = 0x00F5; r.u1_cached = false; run(r); }
    /* 392: the gate [0x012B1F60] closed: no words */
    { Rt11Opt r; run(r, 1); }
    /* 393: ring FPs with patch slots (> 5: the slot-6 constant patch of both), MSAA bits 0x8 only, odd sizes */
    { Rt11Opt r; r.aa = 8; r.saa = 0; r.fpslots = 7; r.fp70slots = 9; r.x = 3; r.y = 5; r.w = 37; r.h = 0x9001; run(r); }
    /* 394: no MSAA, w + x and h + y wrap in u32 (the X2 / Y1 vadduwm) while X(x1) adds in float */
    { Rt11Opt r; r.aa = 0; r.x = 0xFFFFFF00u; r.w = 0x180; r.y = 0xFFFFFFF0u; r.h = 0x20; r.fp70slots = 6; run(r); }
    /* 395: MSAA, x << 1 and w << 1 wrap, x' + w' wraps, a 0 x 0 rectangle at y = 0 */
    { Rt11Opt r; r.aa = 1; r.x = 0x80000005u; r.w = 0x7FFFFFF0u; r.y = 0; r.h = 0; r.a = 0.0f; r.b = 0.0f; run(r); }
}
