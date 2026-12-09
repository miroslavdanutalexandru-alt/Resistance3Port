/* R3 NCS harness: the bucket-0x19 RT pass (project\r3_native_rt.cpp, NATIVE_RE §16e), frames 340-359. Included by
 * ncs_harness.cpp after ncs_harness_moby.inc (it reuses mb_common / mb_mesh / mb_inst / mb_run); main() calls
 * rt_frames(fresh, ok). 00BAE198 (OPD 0x00EF7BA8) -> 00778978(view 0x012C80A0, records, n). */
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
