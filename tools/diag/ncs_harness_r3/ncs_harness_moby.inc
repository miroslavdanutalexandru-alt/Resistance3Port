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

/* model_fn: the shadow model is model_fn on model_recs (decal_pairs on an uncompacted pair list) instead of r3nv_run's */
static bool mb_run(uint32_t k, uint32_t bucket, uint32_t n, uint32_t opd, void (*fn)(ppu_context*), r3nv::family_fn model_fn = nullptr,
                   uint32_t model_recs = 0)
{
    g_frame = k;
    ppu_context ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.gpr[1] = STACK; ctx.gpr[2] = R32(opd + 4); ctx.gpr[3] = RECS; ctx.gpr[4] = n; ctx.gpr[13] = 0x2E000000;
    px_begin();
    if (model_fn) { ppu_context m = ctx; m.gpr[3] = model_recs; r3nv_run_with(&m, bucket, opd, model_fn); }
    else r3nv_run(&ctx, 1, bucket, opd);
    const uint32_t put0 = R32(GCTX + 8);
    ppu_context g = ctx;
    fn(&g);
    while (g_trampoline_fn) { auto f = g_trampoline_fn; g_trampoline_fn = nullptr; f(&g); }
    const uint32_t put1 = R32(GCTX + 8);
    if (put1 < put0 || put1 > FIFO_END) { fprintf(stderr, "harness: frame %u: bad put %08X\n", k, put1); return false; }
    std::string data((const char*)vm_base + put0, put1 - put0);
    px_end(k, put0, put1, data);   /* no deferred draws in the moby passes: the late copy is the FIFO */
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

/* ---- the main pass 007D37A4 (bucket 0x2A, OPD 0x00EF7CF8), frames 612+ */
enum : uint32_t { MM_BLK = 0x20C00000, MM_TAB = 0x20C80000 };

/* the prebuilt block 8 (007E8938(8)): 64 packets of 0x20 (7 words) for 007E8A0C, the CALL code at +0x800 */
static void mm_block(uint32_t bi = 8)
{
    const uint32_t blk = MM_BLK + (bi - 8) * 0x1000;
    W32(0x012D81C0 + 8 * bi, blk); W16(0x012D81C4 + 8 * bi, 0x200);
    for (uint32_t q = 0; q < 64; q++) {
        const uint32_t p = blk + q * 0x20;
        if (q & 1) {
            const uint32_t w[7] = {hdr(0x0A78, 1), 0x100 + q, hdr(0x0310, 2), q & 2 ? 1u : 0u, 0x80030000u | q, hdr(0x1D7C, 1), 0xFFFF0000u | (q << 4)};
            for (uint32_t j = 0; j < 7; j++) W32(p + 4 * j, w[j]);
        } else {
            /* block 9 (blended) packets skip c10, so the prologue's nudged c[10] reaches the draws */
            const uint32_t cid = bi == 9 ? 11 + (q >> 1) % 7 : 10 + (q >> 1) % 8;
            const uint32_t w[7] = {hdr(0x1EFC, 5), cid, fbits(0.5f * q + bi), fbits(1.5f), fbits(-2.0f * q), fbits(0.125f * q), hdr(0x0100, 0)};
            for (uint32_t j = 0; j < 7; j++) W32(p + 4 * j, w[j]);
        }
    }
    uint32_t a = blk + 0x800;
    auto put = [&](uint32_t v) { W32(a, v); a += 4; };
    put(hdr(0x1E9C, 1)); put(0x30 + bi);
    put(hdr(0x0B80, 12)); for (uint32_t w = 0; w < 12; w++) put(0x40001C6Cu + w * 0x01010101u + bi);
    put(hdr(0x1EA0, 1)); put(0x30 + bi);
    put(hdr(0x1FF0, 2)); put(0x0000FF07u); put(0x00003FE3u);
    put(hdr(0x1EF8, 1)); put(1);
    put(hdr(0x1EFC, 5)); put(30); for (uint32_t j = 0; j < 4; j++) put(fbits(0.75f * j + 2));
    put(hdr(0x0A7C, 1)); put(0x31);
    put(0x00020000u);
}

/* the main-pass tables on top of mb_common(): FP table 0x00FCAA40 [0x1C2 + p4] / [0x242 + p4] (fixed or ring FPs),
   unit 5 / 6 / 13 sources, material +0x24..0x2C (c[20]), +0x40 (units 7 / 15 index), cfab8's 0x012CAB00 flags */
static void mm_setup(bool ring)
{
    mm_block(8); mm_block(9);
    for (uint32_t i = 0; i < 0x140; i++) {
        const uint32_t kk = 6 + (i * 7) % 11;
        W32(0x00FCAA40 + 4 * (0x1C2 + i), fpobj(kk, ring && (kk & 1) ? 12 : 0, false));
    }
    /* the u16 [W+4] & 0x2000 FP table [0x1B2 + 8 unit15 + 4 (p5 > 0) + 2 (p4 & 0x10) + unit7] */
    for (uint32_t i = 0; i < 0x10; i++) W32(0x00FCAA40 + 4 * (0x1B2 + i), fpobj(17 + i, 0, false));
    W32(0x012C8A68, texd(61)); W32(0x012C5E34, texd(62));
    for (uint32_t w = 0; w < 8; w++) W32(0x012B2914 + 4 * w, 0x66660000u + w);
    for (uint32_t m = 0; m < 10; m++) {
        const uint32_t a = R32(0x012B6500) + m * 0x80;
        W32(a + 0x24, fbits(1.0f + 0.5f * m)); W32(a + 0x28, fbits(0.75f - 0.125f * m)); W32(a + 0x2C, fbits(0.3f * m));
        W32(a + 0x40, m % 4);
        if (m == 4 || m == 7) W8(a + 0x23, (m & 2) | 0x10);
    }
    W32(0x012CAB00, 0);
    /* formats by mesh[0xD] = 2 / 3 for 007D4220 ([0x00CF5884 + 8k] / [0x00CF5880 + 8k]) */
    W32(0x00CF5894, VATAB + 0x80); W32(0x00CF5890, 2); W32(0x00CF589C, VATAB + 0xC0); W32(0x00CF5898, 7);
    for (uint32_t j = 0; j < 8; j++) { W8(VATAB + 0x80 + 4 * j, j * 5 % 16); W8(VATAB + 0x81 + 4 * j, 2); W8(VATAB + 0x82 + 4 * j, 1 + j % 4); W8(VATAB + 0x83 + 4 * j, 0x08 + 4 * j); }
    for (uint32_t j = 0; j < 8; j++) { W8(VATAB + 0xC0 + 4 * j, 15 - j); W8(VATAB + 0xC1 + 4 * j, 1 + j % 3); W8(VATAB + 0xC2 + 4 * j, 3); W8(VATAB + 0xC3 + 4 * j, 0x10 + 2 * j); }
    for (uint32_t j = 0; j < 8; j++) for (uint32_t w = 0; w < 4; w++) W32(MM_TAB + 0x10 * j + 4 * w, fbits(0.5f + 0.25f * j - 0.125f * w));
}

/* object k for the main pass: mb_obj plus +4 bits (0x8000 swap, 0x2000 lit path, 0x1800 unit 13, 0x200 table index),
   +8 the c[20] scale table, +0xC unit 4, +0x20 / +0x24 units 7 / 15 bases, +0x2C c[21].y scale, +0x30 / +0x3C */
static uint32_t mm_obj(uint32_t k, uint32_t inst, uint32_t f4, int32_t skin, uint32_t t7, uint32_t t15, float f30 = -1.0f, float f3c = -1.0f)
{
    const uint32_t w = mb_obj(k, inst, false, skin);
    W16(w + 4, f4);
    W32(w + 8, MM_TAB + 0x10 * (k % 3));
    W32(w + 0xC, texd(70 + k % 3));
    W32(w + 0x20, t7); W32(w + 0x24, t15);
    W32(w + 0x2C, fbits(1.25f + 0.5f * k));
    W32(w + 0x30, fbits(f30)); W32(w + 0x3C, fbits(f3c));
    return w;
}

struct MmRec { uint32_t f, mesh, lod, obj, c; };

static void mm_recs(const std::vector<MmRec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 3); W16(r + 2, v[i].f << 12 | 0x9A);
        W32(r + 4, v[i].mesh | v[i].lod);
        W32(r + 8, v[i].obj);
        W32(r + 0xC, v[i].c);
    }
}

