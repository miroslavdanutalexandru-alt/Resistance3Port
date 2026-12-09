/* R3 NCS harness: the shrub main buckets 0x21 / 0x22 / 0x25 / 0x26 (NATIVE_RE §16d, project\r3_native_shrub_main.cpp),
 * frames 400-439. Included by ncs_harness.cpp at file scope after ncs_harness_shrub.inc; main() calls
 * shrubmain_frames(fresh, main_setup, ok) with the tie main pass's setup (prebuilt blocks, FP tables 0xB2 / 0x132 /
 * 0x1C2, unit 4 / 5 / 6 / 13 sources, the room chain) and sh_common() (formats, reports). This file adds the prebuilt
 * blocks 4 / 5 / 6 (16 packets each), the second format table [0x00CF587C], the unit-7 table [0x012B6600] and the
 * instance fields the material helpers read. */
void func_007949F0(ppu_context* ctx);
void func_00797198(ppu_context* ctx);
void func_00799988(ppu_context* ctx);
void func_007995E8(ppu_context* ctx);

enum : uint32_t { SM_BLK = 0x20B00000, SM_UTEX = 0x20B80000 };

static void sm_common()
{
    sh_common();
    /* blocks 4 / 5 / 6: 16 packets of 0x20, the code at +0x200 (VP, constants, state, RETURN) */
    for (uint32_t i = 4; i < 7; i++) {
        const uint32_t b = SM_BLK + (i - 4) * 0x1000;
        W32(0x012D81C0 + 8 * i, b); W16(0x012D81C4 + 8 * i, 0x80);
        for (uint32_t q = 0; q < 16; q++) {
            const uint32_t p = b + q * 0x20;
            if (q & 1) {
                const uint32_t w[7] = {hdr(0x0A78, 1), 0x200 + q + i * 0x10, hdr(0x0310, 2), q & 2 ? 1u : 0u, 0x80030000u | q << 4 | i, hdr(0x1D7C, 1), 0xFFFF0000u | (q << 4) | i};
                for (uint32_t j = 0; j < 7; j++) W32(p + 4 * j, w[j]);
            } else {
                const uint32_t w[7] = {hdr(0x1EFC, 5), 11 + (q >> 1), fbits(0.5f * q - i), fbits(2.5f), fbits(-3.0f * q), fbits(0.0625f * i), hdr(0x0100, 0)};
                for (uint32_t j = 0; j < 7; j++) W32(p + 4 * j, w[j]);
            }
        }
        uint32_t a = b + 0x200;
        auto put = [&](uint32_t v) { W32(a, v); a += 4; };
        const uint32_t ni = 3 + i;
        put(hdr(0x1E9C, 1)); put(0x80 + i * 0x10);
        for (uint32_t w = 0; w < ni * 4;) {
            const uint32_t m = ni * 4 - w < 16 ? ni * 4 - w : 16;
            put(hdr(0x0B80, m));
            for (uint32_t j = 0; j < m; j++, w++) put(0x40001C6Cu + w * 0x01030507u + i * 0x777);
        }
        put(hdr(0x1EA0, 1)); put(0x80 + i * 0x10);
        put(hdr(0x1FF0, 2)); put(0x0000FF1Fu ^ i); put(0x00003FC1u ^ i);
        put(hdr(0x1EF8, 1)); put(i & 1);
        put(hdr(0x1EFC, 5)); put(40 + i);
        for (uint32_t j = 0; j < 4; j++) put(fbits(0.75f * j + i));
        put(hdr(0x0A7C, 1)); put(0x30 + i);
        put(0x00020000u);
    }
    const uint32_t tE = VATAB + 0x300;
    W32(0x00CF587C, tE); W32(0x00CF5878, 4);
    for (uint32_t j = 0; j < 4; j++) { W8(tE + 4 * j, j * 2 + 1); W8(tE + 4 * j + 1, 2 + j); W8(tE + 4 * j + 2, 3 - j % 2); W8(tE + 4 * j + 3, 0x18 + 4 * j); }
    W32(0x012B6600, SM_UTEX);
    for (uint32_t w = 0; w < 0x1000; w++) W32(SM_UTEX + 4 * w, 0x77000000u + w);
}

/* the shrub instance plus what 007916F0 / 00791D40 / 00792370 / 007614B0 read: +0x4E unit-4 slot, +0x56 bit 1 cull,
   +0x59 unit-7 row, +0x68 / 0x6A c[4] u16s, +0x6C c[21].y scale, +0x7C bit 1 (byte) unit 13 off */
