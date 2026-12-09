/* R3 NCS harness: the shrub family (NATIVE_RE §16, project\r3_native_shrub.cpp), frames 300-399. Included by
 * ncs_harness.cpp at file scope (after run(), before main); main() calls shrub_frames(fresh, ok). Same memory and
 * output as the tie frames: common() lays the shared guest state (gcm context, materials, FP objects, config gate,
 * MSAA), this file adds what 00792D40 / 00799248 read on top. */
static uint32_t sh_inst(uint32_t k, uint32_t mat, uint32_t mat2, uint32_t lm, uint32_t cnt, bool hi)
{
    const uint32_t a = POOL + 0x10000 + k * 0x100;
    W32(a + 0x40, (hi ? 0x80000000u : 0u) | (0x10300000u + k * 0x1000));
    W32(a + 0x44, (k & 1 ? 0x80000000u : 0u) | (k & 2 ? 0x40000000u : 0u) | (0x00500000u + k * 0x40));
    W16(a + 0x48, cnt);
    W16(a + 0x50, mat); W16(a + 0x52, mat2);
    W8(a + 0x58, lm);
    W16(a + 0x60, 100 + 7 * k); W16(a + 0x62, (uint16_t)-300 + k); W16(a + 0x64, 50 * (k + 1)); W16(a + 0x66, 0x7FFF - k);
    for (uint32_t w = 0; w < 4; w++) W32(a + 0x70 + 4 * w, fbits(0.5f * w + 1.25f * k));
    return a;
}

struct ShRec { uint32_t f, inst, rep; };

static void sh_recs(const std::vector<ShRec>& v, uint32_t a2c)
{
    const uint32_t rows = RECS + 0x8000;
    for (uint32_t w = 0; w < 12; w++) W32(rows + 4 * w, fbits(0.75f * w - 2.0f));
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 2); W16(r + 2, v[i].f << 12 | 0x456);
        W32(r + 4, v[i].inst);
        W32(r + 8, v[i].rep << 16 | (i == 0 ? a2c : 0) << 8 | 0x3C);
        W32(r + 0xC, i == 0 ? rows : 0x12345670u);
    }
}

/* what common() lays for the tie, plus the shrub tables: VP [0x00FE8400 + 4 * (0x82 + (flags | c8))], vertex formats
   [0x00CF5874] / [0x00CF5870], format masks 0x00F23AFC, reports [0x012C93E8] / [0x012C93EC], the room context
   [0x012D7090 + 4 * [0x012B1FD8]], the viewport inputs (00799248) */
static void sh_common(uint32_t rep_n = 6)
{
    for (uint32_t i = 0; i < 0x10; i++) W32(0x00FE8400 + 4 * (0x82 + i), R32(0x00FE8400 + 4 * (0x4C + (i * 7) % 0x10)));
    W32(0x00CF5874, VATAB); W32(0x00CF5870, 6);
    for (uint32_t i = 0; i < 16; i++) W32(0x00F23AFC + 4 * i, (i & 1 ? 0x0003u : 0x0001u) | (i & 4 ? 0x0020u : 0) | (i & 8 ? 0x0010u : 0x0004u) | (i == 6 ? 1u << 5 : 0));
    for (uint32_t m = 0; m < 9; m++) W8(R32(0x012B6500) + m * 0x80 + 0x38, 0x45 + 9 * m);   /* 031C: bit 6 set */
    W32(0x012C93E8, rep_n); W32(0x012C93EC, 0x40);
    W32(0x012B1FD8, 0); W32(0x012D7090, GCTX);
    W32(CFG2 + 0x20, 16); W32(CFG2 + 0x24, 24); W32(CFG2 + 0x30, 1264); W32(CFG2 + 0x34, 697); W32(CFG2 + 0x48, fbits(0.9921875f));
}

