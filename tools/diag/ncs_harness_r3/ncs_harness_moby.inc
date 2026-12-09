/* R3 NCS harness: the moby family (NATIVE_RE §14.4, project\r3_native_moby.cpp), frames 600-699. Included by
 * ncs_harness.cpp at file scope (after run(), before main); main() calls moby_frames(fresh, ok). Same memory and
 * output as the tie frames: common() lays the shared guest state (gcm context, materials, FP objects, config gate,
 * MSAA), this file adds what 007D1BF8 / 007CEB20 read on top, and REC_FOLLOW records for the CALLs of the segments. */
enum : uint32_t {
    MB_MESH = 0x20800000, MB_W = 0x20880000, MB_INST = 0x20900000, MB_BONES = 0x20980000, MB_CACHE = 0x209C0000,
    MB_LIST = 0x20A00000, MB_VSW = 0x20001400, MB_OLDSEG = 0x20B00000,
};

/* mesh k: +0 index base, +4 vertex offset, +8 material, +0xC bones, +0xD format table, +0xE cache slot, LOD ranges
   +0x10 / +0x12, +0x20 bone list, +0x30 c[19] key */
static uint32_t mb_mesh(uint32_t k, uint32_t mat, uint32_t nb, bool list, uint32_t md, uint32_t slot, uint32_t cnt0)
{
    const uint32_t m = MB_MESH + k * 0x100;
    W32(m, 0x00200000u + k * 0x10000);
    W32(m + 4, 0x00031000u + k * 0x400);
    W16(m + 8, mat);
    W8(m + 0xC, nb); W8(m + 0xD, md); W8(m + 0xE, slot);
    for (uint32_t l = 0; l < 4; l++) { W16(m + 0x10 + 4 * l, 0x30 * l + k); W16(m + 0x12 + 4 * l, l == 0 ? cnt0 : 0x21 * l + (l == 3 ? 0x100 : 0)); }
    const uint32_t lp = MB_LIST + k * 0x40;
    for (uint32_t i = 0; i < 16; i++) W16(lp + 2 * i, (i * 5 + k) % 9);
    W32(m + 0x20, list ? lp : 0);
    W16(m + 0x30, 120 + 9 * k); W16(m + 0x32, (uint16_t)-500 + 3 * k); W16(m + 0x34, 70 * (k + 1)); W16(m + 0x36, 0x7FFF - 2 * k);
    return m;
}

/* instance k: +0..0xF c[18], +0x10 bones (9 matrices of 0x30), +0x14 vertex base (bit 31: location), +0x18 index
   buffer (bit 31: location), +0x1C segment cache (0: none) */
static uint32_t mb_inst(uint32_t k, bool cache, bool loc)
{
    const uint32_t a = MB_INST + k * 0x40;
    for (uint32_t w = 0; w < 4; w++) W32(a + 4 * w, fbits(1.5f * k - 0.25f * w));
    const uint32_t b = MB_BONES + k * 0x400;
    for (uint32_t w = 0; w < 9 * 12; w++) W32(b + 4 * w, fbits(0.125f * w + k));
    W32(a + 0x10, b);
    W32(a + 0x14, (loc ? 0x80000000u : 0u) | (0x01400000u + k * 0x2000));
    W32(a + 0x18, (k & 1 ? 0x80000000u : 0u) | (0x30500000u + k * 0x800));
    W32(a + 0x1C, cache ? MB_CACHE + k * 0x40 : 0);
    if (cache) for (uint32_t s = 0; s < 16; s++) W32(MB_CACHE + k * 0x40 + 4 * s, 0);
    return a;
}

/* object k: +0 instance, +4 u16 (0x8000: the viewport swap), +0x18 skin, +0x1C lighting (0) */
static uint32_t mb_obj(uint32_t k, uint32_t inst, bool vpswap, int32_t skin)
{
    const uint32_t w = MB_W + k * 0x40;
    W32(w, inst);
    W16(w + 4, (vpswap ? 0x8000u : 0u) | 0x123);
    W32(w + 0x18, (uint32_t)skin);
    W32(w + 0x1C, 0);
    return w;
}