static uint32_t sm_inst(uint32_t k, uint32_t mat, uint32_t mat2, uint32_t lm, uint32_t cnt, bool hi, bool u13off, bool nocull = false)
{
    const uint32_t a = sh_inst(k, mat, mat2, lm, cnt, hi);
    W16(a + 0x4E, 3 + 5 * k);
    W8(a + 0x56, nocull ? 2 : 0x81);
    W8(a + 0x59, 2 * k + 1);
    W16(a + 0x68, 0x1234 + 0x321 * k); W16(a + 0x6A, 0xFF00 - 0x111 * k);
    W32(a + 0x6C, fbits(0.375f + 0.25f * k));
    W32(a + 0x7C, (u13off ? 0x40000000u : 0x3C000000u) | (k * 0x1357));
    return a;
}

struct SmRec { uint32_t f, inst, rep, sel; };

static void sm_recs(const std::vector<SmRec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 2); W16(r + 2, v[i].f << 12 | 0x456);
        W32(r + 4, v[i].inst);
        W32(r + 8, v[i].rep << 16 | 0x5A00 | v[i].sel);
        W32(r + 0xC, 0x12345670u);
    }
}

/* sh_run plus the REC_FOLLOW records: the prebuilt blocks 4 / 5 / 6 are CALLed, their words are judged too */
static bool sm_run(uint32_t k, uint32_t bucket, uint32_t n, uint32_t opd, void (*fn)(ppu_context*))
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
    for (uint32_t fl = 1; fl <= 2; fl++) { rec_out(4, {put0, put1, fl, bucket, 1, 0}, data); follow_recs(data, put0, fl, bucket); }
    char path[600];
    snprintf(path, sizeof path, "%s\\fifodiff_f%06u.bin", g_dir, k);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fwrite(g_bin.data(), 1, g_bin.size(), f);
    fclose(f);
    printf("frame %u: bucket 0x%02X records %u -> %u FIFO words\n", k, bucket, n, (put1 - put0) / 4);
    return true;
}