static bool sh_run(uint32_t k, uint32_t bucket, uint32_t n, uint32_t opd, void (*fn)(ppu_context*))
{
    g_frame = k;
    ppu_context ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.gpr[1] = STACK; ctx.gpr[2] = R32(opd + 4); ctx.gpr[3] = RECS; ctx.gpr[4] = n; ctx.gpr[13] = 0x2E000000;
    r3nv_run(&ctx, 1, bucket, opd);
    const uint32_t put0 = R32(GCTX + 8);
    ppu_context g = ctx;
    fn(&g);
    while (g_trampoline_fn) { auto f = g_trampoline_fn; g_trampoline_fn = nullptr; f(&g); }
    const uint32_t put1 = R32(GCTX + 8);
    if (put1 < put0 || put1 > FIFO_END) { fprintf(stderr, "harness: frame %u: bad put %08X\n", k, put1); return false; }
    std::string data((const char*)vm_base + put0, put1 - put0);
    g_bin.clear();
    const uint32_t hd[5] = {0x44463252u, 1, k, 0, 0};
    g_bin.append((const char*)hd, 20);
    rec_out(1, {1, bucket, opd, R32(opd), RECS, n, put0, 1}, "");
    for (uint32_t fl = 1; fl <= 2; fl++) rec_out(4, {put0, put1, fl, bucket, 1, 0}, data);
    char path[600];
    snprintf(path, sizeof path, "%s\\fifodiff_f%06u.bin", g_dir, k);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fwrite(g_bin.data(), 1, g_bin.size(), f);
    fclose(f);
    printf("frame %u: bucket 0x%02X records %u -> %u FIFO words\n", k, bucket, n, (put1 - put0) / 4);
    return true;
}

void func_00792D40(ppu_context* ctx);
void func_00796880(ppu_context* ctx);

/* records for the shrub2 buckets: +4 the instance, byte +9 the alpha (c[20].w = a / 256, 0: 1) */
struct Sh2Rec { uint32_t inst, a; };
static void sh2_recs(const std::vector<Sh2Rec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 0x3E); W16(r + 2, 0x0456 + (uint32_t)i);
        W32(r + 4, v[i].inst);
        W32(r + 8, (uint32_t)i << 16 | v[i].a << 8 | 0x3C);
        W32(r + 0xC, 0x12345670u + (uint32_t)i);
    }
}

/* c[10] inputs: cfg2 +0x188 / +0x198 / +0x1A8 / +0x1B8 */
static void sh2_cam(float w)
{
    W32(CFG2 + 0x188, fbits(12.5f)); W32(CFG2 + 0x198, fbits(-3.25f)); W32(CFG2 + 0x1A8, fbits(0.375f)); W32(CFG2 + 0x1B8, fbits(w));
}

template <class Fresh> static void shrub2_frames(Fresh fresh, bool& ok);
void func_00799248(ppu_context* ctx);