struct MbRec { uint32_t f, mesh, lod, obj; };

static void mb_recs(const std::vector<MbRec>& v, uint32_t a2c)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 3); W16(r + 2, v[i].f << 12 | 0x9A);
        W32(r + 4, v[i].mesh | v[i].lod);
        W32(r + 8, v[i].obj);
        W32(r + 0xC, 0x12345600u | (i == 0 ? a2c : 0));
    }
}

/* the moby tables on top of common(): VP [0x00FE8400 + 4 * (0xC8 + vfi)], formats [0x00CF5884] / [0x00CF5880] and
   [0x00CF588C] / [0x00CF5888], masks 0x00F23F90, material +0x60, the room context, the SPU queues (CPU copy), the
   view matrix (c[25..27]), the swap view [cfg+0x14] (viewport, c[8..11], c[7]) */
static void mb_common(uint32_t c7 = 0)
{
    for (uint32_t i = 0; i < 0x10; i++) W32(0x00FE8400 + 4 * (0xC8 + i), R32(0x00FE8400 + 4 * (0x4C + (i * 5 + 3) % 0x10)));
    W32(0x00CF5884, VATAB); W32(0x00CF5880, 6);
    W32(0x00CF588C, VATAB + 0x40); W32(0x00CF5888, 4);
    for (uint32_t j = 0; j < 4; j++) { W8(VATAB + 0x40 + 4 * j, j * 3 + 1); W8(VATAB + 0x41 + 4 * j, 1 + j); W8(VATAB + 0x42 + 4 * j, 4); W8(VATAB + 0x43 + 4 * j, 0x20 + 4 * j); }
    for (uint32_t i = 0; i < 16; i++) W32(0x00F23F90 + 4 * i, (i & 1 ? 0x0003u : 0x0001u) | (i & 2 ? 0x0400u : 0) | (i & 8 ? 0x0010u : 0x0004u) | (i == 7 ? 1u << 9 : 0) | 0x80u);
    for (uint32_t m = 0; m < 10; m++) W32(R32(0x012B6500) + m * 0x80 + 0x60, fbits(0.375f * m - 1.0f));
    W32(0x012B1FD8, 0); W32(0x012D7090, GCTX);
    W32(0x012FAE48, 0x1000); W32(0x012CAA90, 0x2000);
    W32(0x012B1F60, c7);
    for (uint32_t w = 0; w < 16; w++) W32(CFG2 + 0xC0 + 4 * w, fbits(0.0625f * w * w - 1.5f + w));
    W32(CFG + 0x14, MB_VSW);
    const uint32_t vs[2] = {CFG2, MB_VSW};
    for (uint32_t j = 0; j < 2; j++) {
        const uint32_t V = vs[j];
        W32(V + 0x20, j ? 32 : 16); W32(V + 0x24, j ? 8 : 24); W32(V + 0x30, j ? 640 : 1264); W32(V + 0x34, j ? 360 : 697);
        W32(V + 0x38, fbits(j ? 0.25f : 0.75f));
        for (uint32_t w = 0; w < 16; w++) W32(V + 0x180 + 4 * w, fbits((j + 1) * 0.5f * w - 3.0f));
        for (uint32_t w = 0; w < 4; w++) W32(V + 0x130 + 4 * w, fbits(7.0f * (j + 1) + w));
    }
}

/* the words a CALL / JUMP at a header position of [put0, put1) reaches (io == EA: [0x012D6F54] = 0), up to its
   RETURN / JUMP, as REC_FOLLOW records for both copies */