template <class Fresh, class Setup> static void shrubmain_frames(Fresh fresh, Setup main_setup, bool& ok)
{
    enum : uint32_t { OPD21 = 0x00EF7C30, OPD22 = 0x00EF7C50, OPD25 = 0x00EF7C80, OPD26 = 0x00EF7C78 };
    uint32_t k = 400;
    /* 400: 0x21: flags 0 / 2 / 4 / 6 / 1 changes (block 5 / 4, formats with the previous flags), material repeats and
       changes (c[21] each record, units 0-3 / c[22] / 183C on a change), mat2 present / absent (units 8-0xB, lightmap
       0xFF / not), sel & 6 on and off (unit 7 / 1AEC), packets, unit-13 toggles, reports in and out of range, a
       count-0 instance, 600 / 0x201 indices, fixed FPs */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 1, 0xFFFF, 3, 0x100, true, true, true),
                       C = sm_inst(2, 2, 6, 0x11, 600, false, true), Z = sm_inst(3, 3, 0xFFFF, 0xFF, 0, true, false),
                       D = sm_inst(4, 3, 7, 0xFF, 0x201, true, false, true);
        sm_recs({{0, A, 0, 0x02}, {0, A, 1, 0x06}, {2, B, 7, 0x0D}, {2, C, 2, 0x11}, {4, C, 3, 0x10}, {0, Z, 4, 0x04},
                 {6, D, 9, 0x1E}, {0, B, 5, 0x1E}, {2, D, 1, 0x00}, {1, A, 2, 0x08}, {1, C, 0, 0x29}});
        ok &= sm_run(k++, 0x21, 11, OPD21, func_007949F0);
    }
    /* 401: 0x21 with ring FPs (patched FPs: 08E4 unpredicted), the same material with another FP (sel), mat2 changes
       under the same material */
    {
        Opt o; fresh(o); main_setup(true); sm_common();
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 0, 5, 2, 0x30, true, false),
                       C = sm_inst(2, 5, 0xFFFF, 0xFF, 0x50, false, true);
        sm_recs({{0, A, 0, 0x02}, {0, A, 1, 0x03}, {0, B, 2, 0x03}, {2, B, 3, 0x0B}, {2, C, 4, 0x0B}, {2, A, 0, 0x19}, {0, C, 1, 0x07}});
        ok &= sm_run(k++, 0x21, 7, OPD21, func_007949F0);
    }
    /* 402: 0x21, a flags & 8 record (00793A80 takes the rest): unsupported (not judged) */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false);
        sm_recs({{0, A, 0, 0x02}, {8, A, 1, 0x02}});
        ok &= sm_run(k++, 0x21, 2, OPD21, func_007949F0);
    }
    /* 403: 0x21, gate closed (0A70 = 1, unit 6 the default) */
    {
        Opt o; o.gate = false; fresh(o); main_setup(false); sm_common();
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 1, 0xFFFF, 0xFF, 0x30, true, true);
        sm_recs({{0, A, 0, 0x06}, {2, B, 1, 0x01}});
        ok &= sm_run(k++, 0x21, 2, OPD21, func_007949F0);
    }
    /* 404: 0x21, FIFO room under 0x8000 at the start: no draws */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false);
        sm_recs({{0, A, 0, 0x02}, {2, A, 1, 0x02}});
        ok &= sm_run(k++, 0x21, 2, OPD21, func_007949F0);
    }
    /* 405: 0x21, room just above 0x8000: may stop inside the run: unsupported */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        W32(0x012D70A4, FIFO + 0x8400);
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false);
        sm_recs({{0, A, 0, 0x02}, {2, A, 1, 0x02}, {0, A, 2, 0x02}});
        ok &= sm_run(k++, 0x21, 3, OPD21, func_007949F0);
    }
    /* 406: 0x21, no records: prologue only */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        sm_recs({});
        ok &= sm_run(k++, 0x21, 0, OPD21, func_007949F0);
    }
    /* 407: 0x22: block 6, unit 4, formats mask 0x1F per record, packet k / k + 8 (mat2), 00792370 (no c[4], unit 7 by
       00BAA7E0), material / mat2 / FP changes, lightmaps, unit-13 toggles, reports, count 0, 600 indices, fixed FPs */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 1, 0xFFFF, 3, 0x100, true, true, true),
                       C = sm_inst(2, 2, 6, 0x11, 600, false, true), Z = sm_inst(3, 3, 0xFFFF, 0xFF, 0, true, false),
                       D = sm_inst(4, 3, 7, 0xFF, 0x201, true, false, true);
        sm_recs({{0, A, 0, 0x02}, {0, A, 1, 0x06}, {0, B, 7, 0x0D}, {0, C, 2, 0x11}, {0, C, 3, 0x10}, {0, Z, 4, 0x04},
                 {0, D, 9, 0x1E}, {0, B, 5, 0x1C}, {0, D, 1, 0x00}, {0, A, 2, 0x08}});
        ok &= sm_run(k++, 0x22, 10, OPD22, func_00797198);
    }
    /* 408: 0x22 with ring FPs and the gate closed */
    {
        Opt o; o.gate = false; fresh(o); main_setup(true); sm_common();
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 0, 5, 2, 0x30, true, true),
                       C = sm_inst(2, 5, 0xFFFF, 0xFF, 0x50, false, false);
        sm_recs({{0, A, 0, 0x02}, {0, A, 1, 0x03}, {0, B, 2, 0x03}, {0, C, 3, 0x0B}, {0, A, 0, 0x19}});
        ok &= sm_run(k++, 0x22, 5, OPD22, func_00797198);
    }
    /* 409: 0x22, no records */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        sm_recs({});
        ok &= sm_run(k++, 0x22, 0, OPD22, func_00797198);
    }
    /* 410: 0x25 (00799988 -> 007949F0) with the far viewport */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        W32(CFG2 + 0x20, 3); W32(CFG2 + 0x24, 9); W32(CFG2 + 0x30, 955); W32(CFG2 + 0x34, 707); W32(CFG2 + 0x48, fbits(0.8515625f));
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 1, 0xFFFF, 3, 0x100, true, true);
        sm_recs({{0, A, 0, 0x02}, {2, B, 1, 0x06}, {0, B, 2, 0x11}});
        ok &= sm_run(k++, 0x25, 3, OPD25, func_00799988);
    }
    /* 411: 0x26 (007995E8 -> 00797198) with the far viewport */
    {
        Opt o; fresh(o); main_setup(false); sm_common();
        W32(CFG2 + 0x20, 0); W32(CFG2 + 0x24, 0); W32(CFG2 + 0x30, 1920); W32(CFG2 + 0x34, 1080); W32(CFG2 + 0x48, fbits(0.5f));
        const uint32_t A = sm_inst(0, 0, 4, 0xFF, 0x24, false, false), B = sm_inst(1, 1, 0xFFFF, 3, 0x100, true, true);
        sm_recs({{0, A, 0, 0x02}, {0, B, 1, 0x06}, {0, A, 2, 0x11}});
        ok &= sm_run(k++, 0x26, 3, OPD26, func_007995E8);
    }
}