void func_007D1BF8(ppu_context* ctx);
void func_007D37A4(ppu_context* ctx);
void func_007D4220(ppu_context* ctx);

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
    enum : uint32_t { OPD_MAIN = 0x00EF7CF8 };
    k = 612;
    /* 612: flags 0 / 2 / 4 / 6 (formats 0x00CF5884 / 0x00CF588C), material changes and repeats (c21 / c22 / units 0-3 /
       183C), p4 & 6 with and without the unit-7 base (units 7 / 15, the 0x242 FP column), the unit-13 toggle (0x1800),
       c[20] re-sent only past 1e-4 (+0x23 bit 0x10: no scale), location bit changes, packets by (+0xC >> 2) | mesh[0xD] */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 1, 0x24), MB = mb_mesh(1, 1, 0, false, 1, 2, 0x60),
                       MC = mb_mesh(2, 4, 0, false, 0, 3, 0x30), MD = mb_mesh(3, 2, 0, false, 1, 1, 0x100);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        const uint32_t WA = mm_obj(0, IA, 0x0123, -1, 0, 0), WB = mm_obj(1, IB, 0x0923, -1, texd(80), 0),
                       WC = mm_obj(2, IC, 0x0323, -1, texd(81), texd(82)), WD = mm_obj(3, IA, 0x1123, -1, texd(83), texd(84));
        mm_recs({{0, MA, 0, WA, 0x00000000}, {0, MA, 0, WA, 0x00000004}, {2, MB, 0, WB, 0x00000046}, {2, MB, 1, WB, 0x000000F2},
                 {4, MC, 0, WC, 0x00000082}, {4, MC, 0, WC, 0x00000003}, {6, MD, 0, WD, 0x00000014}, {0, MA, 2, WC, 0x00000006},
                 {2, MD, 0, WA, 0x000000E0}, {0, MB, 0, WD, 0x00000002}, {4, MA, 1, WB, 0x0000001C}});
        ok &= mb_run(k++, 0x2A, 11, OPD_MAIN, func_007D37A4);
    }
    /* 613: gate closed (0A6C kept, 0A70 = 1, unit 6 0x012B2220), ring FPs, f30 / f3c != -1 (always re-sent), the
       0x200 table index (mesh +0x28), viewport swap objects, bit 0x10 materials, a cull change chain */
    {
        Opt o; o.gate = false; fresh(o); mb_common(2); mm_setup(true);
        const uint32_t MA = mb_mesh(0, 7, 0, false, 0, 0, 0x24), MB = mb_mesh(1, 3, 0, false, 1, 4, 0x41), MC = mb_mesh(2, 6, 0, false, 0, 2, 0x50);
        W8(MA + 0x28, 3); W8(MB + 0x28, 5); W8(MC + 0x28, 1);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, false);
        const uint32_t WA = mm_obj(0, IA, 0x8323, -1, texd(85), 0, 2.0f), WB = mm_obj(1, IB, 0x0200, -1, 0, 0),
                       WC = mm_obj(2, IA, 0x9A00, -1, texd(86), texd(87), -1.0f, 0.5f);
        mm_recs({{0, MA, 0, WA, 0x00000002}, {0, MA, 0, WA, 0x00000002}, {2, MB, 0, WB, 0x00000004}, {2, MC, 0, WC, 0x00000006},
                 {0, MB, 1, WC, 0x00000000}, {4, MA, 0, WB, 0x00000010}, {6, MC, 2, WA, 0x00000016}});
        ok &= mb_run(k++, 0x2A, 7, OPD_MAIN, func_007D37A4);
    }
    /* 614: flags & 8 at the third record (007D2998, lighting): unsupported */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 1, 0x24);
        const uint32_t WA = mm_obj(0, mb_inst(0, true, false), 0x0123, -1, 0, 0);
        mm_recs({{0, MA, 0, WA, 0}, {2, MA, 0, WA, 4}, {8, MA, 0, WA, 0}});
        ok &= mb_run(k++, 0x2A, 3, OPD_MAIN, func_007D37A4);
    }
    /* 615: objects with W+4 bit 0x2000 (007CFAB8's 0x1B2 FP table + in-memory 00BAA570 patches): every index bit
       (unit7, p4 & 0x10, unit15), then back to a plain object */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 1, 0x24);
        const uint32_t WA = mm_obj(0, mb_inst(0, true, false), 0x0123, -1, 0, 0), WB = mm_obj(1, mb_inst(1, true, false), 0x2123, -1, 0, 0),
                       WC = mm_obj(2, mb_inst(2, true, false), 0x2123, -1, texd(80), texd(81)), WD = mm_obj(3, mb_inst(0, true, false), 0x2123, -1, texd(82), 0);
        mm_recs({{0, MA, 0, WA, 0}, {0, MA, 0, WB, 0}, {0, MA, 0, WB, 0x10}, {0, MA, 0, WC, 0x16}, {0, MA, 0, WD, 0x02}, {0, MA, 0, WC, 0x04}, {0, MA, 0, WA, 0}});
        ok &= mb_run(k++, 0x2A, 7, OPD_MAIN, func_007D37A4);
    }
    /* 616: no records: prologue + epilogue */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        mm_recs({});
        ok &= mb_run(k++, 0x2A, 0, OPD_MAIN, func_007D37A4);
    }
    /* 617: FIFO room under 0x8000 at the start: stop before the first record, epilogue only */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 1, 0x24);
        const uint32_t WA = mm_obj(0, mb_inst(0, true, false), 0x0123, -1, texd(80), 0);
        mm_recs({{0, MA, 0, WA, 6}});
        ok &= mb_run(k++, 0x2A, 1, OPD_MAIN, func_007D37A4);
    }
    /* 618: c[20] at the threshold: bit 0x10 materials whose +0x24 is 1.0 + 2^-14 (|d| 6.1e-5: kept), 1.0 + 2^-13
       (1.2e-4: re-sent), then back, then +0x24 = 1 + 2^-13 + 2^-15 (within 1e-4 of the last sent, 1.5e-4 from 1.0: kept); units 7 / 15 bound at entry then released by the epilogue ([0x012CAB00] flags
       set from an earlier run) */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        const uint32_t m4 = R32(0x012B6500) + 4 * 0x80, m7 = R32(0x012B6500) + 7 * 0x80;
        W32(m4 + 0x24, fbits(1.0f + 1.0f / 16384)); W32(m4 + 0x28, fbits(1.0f)); W32(m4 + 0x2C, fbits(1.0f - 1.0f / 32768));
        W32(m7 + 0x24, fbits(1.0f + 1.0f / 8192)); W32(m7 + 0x28, fbits(1.0f)); W32(m7 + 0x2C, fbits(1.0f)); const uint32_t m5 = R32(0x012B6500) + 5 * 0x80; W8(m5 + 0x23, 0x10); W32(m5 + 0x24, fbits(1.0f + 1.0f / 8192 + 1.0f / 32768)); W32(m5 + 0x28, fbits(1.0f)); W32(m5 + 0x2C, fbits(1.0f));
        W32(0x012CAB00, 3); W32(GCTX + 0x1C + 4 * 15, texd(63));
        const uint32_t MA = mb_mesh(0, 4, 0, false, 0, 1, 0x24), MB = mb_mesh(1, 7, 0, false, 1, 2, 0x30), MC = mb_mesh(2, 5, 0, false, 0, 3, 0x40);
        const uint32_t WA = mm_obj(0, mb_inst(0, true, false), 0x0123, -1, 0, 0);
        mm_recs({{0, MA, 0, WA, 0}, {0, MB, 0, WA, 0}, {0, MA, 0, WA, 0}, {0, MB, 0, WA, 0}, {0, MC, 0, WA, 0}, {0, MA, 0, WA, 0}});
        ok &= mb_run(k++, 0x2A, 6, OPD_MAIN, func_007D37A4);
    }
    /* ---- the blended pass 007D4220 (bucket 0x3C, OPD 0x00EF7D00), frames 630+ */
    enum : uint32_t { OPD_BL = 0x00EF7D00 };
    k = 630;
    const uint32_t VW = CFG2 + 0x180 + 0x38;   /* c[10].w: the nudged view word */
    /* 630: c[10].w = 4096 (w - 1e-4 rounds back: the doubling loop), formats by mesh[0xD] 0-3, alpha (+0xC >> 8) 0 /
       0x80 / 0xFF / 0x100, c[20] past 1e-4 in xyz or alpha, units 7 / 15 on the 0x262 column, unit 13, locations,
       packets ((+0xC >> 2) & 6) + mesh[0xD] */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        W32(VW, fbits(4096.0f));
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 1, 0x24), MB = mb_mesh(1, 1, 0, false, 1, 2, 0x60),
                       MC = mb_mesh(2, 4, 0, false, 2, 3, 0x30), MD = mb_mesh(3, 2, 0, false, 3, 1, 0x100);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        const uint32_t WA = mm_obj(0, IA, 0x0123, -1, 0, 0), WB = mm_obj(1, IB, 0x0923, -1, texd(80), 0),
                       WC = mm_obj(2, IC, 0x0323, -1, texd(81), texd(82)), WD = mm_obj(3, IA, 0x1123, -1, texd(83), texd(84));
        mm_recs({{0, MA, 0, WA, 0x00000000}, {0, MA, 0, WA, 0x00008004}, {0, MB, 0, WB, 0x0000FF46}, {0, MB, 1, WB, 0x0000FFF2},
                 {0, MC, 0, WC, 0x00010082}, {0, MC, 0, WC, 0x00010003}, {0, MD, 0, WD, 0x00000014}, {0, MA, 2, WC, 0x00000106},
                 {0, MD, 0, WA, 0x000001E0}, {0, MB, 0, WD, 0x00FFFF02}, {0, MA, 1, WB, 0x0000001C}});
        ok &= mb_run(k++, 0x3C, 11, OPD_BL, func_007D4220);
    }
    /* 631: gate closed, ring FPs, c[10].w = 2^30 (a long loop), f30 / f3c != -1, the 0x200 table index, viewport
       swap objects, alpha-only changes (xyz within 1e-4) */
    {
        Opt o; o.gate = false; fresh(o); mb_common(2); mm_setup(true);
        W32(VW, fbits(1073741824.0f));
        const uint32_t MA = mb_mesh(0, 7, 0, false, 0, 0, 0x24), MB = mb_mesh(1, 3, 0, false, 1, 4, 0x41), MC = mb_mesh(2, 6, 0, false, 2, 2, 0x50);
        W8(MA + 0x28, 3); W8(MB + 0x28, 5); W8(MC + 0x28, 1);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, false);
        const uint32_t WA = mm_obj(0, IA, 0x8323, -1, texd(85), 0, 2.0f), WB = mm_obj(1, IB, 0x0200, -1, 0, 0),
                       WC = mm_obj(2, IA, 0x9A00, -1, texd(86), texd(87), -1.0f, 0.5f);
        mm_recs({{0, MA, 0, WA, 0x00000002}, {0, MA, 0, WA, 0x00000102}, {0, MA, 0, WA, 0x00000202}, {0, MB, 0, WB, 0x00000004},
                 {0, MC, 0, WC, 0x00004006}, {0, MB, 1, WC, 0x00000000}, {0, MA, 0, WB, 0x00000010}, {0, MC, 2, WA, 0x00000016}});
        ok &= mb_run(k++, 0x3C, 8, OPD_BL, func_007D4220);
    }
    /* 632: no records (prologue + epilogue: c[10] nudged then restored), c[10].w = -3e30 */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        W32(VW, fbits(-3.0e30f));
        mm_recs({});
        ok &= mb_run(k++, 0x3C, 0, OPD_BL, func_007D4220);
    }
    /* 633: W+4 bit 0x2000 with p5 = 1 (the 4 (p5 > 0) term of the 0x1B2 index), unit 7 / 15, p4 & 0x10 */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        const uint32_t MA = mb_mesh(0, 0, 0, false, 0, 1, 0x24);
        const uint32_t WA = mm_obj(0, mb_inst(0, true, false), 0x0123, -1, 0, 0), WB = mm_obj(1, mb_inst(1, true, false), 0x2123, -1, 0, 0),
                       WC = mm_obj(2, mb_inst(2, true, false), 0x2123, -1, texd(80), texd(81));
        mm_recs({{0, MA, 0, WA, 0}, {0, MA, 0, WB, 0}, {0, MA, 0, WB, 0x10}, {0, MA, 0, WC, 0x12}, {0, MA, 0, WA, 0}});
        ok &= mb_run(k++, 0x3C, 5, OPD_BL, func_007D4220);
    }
    /* 634: c[20] thresholds as 618 (bit 0x10 materials 1 + 2^-14 / 1 + 2^-13 / 1 + 2^-13 + 2^-15) with a fixed alpha,
       units 7 / 15 bound at entry and released by the epilogue */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        const uint32_t m4 = R32(0x012B6500) + 4 * 0x80, m7 = R32(0x012B6500) + 7 * 0x80, m5 = R32(0x012B6500) + 5 * 0x80;
        W32(m4 + 0x24, fbits(1.0f + 1.0f / 16384)); W32(m4 + 0x28, fbits(1.0f)); W32(m4 + 0x2C, fbits(1.0f - 1.0f / 32768));
        W32(m7 + 0x24, fbits(1.0f + 1.0f / 8192)); W32(m7 + 0x28, fbits(1.0f)); W32(m7 + 0x2C, fbits(1.0f));
        W8(m5 + 0x23, 0x10); W32(m5 + 0x24, fbits(1.0f + 1.0f / 8192 + 1.0f / 32768)); W32(m5 + 0x28, fbits(1.0f)); W32(m5 + 0x2C, fbits(1.0f));
        W32(0x012CAB00, 3); W32(GCTX + 0x1C + 4 * 15, texd(63));
        const uint32_t MA = mb_mesh(0, 4, 0, false, 0, 1, 0x24), MB = mb_mesh(1, 7, 0, false, 1, 2, 0x30), MC = mb_mesh(2, 5, 0, false, 0, 3, 0x40);
        const uint32_t WA = mm_obj(0, mb_inst(0, true, false), 0x0123, -1, 0, 0);
        mm_recs({{0, MA, 0, WA, 0x100}, {0, MB, 0, WA, 0x100}, {0, MA, 0, WA, 0x100}, {0, MC, 0, WA, 0x100}, {0, MA, 0, WA, 0x100}});
        ok &= mb_run(k++, 0x3C, 5, OPD_BL, func_007D4220);
    }
    /* 635: a change in z only (bit 0x10 materials 2 = (1, 1, 1) and 3 = (1, 1, 1 + 2^-13)): the d[2] leg of the max
       alone crosses K1, so c[20] is re-sent at records 1 and 2 */
    {
        Opt o; fresh(o); mb_common(); mm_setup(false);
        const uint32_t m2 = R32(0x012B6500) + 2 * 0x80, m3 = R32(0x012B6500) + 3 * 0x80;
        W8(m2 + 0x23, 0x10); W32(m2 + 0x24, fbits(1.0f)); W32(m2 + 0x28, fbits(1.0f)); W32(m2 + 0x2C, fbits(1.0f));
        W8(m3 + 0x23, 0x10); W32(m3 + 0x24, fbits(1.0f)); W32(m3 + 0x28, fbits(1.0f)); W32(m3 + 0x2C, fbits(1.0f + 1.0f / 8192));
        const uint32_t MA = mb_mesh(0, 2, 0, false, 0, 1, 0x24), MB = mb_mesh(1, 3, 0, false, 1, 2, 0x30);
        const uint32_t WA = mm_obj(0, mb_inst(0, true, false), 0x0123, -1, 0, 0);
        mm_recs({{0, MA, 0, WA, 0x100}, {0, MB, 0, WA, 0x100}, {0, MA, 0, WA, 0x100}});
        ok &= mb_run(k++, 0x3C, 3, OPD_BL, func_007D4220);
    }
}