template <class Fresh> static void shrub_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_MAIN = 0x00EF7C28, OPD_FAR = 0x00EF7C70 };
    uint32_t k = 300;
    /* 300: flags 0 / 2 / 4 / 6, material changes and repeats (c21 / 031C / 183C / units 1-3 / c22), reports in and out
       of range, a count-0 instance with a report (CLEAR before, GET after: no draw of its own), 256 / 600 indices,
       181C location bit, 1738 bit 31 masked */
    {
        Opt o; fresh(o); sh_common();
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false), B = sh_inst(1, 1, 5, 0xFF, 0x100, true),
                       C = sh_inst(2, 2, 6, 0xFF, 600, false), Z = sh_inst(3, 3, 7, 0xFF, 0, true),
                       D = sh_inst(4, 3, 7, 0xFF, 0x201, true);
        sh_recs({{0, A, 0}, {0, A, 1}, {2, B, 7}, {4, C, 2}, {6, C, 3}, {0, Z, 4}, {4, D, 9}, {0, B, 5}, {2, D, 1}}, 0);
        ok &= sh_run(k++, 0x03, 9, OPD_MAIN, func_00792D40);
    }
    /* 301: flags & 1 (lightmap byte 0xFF = the default 0x012B2220, else [0x012B65E0] + 0x20 * byte; second material
       units 9 / 0xB by flags 2 / 4) and flags & 8 (unit 0), every odd flag value */
    {
        Opt o; fresh(o); sh_common();
        const uint32_t A = sh_inst(0, 0, 4, 3, 0x24, false), B = sh_inst(1, 1, 5, 0xFF, 0x140, true),
                       C = sh_inst(2, 2, 3, 0x11, 0x30, false), D = sh_inst(3, 6, 8, 0, 0x60, true);
        sh_recs({{1, A, 0}, {1, B, 1}, {3, C, 2}, {5, D, 3}, {8, A, 0}, {9, B, 4}, {0xD, C, 2}, {0xB, D, 1},
                 {7, A, 5}, {0xF, B, 3}, {0xE, C, 0}, {0xA, D, 2}, {0xC, A, 1}}, 0);
        ok &= sh_run(k++, 0x05, 13, OPD_MAIN, func_00792D40);
    }
    /* 302: alpha-to-coverage (first record +9) without MSAA: unit 5, FP base 0x2E7, VP / format masks by flags | 8,
       the per-record fade patch (ring FPs) */
    {
        Opt o; fresh(o); sh_common();
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false), B = sh_inst(1, 1, 5, 2, 0x30, true), C = sh_inst(2, 3, 2, 0xFF, 0x50, false);
        sh_recs({{0, A, 0}, {0, B, 1}, {2, C, 2}, {1, B, 3}, {4, A, 0}, {6, C, 4}}, 1);
        ok &= sh_run(k++, 0x0E, 6, OPD_MAIN, func_00792D40);
    }
    /* 303: alpha-to-coverage with MSAA (AA_CONTROL 0xFFFF0011) and fixed FPs (08E4 predicted) */
    {
        Opt o; o.a2c_msaa = true; o.ring_fp = false; fresh(o); sh_common();
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false), B = sh_inst(1, 1, 5, 2, 0x130, true);
        sh_recs({{0, A, 0}, {0, B, 1}, {6, A, 2}, {1, B, 3}, {3, A, 5}}, 0x80);
        ok &= sh_run(k++, 0x03, 5, OPD_MAIN, func_00792D40);
    }
    /* 304: gate closed (config +0x1C = 0): nothing written */
    {
        Opt o; o.gate = false; fresh(o); sh_common();
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false);
        sh_recs({{0, A, 0}}, 0);
        ok &= sh_run(k++, 0x05, 1, OPD_MAIN, func_00792D40);
    }
    /* 305: an 0x13 material at a flag change (00764608 path): unsupported (not judged) */
    {
        Opt o; fresh(o); sh_common();
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false), B = sh_inst(1, 9, 4, 0xFF, 0x30, false);
        sh_recs({{0, A, 0}, {2, B, 1}}, 0);
        ok &= sh_run(k++, 0x03, 2, OPD_MAIN, func_00792D40);
    }
    /* 306: FIFO room under 0x8000 bytes at the start: the loop stops before the first record (no draws) */
    {
        Opt o; fresh(o); sh_common();
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false);
        sh_recs({{0, A, 0}, {2, A, 1}}, 0);
        ok &= sh_run(k++, 0x03, 2, OPD_MAIN, func_00792D40);
    }
    /* 307: room just above 0x8000: the guest may stop inside the run: unsupported */
    {
        Opt o; fresh(o); sh_common();
        W32(0x012D70A4, FIFO + 0x8400);
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false);
        sh_recs({{0, A, 0}, {2, A, 1}, {4, A, 2}}, 0);
        ok &= sh_run(k++, 0x03, 3, OPD_MAIN, func_00792D40);
    }
    /* 308: bucket 7 (00799248): far depth range viewport (0A00 / 0A04 / 0394 / 0398 / 0A20-0A3C) around 00792D40 */
    {
        Opt o; fresh(o); sh_common();
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false), B = sh_inst(1, 1, 5, 5, 0x100, true), C = sh_inst(2, 2, 6, 0xFF, 0x30, false);
        sh_recs({{0, A, 0}, {1, B, 1}, {2, C, 2}, {4, A, 9}, {0, C, 3}}, 0);
        ok &= sh_run(k++, 0x07, 5, OPD_FAR, func_00799248);
    }
    /* 309: bucket 7 with alpha-to-coverage + MSAA and another viewport */
    {
        Opt o; o.a2c_msaa = true; fresh(o); sh_common();
        W32(CFG2 + 0x20, 0); W32(CFG2 + 0x24, 0); W32(CFG2 + 0x30, 1920); W32(CFG2 + 0x34, 1080); W32(CFG2 + 0x48, fbits(0.5f));
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false), B = sh_inst(1, 1, 5, 5, 0x100, true);
        sh_recs({{0, A, 0}, {1, B, 1}, {2, A, 2}}, 2);
        ok &= sh_run(k++, 0x07, 3, OPD_FAR, func_00799248);
    }
    /* 310: no records (n = 0): prologue only */
    {
        Opt o; fresh(o); sh_common();
        sh_recs({}, 0);
        W32(RECS + 0xC, RECS + 0x8000); W32(RECS + 8, 0);
        ok &= sh_run(k++, 0x0E, 0, OPD_MAIN, func_00792D40);
    }
    /* bucket 0x3E (00796880) frames 320-329 */
    shrub2_frames(fresh, ok);
}
template <class Fresh> static void shrub2_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_3E = 0x00EF7C48 };
    uint32_t k = 320;
    /* 320: the image's own VP / FP objects ([0x00FE8584] / [0x00FCAD00]: VP upload, ring FP), c[10].w needing one eps
       doubling, alpha bytes 0 / 0 / 5 / 5 / 0x80 / 0 / 0 / 0xFF (c[20] only when this or the previous is nonzero),
       material changes and repeats (unit 0), a count-0 instance, 256 / 600 / 0x201 indices, 181C location bit */
    {
        Opt o; fresh(o); sh_common(); sh2_cam(4096.0f);
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false), B = sh_inst(1, 1, 5, 0xFF, 0x100, true),
                       C = sh_inst(2, 2, 6, 0xFF, 600, false), Z = sh_inst(3, 3, 7, 0xFF, 0, true),
                       D = sh_inst(4, 3, 7, 0xFF, 0x201, true), E = sh_inst(5, 0, 7, 0xFF, 0x31, false);
        sh2_recs({{A, 0}, {A, 0}, {B, 5}, {C, 5}, {Z, 0x80}, {D, 0}, {E, 0}, {B, 0xFF}, {E, 1}});
        ok &= sh_run(k++, 0x3E, 9, OPD_3E, func_00796880);
    }
    /* 321: synthetic VP / FP already the context's (no upload; fixed FP: 08E4 only), c[10].w needing many doublings,
       all alpha bytes 0 (no c[20] after the prologue's) */
    {
        Opt o; o.ring_fp = false; fresh(o); sh_common(); sh2_cam(1.0e10f);
        const uint32_t vp = R32(0x00FE8400 + 4 * 0x4D), fp = R32(0x00FCAA40 + 4 * 0x2D8);
        W32(0x00FE8584, vp); W32(0x00FCAD00, fp); W32(GCTX + 0x60, vp); W32(GCTX + 0x5C, fp);
        const uint32_t A = sh_inst(0, 5, 4, 0xFF, 0x24, false), B = sh_inst(1, 6, 5, 0xFF, 0x40, true), C = sh_inst(2, 5, 6, 0xFF, 0x18, false);
        sh2_recs({{A, 0}, {B, 0}, {C, 0}, {A, 0}});
        ok &= sh_run(k++, 0x3E, 4, OPD_3E, func_00796880);
    }
    /* 322: synthetic VP / FP not cached (upload, fixed FP with TEX_COORD_CONTROL), unit 0 already the first material's */
    {
        Opt o; o.ring_fp = false; fresh(o); sh_common(); sh2_cam(-7.5f);
        const uint32_t vp = R32(0x00FE8400 + 4 * 0x4E), fp = R32(0x00FCAA40 + 4 * 0x2D9);
        W32(0x00FE8584, vp); W32(0x00FCAD00, fp);
        W32(GCTX + 0x1C, R32(R32(0x012B6500) + 2 * 0x80));
        const uint32_t A = sh_inst(0, 2, 4, 0xFF, 0x24, false), B = sh_inst(1, 4, 5, 0xFF, 0x40, true);
        sh2_recs({{A, 0x40}, {B, 0x41}, {A, 0}});
        ok &= sh_run(k++, 0x3E, 3, OPD_3E, func_00796880);
    }
    /* 323: FIFO room under 0x8000 bytes at the start: prologue only */
    {
        Opt o; fresh(o); sh_common(); sh2_cam(2.0f);
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false);
        sh2_recs({{A, 3}, {A, 0}});
        ok &= sh_run(k++, 0x3E, 2, OPD_3E, func_00796880);
    }
    /* 324: room just above 0x8000: may stop inside the run: unsupported */
    {
        Opt o; fresh(o); sh_common(); sh2_cam(2.0f);
        W32(0x012D70A4, FIFO + 0x8400);
        const uint32_t A = sh_inst(0, 0, 4, 0xFF, 0x24, false);
        sh2_recs({{A, 3}, {A, 0}, {A, 9}});
        ok &= sh_run(k++, 0x3E, 3, OPD_3E, func_00796880);
    }
    /* 325: no records */
    {
        Opt o; fresh(o); sh_common(); sh2_cam(0.0f);
        sh2_recs({});
        ok &= sh_run(k++, 0x3E, 0, OPD_3E, func_00796880);
    }
}