static void mb_follows(uint32_t put0, uint32_t put1, uint32_t bucket)
{
    for (uint32_t a = put0; a < put1;) {
        const uint32_t v = R32(a);
        if ((v & 3) == 2 || (v & 3) == 1 || (v & 0xE0000003u) == 0x20000000u) {
            const uint32_t t = ((v & 3) ? v & ~3u : v & 0x1FFFFFFCu) + R32(0x012D6F54);
            std::string tw;
            for (uint32_t i = 0, data = 0; i < 0x4000; i++) {
                const uint32_t x = R32(t + 4 * i), be = _byteswap_ulong(x);
                tw.append((const char*)&be, 4);
                if (data) { data--; continue; }                  /* method data, not a header */
                if (x == 0x00020000u || (x & 3) == 1 || (x & 0xE0000003u) == 0x20000000u) break;
                data = (x >> 18) & 0x7FF;
            }
            for (uint32_t fl = 1; fl <= 2; fl++) rec_out(7, {a, t, t, fl, bucket, 1}, tw);
            a += 4;
            continue;
        }
        a += 4 + 4 * ((v >> 18) & 0x7FF);
    }
}

static bool mb_run(uint32_t k, uint32_t bucket, uint32_t n, uint32_t opd, void (*fn)(ppu_context*))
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
    mb_follows(put0, put1, bucket);
    char path[600];
    snprintf(path, sizeof path, "%s\\fifodiff_f%06u.bin", g_dir, k);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fwrite(g_bin.data(), 1, g_bin.size(), f);
    fclose(f);
    printf("frame %u: bucket 0x%02X records %u -> %u FIFO words\n", k, bucket, n, (put1 - put0) / 4);
    return true;
}

void func_007D1BF8(ppu_context* ctx);

