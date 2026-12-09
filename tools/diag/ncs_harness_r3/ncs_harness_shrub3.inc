/* R3 NCS harness: shrub buckets 0x38 (007953B8) / 0x39 (00797A50) (NATIVE_RE §16, project\r3_native_shrub2.cpp),
 * frames 330-339. Included by ncs_harness.cpp after ncs_harness_shrubmain.inc (sm_common / sm_inst / sm_run, the
 * prebuilt blocks 4 / 5 / 6) and ncs_harness_shrub.inc (sh2_cam). The material helpers run with r7 = 1: FP index
 * + 0x20, 007913F8 re-programs 08E4 when the FP is not re-bound. */
void func_007953B8(ppu_context* ctx);
void func_00797A50(ppu_context* ctx);

/* records: +2 flags << 12 (0x38: bit 2 picks 007916F0 / block 4), +4 the instance, +8 alpha << 8 | sel (packet =
   (sel >> 2) & 0x3F) */
struct Sh3Rec { uint32_t f, inst, a, sel; };
static void sh3_recs(const std::vector<Sh3Rec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 0x38); W16(r + 2, v[i].f << 12 | 0x456);
        W32(r + 4, v[i].inst);
        W32(r + 8, (uint32_t)i << 16 | v[i].a << 8 | v[i].sel);
        W32(r + 0xC, 0x12345670u);
    }
}

template <class Fresh, class Setup> static void shrub3_frames(Fresh fresh, Setup main_setup, bool& ok)
{
    enum : uint32_t { OPD38 = 0x00EF7C38, OPD39 = 0x00EF7C58 };
    uint32_t k = 330;
    /* 330: 0x38: flag bit 2 changes and repeats (formats + block 4 / 5), 007916F0 / 00791D40 (c[4] every record,
       c[21], units 0-3 / c[22] / 183C on a material change, units 4 / 0xE for 16F0, sel & 6 unit 7 / 1AEC), the same
       material with another sel (FP change only), material and FP both repeated (08E4 by 007913F8), alpha bytes,
       packets, a count-0 instance, 600 / 0x201 indices, fixed FPs */
    {
        Opt o; fresh(o); main_setup(false); sm_common(); sh2_cam(4096.0f);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 1, 0xFFFF, 3, 0x100, true, true, true),
                       C = sm_inst(2, 2, 6, 0x11, 600, false, true), Z = sm_inst(3, 3, 0xFFFF, 0xFF, 0, true, false),
                       D = sm_inst(4, 3, 7, 0xFF, 0x201, true, false, true);
        sh3_recs({{0, A, 0, 0x02}, {0, A, 0, 0x02}, {2, A, 5, 0x06}, {2, B, 5, 0x0D}, {2, B, 0x80, 0x0D}, {0, C, 0, 0x11},
                  {4, C, 0, 0x10}, {6, Z, 0xFF, 0x04}, {2, D, 1, 0x1E}, {0, D, 0, 0x29}, {2, A, 0, 0x3F}});
        ok &= sm_run(k++, 0x38, 11, OPD38, func_007953B8);
    }
    /* 331: 0x38 with ring FPs (08E4 unpredicted), the gate closed (unit 6 the default), many eps doublings */
    {
        Opt o; o.gate = false; fresh(o); main_setup(true); sm_common(); sh2_cam(1.0e10f);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 0, 5, 2, 0x30, true, false),
                       C = sm_inst(2, 5, 0xFFFF, 0xFF, 0x50, false, true);
        sh3_recs({{0, A, 0, 0x02}, {0, A, 0, 0x03}, {2, B, 9, 0x03}, {2, B, 9, 0x03}, {2, C, 0, 0x0B}, {0, A, 0x40, 0x19}});
        ok &= sm_run(k++, 0x38, 6, OPD38, func_007953B8);
    }
    /* 332: 0x38, FIFO room under 0x8000 at the start: prologue only */
    {
        Opt o; fresh(o); main_setup(false); sm_common(); sh2_cam(2.0f);
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false);
        sh3_recs({{0, A, 3, 0x02}, {2, A, 0, 0x02}});
        ok &= sm_run(k++, 0x38, 2, OPD38, func_007953B8);
    }
    /* 333: 0x38, room just above 0x8000: may stop inside the run: unsupported */
    {
        Opt o; fresh(o); main_setup(false); sm_common(); sh2_cam(2.0f);
        W32(0x012D70A4, FIFO + 0x8400);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false);
        sh3_recs({{0, A, 3, 0x02}, {2, A, 0, 0x02}, {0, A, 9, 0x02}});
        ok &= sm_run(k++, 0x38, 3, OPD38, func_007953B8);
    }
    /* 334: 0x38, no records */
    {
        Opt o; fresh(o); main_setup(false); sm_common(); sh2_cam(0.0f);
        sh3_recs({});
        ok &= sm_run(k++, 0x38, 0, OPD38, func_007953B8);
    }
    /* 335: 0x39: block 6, formats mask 0x1F, unit 4 once; 00792370 (no c[4], unit 7 by 00BAA7E0) material / FP changes
       and repeats, alpha bytes, packets, a count-0 instance, 600 / 0x201 indices, fixed FPs */
    {
        Opt o; fresh(o); main_setup(false); sm_common(); sh2_cam(-7.5f);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 1, 0xFFFF, 3, 0x100, true, true, true),
                       C = sm_inst(2, 2, 6, 0x11, 600, false, true), Z = sm_inst(3, 3, 0xFFFF, 0xFF, 0, true, false),
                       D = sm_inst(4, 3, 7, 0xFF, 0x201, true, false, true);
        sh3_recs({{0, A, 0, 0x02}, {0, A, 0, 0x02}, {0, A, 7, 0x06}, {0, B, 7, 0x0D}, {0, C, 0, 0x11}, {0, C, 0x80, 0x10},
                  {0, Z, 0, 0x04}, {0, D, 0xFF, 0x1E}, {0, D, 0, 0x00}, {0, A, 0, 0x3F}});
        ok &= sm_run(k++, 0x39, 10, OPD39, func_00797A50);
    }
    /* 336: 0x39 with ring FPs and the gate closed */
    {
        Opt o; o.gate = false; fresh(o); main_setup(true); sm_common(); sh2_cam(12.0f);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 0, 5, 2, 0x30, true, true),
                       C = sm_inst(2, 5, 0xFFFF, 0xFF, 0x50, false, false);
        sh3_recs({{0, A, 0, 0x02}, {0, A, 0, 0x03}, {0, B, 4, 0x03}, {0, B, 4, 0x03}, {0, C, 0, 0x0B}, {0, A, 0, 0x19}});
        ok &= sm_run(k++, 0x39, 6, OPD39, func_00797A50);
    }
    /* 337: 0x39, FIFO room under 0x8000 at the start: prologue only */
    {
        Opt o; fresh(o); main_setup(false); sm_common(); sh2_cam(2.0f);
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false);
        sh3_recs({{0, A, 3, 0x02}, {0, A, 0, 0x02}});
        ok &= sm_run(k++, 0x39, 2, OPD39, func_00797A50);
    }
    /* 338: 0x39, no records */
    {
        Opt o; fresh(o); main_setup(false); sm_common(); sh2_cam(0.0f);
        sh3_recs({});
        ok &= sm_run(k++, 0x39, 0, OPD39, func_00797A50);
    }
}