template <class Fresh> static void moby_frames(Fresh fresh, bool& ok)
{
    enum : uint32_t { OPD_PRE = 0x00EF7CF0 };
    uint32_t k = 600;
    /* 600: flags 0 / 2 / 4 / 6, material changes and repeats (c21 / 183C / units 1-3 / c22 / 031C), rigid and
       CPU-skinned segments, a cached instance (built once, CALLed again from its slot) and an uncached one (built every
       record), LODs (600 indices, 0 indices), format table by mesh +0xD, location bit changes (1680-1694) */
    {
        Opt o; fresh(o); mb_common();
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 1, 0x24), MB = mb_mesh(1, 1, 3, true, 1, 2, 600),
                       MC = mb_mesh(2, 2, 0, false, 0, 3, 0), MD = mb_mesh(3, 3, 5, true, 0, 1, 0x100);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        const uint32_t WA = mb_obj(0, IA, false, -1), WB = mb_obj(1, IB, false, 4), WC = mb_obj(2, IC, false, -1);
        mb_recs({{0, MA, 0, WA}, {0, MA, 0, WA}, {2, MB, 0, WB}, {4, MC, 0, WC}, {6, MD, 1, WA}, {0, MB, 2, WC},
                 {4, MA, 3, WB}, {2, MD, 0, WC}, {0, MA, 0, WA}}, 0);
        ok &= mb_run(k++, 0x08, 9, OPD_PRE, func_007D1BF8);
    }
    /* 601: odd flags and flags & 8 (unit 0), the viewport swap ([cfg+0x14] and back) with c[7] ([0x012B1F60] > 1) */
    {
        Opt o; fresh(o); mb_common(2);
        const uint32_t MA = mb_mesh(0, 4, 0, false, 1, 0, 0x30), MB = mb_mesh(1, 5, 2, true, 0, 4, 0x41),
                       MC = mb_mesh(2, 6, 0, false, 0, 2, 0x200);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, false), IC = mb_inst(2, false, true);
        const uint32_t WA = mb_obj(0, IA, true, -1), WB = mb_obj(1, IB, false, -1), WC = mb_obj(2, IC, true, 7);
        mb_recs({{1, MA, 0, WA}, {3, MB, 1, WB}, {5, MC, 0, WC}, {8, MA, 2, WB}, {9, MB, 0, WA}, {0xD, MC, 1, WC},
                 {0xB, MA, 0, WA}, {7, MB, 3, WC}, {0xF, MC, 0, WB}, {0xE, MA, 1, WA}}, 0);
        ok &= mb_run(k++, 0x0F, 10, OPD_PRE, func_007D1BF8);
    }
    /* 602: alpha-to-coverage (first record +0xC low byte) without MSAA: unit 5, FP base 0x2E7, VP / masks by
       flags | 8, the per-record fade patch (ring FPs); the swap view without c[7] */
    {
        Opt o; fresh(o); mb_common(1);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 0, 0x24), MB = mb_mesh(1, 7, 2, true, 1, 1, 0x30);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true);
        const uint32_t WA = mb_obj(0, IA, false, -1), WB = mb_obj(1, IB, true, 2);
        mb_recs({{0, MA, 0, WA}, {0, MB, 1, WB}, {2, MA, 0, WA}, {1, MB, 0, WB}, {4, MA, 1, WA}, {6, MB, 2, WA}}, 0x40);
        ok &= mb_run(k++, 0x14, 6, OPD_PRE, func_007D1BF8);
    }
    /* 603: alpha-to-coverage with MSAA (AA_CONTROL 0xFFFF0011) and fixed FPs (08E4 predicted) */
    {
        Opt o; o.a2c_msaa = true; o.ring_fp = false; fresh(o); mb_common();
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 0, 0x24), MB = mb_mesh(1, 1, 1, true, 0, 1, 0x130);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, true);
        const uint32_t WA = mb_obj(0, IA, false, -1), WB = mb_obj(1, IB, false, -1);
        mb_recs({{0, MA, 0, WA}, {0, MB, 1, WB}, {6, MA, 0, WB}, {1, MB, 0, WA}, {3, MA, 2, WA}}, 1);
        ok &= mb_run(k++, 0x08, 5, OPD_PRE, func_007D1BF8);
    }
    /* 604: segments cached by an earlier frame (the slot holds io offset | 0x80000000; the model reads the words), one
       of them with an index buffer / vertex base the current instance no longer has */
    {
        Opt o; fresh(o); mb_common();
        const uint32_t MA = mb_mesh(0, 2, 0, false, 0, 1, 0x24), MB = mb_mesh(1, 3, 2, true, 1, 2, 0x50);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, true);
        const uint32_t WA = mb_obj(0, IA, false, -1), WB = mb_obj(1, IB, false, -1);
        uint32_t a = MB_OLDSEG;
        const auto put = [&](uint32_t v) { W32(a, v); a += 4; };
        W32(MB_CACHE + 0 * 0x40 + 4 * 1, MB_OLDSEG | 0x80000000u);
        put(0x00141EFC); put(0x12); for (uint32_t w = 0; w < 4; w++) put(fbits(-9.0f - w));
        put(0x00341EFC); put(0x20); for (uint32_t w = 0; w < 12; w++) put(fbits(100.0f + w));
        put(0x00041738); put(0x01234560); put(0x0008181C); put(0x00765400); put(0x11); put(0x00020000);
        a = MB_OLDSEG + 0x200;
        W32(MB_CACHE + 1 * 0x40 + 4 * 2, (MB_OLDSEG + 0x200) | 0x80000000u);
        put(0x00141EFC); put(0x12); for (uint32_t w = 0; w < 4; w++) put(fbits(-19.0f - w));
        for (uint32_t i = 0; i < 2; i++) { put(0x00341EFC); put(0x20 + 3 * i); for (uint32_t w = 0; w < 12; w++) put(fbits(200.0f + 12 * i + w)); }
        put(0x00041738); put(0x0ABCDE00); put(0x0008181C); put(0x10111200); put(0x10); put(0x00020000);
        mb_recs({{0, MA, 0, WA}, {2, MB, 1, WB}, {0, MA, 1, WA}, {2, MB, 0, WB}}, 0);
        ok &= mb_run(k++, 0x0F, 4, OPD_PRE, func_007D1BF8);
    }
    /* 605: an 0x13 material at a flag change (007D0CB8 -> 00764608): unsupported (not judged) */
    {
        Opt o; fresh(o); mb_common();
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 0, 0x24), MB = mb_mesh(1, 9, 0, false, 0, 1, 0x30);
        const uint32_t WA = mb_obj(0, mb_inst(0, true, false), false, -1);
        mb_recs({{0, MA, 0, WA}, {2, MB, 0, WA}}, 0);
        ok &= mb_run(k++, 0x08, 2, OPD_PRE, func_007D1BF8);
    }
    /* 606: an object with the lighting block (W +0x1C != 0): unsupported */
    {
        Opt o; fresh(o); mb_common();
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 0, 0x24);
        const uint32_t WA = mb_obj(0, mb_inst(0, true, false), false, -1), WB = mb_obj(1, mb_inst(1, true, false), false, -1);
        W32(WB + 0x1C, MB_W + 0x800);
        mb_recs({{0, MA, 0, WA}, {2, MA, 0, WB}}, 0);
        ok &= mb_run(k++, 0x08, 2, OPD_PRE, func_007D1BF8);
    }
    /* 607: a skinned mesh with SPU queue room (the SPU fills the bones): unsupported */
    {
        Opt o; fresh(o); mb_common();
        W32(0x012CAA94, MB_W + 0x1000); W32(0x012CAA90, 3);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 0, 0x24), MB = mb_mesh(1, 1, 2, true, 0, 1, 0x24);
        const uint32_t WA = mb_obj(0, mb_inst(0, true, false), false, -1), WB = mb_obj(1, mb_inst(1, true, false), false, -1);
        mb_recs({{0, MA, 0, WA}, {0, MB, 0, WB}}, 0);
        ok &= mb_run(k++, 0x08, 2, OPD_PRE, func_007D1BF8);
    }
    /* 608: FIFO room under 0x8000 bytes at the start: the loop stops before the first record (no draws) */
    {
        Opt o; fresh(o); mb_common();
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 0, 0x24);
        const uint32_t WA = mb_obj(0, mb_inst(0, true, false), false, -1);
        mb_recs({{0, MA, 0, WA}, {2, MA, 0, WA}}, 0);
        ok &= mb_run(k++, 0x14, 2, OPD_PRE, func_007D1BF8);
    }
    /* 609: room just above 0x8000: the guest may stop / skip the segment inside the run: unsupported */
    {
        Opt o; fresh(o); mb_common();
        W32(0x012D70A4, FIFO + 0x8800);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 0, 0x24);
        const uint32_t WA = mb_obj(0, mb_inst(0, true, false), false, -1);
        mb_recs({{0, MA, 0, WA}, {2, MA, 0, WA}, {4, MA, 0, WA}}, 0);
        ok &= mb_run(k++, 0x14, 3, OPD_PRE, func_007D1BF8);
    }
    /* 610: no records (n = 0): prologue only */
    {
        Opt o; fresh(o); mb_common();
        mb_recs({}, 0);
        W32(RECS + 0xC, 0);
        ok &= mb_run(k++, 0x08, 0, OPD_PRE, func_007D1BF8);
    }
    /* 611: fixed FPs with odd flags (FP index flags & 0xE, 1D60 / 0B40 predicted), unit 0 only by flags & 8, a 031C
       byte with bit 6 (material 8), a vertex base with bit 30 (1738 keeps it), [0x012B1F60] = 1 (no c[7]) */
    {
        Opt o; o.ring_fp = false; fresh(o); mb_common(1);
        const uint32_t MA = mb_mesh(0, 8, 0, false, 0, 0, 0x24), MB = mb_mesh(1, 3, 0, false, 1, 1, 0x30);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, false);
        W32(IA + 0x14, 0x41400000u);
        const uint32_t WA = mb_obj(0, IA, false, -1), WB = mb_obj(1, IB, true, -1);
        mb_recs({{9, MA, 0, WA}, {1, MB, 0, WA}, {8, MA, 0, WB}, {1, MB, 0, WB}}, 0);
        ok &= mb_run(k++, 0x08, 4, OPD_PRE, func_007D1BF8);
    }
}