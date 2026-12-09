/* R3 NCS harness: the per-record callback dispatcher 007D623C, bucket 0x5C (NATIVE_RE §14.17,
 * project\r3_native_decal.cpp), frames 636-659. Included by ncs_harness.cpp after ncs_harness_moby.inc (uses its
 * mb_* helpers); main() calls decal_frames(fresh, ok). Records name the image's OPDs 0x00EF7970 (007101E8),
 * 0x00EF7978 (00711418), 0x00EF7980 (007124D8); bucket 0x30 (frames 642-644): the typed decal pair callbacks
 * 0x00EF7948 (0070D7B0), 0x00EF7950 (0070E038), 0x00EF7958 (0070E890). */
enum : uint32_t {
    DC_A = 0x20D00000, DC_S = 0x20D10000, DC_LIST = 0x20D20000, DC_OBJ = 0x20D30000, DC_B = 0x20D40000,
    DC_P = 0x20D50000, DC_W = 0x20D60000, DC_OPD = 0x20D70000,
    DC_TEX = 0x20D80000,
    OPD_D0 = 0x00EF7970, OPD_D1 = 0x00EF7978, OPD_D2 = 0x00EF7980, OPD_DC = 0x00EF7D10,
    OPD_TA = 0x00EF7948, OPD_TB = 0x00EF7950, OPD_TC = 0x00EF7958,
};

/* object k (0x40 apart, a list entry names a run of them): +0 index base, +4 vertex offset, +0xC bones, +0xD format /
   VP byte, +0xE cache slot, +0x10 / +0x12 LOD 0 first / count, +0x20 bone list, +0x27 skip bits */
static uint32_t dc_obj(uint32_t k, uint32_t fb, uint32_t skip, uint32_t slot, uint32_t cnt, bool list = false, uint32_t nb = 0)
{
    const uint32_t o = DC_OBJ + k * 0x40;
    for (uint32_t w = 0; w < 0x10; w++) W32(o + 4 * w, 0);
    W32(o, 0x00280000u + k * 0x1000);
    W32(o + 4, 0x00041000u + k * 0x200);
    W8(o + 0xC, nb); W8(o + 0xD, fb); W8(o + 0xE, slot);
    W16(o + 0x10, 3 * k); W16(o + 0x12, cnt);
    const uint32_t lp = MB_LIST + 0x800 + k * 0x40;
    for (uint32_t i = 0; i < 16; i++) W16(lp + 2 * i, (i * 3 + k) % 9);
    W32(o + 0x20, list ? lp : 0);
    W8(o + 0x27, skip);
    return o;
}

/* W k: +0 float (007124D8's alpha), +4 float (the colour lerp), +8 byte (the colour mode) */
static uint32_t dc_w(uint32_t k, float al, float lerp, uint32_t mode)
{
    const uint32_t w = DC_W + k * 0x40;
    W32(w, fbits(al)); W32(w + 4, fbits(lerp)); W8(w + 8, mode);
    return w;
}

struct DcList { uint32_t first, n; };

/* a k: +0x54 -> S (+0x18 u16 count, +0x24 list {objects, n} x 8), +0x118 u64 mask, +0x120 override list,
   +0x160 + 4 * idx -> P (+4 W) */
static uint32_t dc_a(uint32_t k, const std::vector<DcList>& lists, uint64_t mask, bool ovr, const std::vector<uint32_t>& ws)
{
    const uint32_t a = DC_A + k * 0x200, S = DC_S + k * 0x40, L = DC_LIST + k * 0x100;
    for (uint32_t w = 0; w < 0x80; w++) W32(a + 4 * w, 0);
    W32(a + 0x54, S);
    for (size_t i = 0; i < lists.size(); i++) { W32(L + 8 * (uint32_t)i, DC_OBJ + 0x40 * lists[i].first); W32(L + 8 * (uint32_t)i + 4, lists[i].n); }
    W32(S + 0x24, ovr ? L + 0x80 : L);
    W16(S + 0x18, (uint32_t)lists.size());
    if (ovr) { W32(L + 0x80, DC_OBJ + 0x40 * lists[0].first); W32(L + 0x84, 1); W32(a + 0x120, L); }
    else W32(a + 0x120, 0);
    W32(a + 0x118, (uint32_t)(mask >> 32)); W32(a + 0x11C, (uint32_t)mask);
    for (size_t i = 0; i < ws.size(); i++) {
        const uint32_t P = DC_P + (k * 8 + (uint32_t)i) * 0x10;
        W32(P, 0); W32(P + 4, ws[i]);
        W32(a + 0x160 + 4 * (uint32_t)i, P);
    }
    return a;
}

/* b k: +0 instance, u16 +4 (0x8000: the viewport swap; bits 4-7 reach the flags), u16 +0x3A the W index */
static uint32_t dc_b(uint32_t k, uint32_t inst, bool vpswap, uint32_t idx)
{
    const uint32_t b = DC_B + k * 0x40;
    W32(b, inst);
    W16(b + 4, (vpswap ? 0x8000u : 0u) | ((k * 0x30u) & 0xF0u) | 3);
    W16(b + 0x3A, idx);
    return b;
}

struct DcRec { uint32_t opd, a, b; };

static void dc_recs(const std::vector<DcRec>& v, uint32_t bucket = 0x5C)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, bucket); W16(r + 2, 0x1230 + (uint32_t)i);
        W32(r + 4, v[i].a); W32(r + 8, v[i].b); W32(r + 0xC, v[i].opd);
    }
}

/* the tables on top of mb_common(): FP [0x00FCAA74], VPs [0x00FE8400 + 4 * (byte + 0x9A)] and +0x310 / +0x314,
   the 4th entry of [0x00CF588C] (+0x10) */
static void dc_setup(uint32_t fpk = 20, uint32_t nslots = 0, bool fixed_zero = false)
{
    W32(0x00FCAA74, fpobj(fpk, nslots, fixed_zero));
    static const uint32_t ids_a[3] = {12, 33, 47}, ids_b[2] = {50, 51};
    W32(0x00FCB77C, fpobj(fpk + 10, nslots, fixed_zero)); W32(0x00FCB780, fpobj(fpk + 20, nslots, fixed_zero));
    for (uint32_t i = 0; i < 6; i++) W32(0x00FE8400 + 4 * (0x9A + i), vpobj(8 + i, 3 + i % 3, (i & 1) ? 3 : 2, (i & 1) ? ids_a : ids_b));
    W32(0x00FE8400 + 0x310, vpobj(14, 5, 2, ids_b));
    W32(0x00FE8400 + 0x314, vpobj(15, 4, 3, ids_a));
    for (uint32_t j = 4; j < 6; j++) { W8(VATAB + 0x40 + 4 * j, 9 + j); W8(VATAB + 0x41 + 4 * j, 3); W8(VATAB + 0x42 + 4 * j, 2); W8(VATAB + 0x43 + 4 * j, 0x30 + j); }
}

/* object k's material index (u16 +8; the 0x80-byte material at [0x012B6500] + 0x80 * m: +0 / +4 the units 0 / 1
   texture descriptors of 0070E890) and texture descriptor k (8 words) */
static void dc_mat(uint32_t k, uint32_t m, uint32_t t0, uint32_t t1)
{
    W16(DC_OBJ + k * 0x40 + 8, m);
    const uint32_t mat = R32(0x012B6500) + m * 0x80;
    W32(mat, t0); W32(mat + 4, t1);
}
static uint32_t dc_tex(uint32_t k)
{
    const uint32_t t = DC_TEX + k * 0x20;
    for (uint32_t w = 0; w < 8; w++) W32(t + 4 * w, 0x10000000u * (w + 1) + 0x1111u * k + w);
    return t;
}

/* the same records as an uncompacted 0x56 pair list (what 00727C5C sees): +0 {0x56, sub, a, b, decal OPD}, +0x10 {0x56,
   sub, u16 0x30, u16 p5, 0, group OPD 0x00EF7D10}; the guest gets the compacted list (dc_recs) */
static const uint32_t DC_PAIRS = RECS + 0x40000;
static void dc_pairs(const std::vector<DcRec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t p = DC_PAIRS + (uint32_t)i * 0x20;
        W16(p, 0x56); W16(p + 2, (uint32_t)i % 3); W32(p + 4, v[i].a); W32(p + 8, v[i].b); W32(p + 0xC, v[i].opd);
        W16(p + 0x10, 0x56); W16(p + 0x12, (uint32_t)i % 3); W16(p + 0x14, 0x30); W16(p + 0x16, 0x1230 + (uint32_t)i);
        W32(p + 0x18, 0); W32(p + 0x1C, 0x00EF7D10u);
    }
    dc_recs(v, 0x30);
}

static bool dc_pairs_model(ppu_context*, uint32_t, uint32_t recs, uint32_t n, r3nv::Ncs& s) { return r3nv::decal_pairs(s, recs, n); }

void func_007D623C(ppu_context* ctx);

template <class Fresh> static void decal_frames(Fresh fresh, bool& ok)
{
    uint32_t k = 636;
    /* 636: groups of each callback (0x100 on the first of a group, 0x200 on the last), objects: format byte changes
       (0 / non-zero, VP by byte), a skipped object (+0x27 & 3), mask bits (entry 1 masked off), location changes by
       b's instance, cached / uncached segments, alpha 0.5 */
    {
        Opt o; fresh(o); mb_common(); dc_setup();
        dc_obj(0, 0, 0, 1, 0x24); dc_obj(1, 1, 0, 2, 0x30); dc_obj(2, 1, 1, 3, 0x40); dc_obj(3, 2, 0, 1, 0x60, true, 3);
        dc_obj(4, 0, 0, 2, 0x18); dc_obj(5, 3, 2, 0, 0x50); dc_obj(6, 3, 0, 4, 0x33);
        const uint32_t W0 = dc_w(0, 0.5f, 0.25f, 0), W1 = dc_w(1, 0.75f, 0.5f, 1);
        const uint32_t A0 = dc_a(0, {{0, 4}, {4, 1}, {5, 2}}, 0x5, false, {W0, W1}), A1 = dc_a(1, {{4, 3}, {0, 2}}, 0x3, false, {W1});
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        const uint32_t B0 = dc_b(0, IA, false, 0), B1 = dc_b(1, IB, false, 1), B2 = dc_b(2, IC, false, 0);
        dc_recs({{OPD_D2, A0, B0}, {OPD_D2, A1, B1}, {OPD_D2, A0, B2}, {OPD_D0, A0, B1}, {OPD_D0, A1, B0},
                 {OPD_D1, A0, B2}, {OPD_D1, A1, B1}, {OPD_D0, A1, B2}, {OPD_D2, A1, B0}});
        ok &= mb_run(k++, 0x5C, 9, OPD_DC, func_007D623C);
    }
    /* 637: 007124D8's alpha: [W] = 0 / -0.5 / NaN (clamped to 0: skipped, header only), 2.0 (clamped to 1), 1e-30,
       W = 0 ([0x007101D0] = 1.0); single-record groups (0x100 | 0x200) */
    {
        Opt o; fresh(o); mb_common(); dc_setup(21);
        dc_obj(0, 1, 0, 1, 0x24); dc_obj(1, 0, 0, 2, 0x30);
        const uint32_t Wz = dc_w(0, 0.0f, 0.5f, 0), Wn = dc_w(1, -0.5f, 0.5f, 0), Wh = dc_w(3, 2.0f, 0.5f, 1), Wt = dc_w(4, 1e-30f, 0.5f, 0);
        const uint32_t Wq = DC_W + 2 * 0x40;
        W32(Wq, 0x7FC00001u); W32(Wq + 4, fbits(0.5f)); W8(Wq + 8, 0);
        const uint32_t A = dc_a(0, {{0, 2}}, 1, false, {Wz, Wn, Wq, Wh, Wt, 0});
        const uint32_t I = mb_inst(0, true, false);
        std::vector<DcRec> r;
        for (uint32_t i = 0; i < 6; i++) r.push_back({OPD_D2, A, dc_b(i, I, false, i)});
        r.insert(r.begin() + 3, {OPD_D1, A, dc_b(6, I, false, 3)});
        dc_recs(r);
        ok &= mb_run(k++, 0x5C, (uint32_t)r.size(), OPD_DC, func_007D623C);
    }
    /* 638: the [a+0x120] override (one list entry, count 1), a mask beyond the count, mask 0, the viewport swap
       (c[7] with [0x012B1F60] > 1) */
    {
        Opt o; fresh(o); mb_common(2); dc_setup(22);
        dc_obj(0, 2, 0, 1, 0x24); dc_obj(1, 0, 0, 2, 0x30); dc_obj(2, 4, 0, 3, 0x41);
        const uint32_t W0 = dc_w(0, 0.9f, 0.1f, 1);
        const uint32_t A0 = dc_a(0, {{1, 2}, {0, 1}}, 0x3, true, {W0}), A1 = dc_a(1, {{0, 3}}, 0xFFFFFFFFFFFFFFFFull, false, {W0}),
                       A2 = dc_a(2, {{0, 3}}, 0, false, {W0});
        const uint32_t I = mb_inst(0, true, false), J = mb_inst(1, true, true);
        const uint32_t B0 = dc_b(0, I, true, 0), B1 = dc_b(1, J, false, 0), B2 = dc_b(2, J, true, 0);
        dc_recs({{OPD_D0, A0, B0}, {OPD_D0, A1, B1}, {OPD_D1, A2, B2}, {OPD_D1, A1, B0}, {OPD_D2, A0, B2}, {OPD_D2, A2, B1}, {OPD_D2, A1, B0}});
        ok &= mb_run(k++, 0x5C, 7, OPD_DC, func_007D623C);
    }
    /* 639: an FP with patch slots (the in-memory colour patch, a ring copy: 08E4 unpredicted) */
    {
        Opt o; fresh(o); mb_common(); dc_setup(23, 4);
        dc_obj(0, 1, 0, 1, 0x24); dc_obj(1, 0, 0, 2, 0x30);
        const uint32_t W0 = dc_w(0, 0.6f, 0.3f, 0);
        const uint32_t A = dc_a(0, {{0, 2}}, 1, false, {W0});
        const uint32_t I = mb_inst(0, true, false);
        dc_recs({{OPD_D0, A, dc_b(0, I, false, 0)}, {OPD_D1, A, dc_b(1, I, false, 0)}, {OPD_D2, A, dc_b(2, I, false, 0)}});
        ok &= mb_run(k++, 0x5C, 3, OPD_DC, func_007D623C);
    }
    /* 640: no records (the epilogue only: 1740-177C = 2) */
    {
        Opt o; fresh(o); mb_common(); dc_setup();
        dc_recs({});
        ok &= mb_run(k++, 0x5C, 0, OPD_DC, func_007D623C);
    }
    /* 641: FIFO room under 0x8000 at the start: the loop stops before the first record, epilogue only */
    {
        Opt o; fresh(o); mb_common(); dc_setup();
        W32(0x012D70A4, FIFO + 0x6000);
        dc_obj(0, 1, 0, 1, 0x24);
        const uint32_t A = dc_a(0, {{0, 1}}, 1, false, {dc_w(0, 0.5f, 0.5f, 0)});
        dc_recs({{OPD_D0, A, dc_b(0, mb_inst(0, true, false), false, 0)}});
        ok &= mb_run(k++, 0x5C, 1, OPD_DC, func_007D623C);
    }
    /* 642: bucket 0x30: groups of the three pair callbacks (0x100 / 0x200 per group): format bytes 0 / non-zero (the
       4th entry, 1748 / 174C), location changes, a skipped object, mask bits, the [a+0x120] override (ignored by
       0070D7B0), 0070E890's textures (cached by value, 0 = none) */
    {
        Opt o; fresh(o); mb_common(); dc_setup();
        dc_obj(0, 0, 0, 1, 0x24); dc_obj(1, 1, 0, 2, 0x30); dc_obj(2, 1, 1, 3, 0x40); dc_obj(3, 0, 0, 1, 0x60);
        dc_obj(4, 1, 0, 2, 0x18); dc_obj(5, 2, 0, 0, 0x50); dc_obj(6, 3, 0, 4, 0x33);
        const uint32_t T0 = dc_tex(0), T1 = dc_tex(1), T2 = dc_tex(2);
        dc_mat(0, 1, T0, T1); dc_mat(1, 2, T0, 0); dc_mat(3, 3, 0, T2); dc_mat(4, 4, T2, T2); dc_mat(5, 2, T0, 0); dc_mat(6, 5, T1, T1);
        const uint32_t W0 = dc_w(0, 0.5f, 0.25f, 0);
        const uint32_t A0 = dc_a(0, {{0, 4}, {4, 1}, {5, 2}}, 0x5, false, {W0}), A1 = dc_a(1, {{4, 3}, {0, 2}}, 0x3, true, {W0}),
                       A2 = dc_a(2, {{3, 4}}, 1, false, {W0});
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        const uint32_t B0 = dc_b(0, IA, false, 0), B1 = dc_b(1, IB, false, 0), B2 = dc_b(2, IC, true, 0);
        dc_recs({{OPD_TA, A0, B0}, {OPD_TA, A1, B1}, {OPD_TA, A2, B2}, {OPD_TB, A1, B0}, {OPD_TB, A0, B2},
                 {OPD_TC, A0, B1}, {OPD_TC, A1, B0}, {OPD_TC, A2, B2}, {OPD_TA, A1, B2}, {OPD_TC, A2, B0}}, 0x30);
        ok &= mb_run(k++, 0x30, 10, OPD_DC, func_007D623C);
    }
    /* 643: 0070E890 textures across records of one group (the caches persist; units 0 / 1 independent), single-record
       groups of 0070D7B0 / 0070E038 */
    {
        Opt o; fresh(o); mb_common(); dc_setup(24);
        const uint32_t T0 = dc_tex(0), T1 = dc_tex(1), T2 = dc_tex(2), T3 = dc_tex(3);
        dc_obj(0, 0, 0, 1, 0x24); dc_obj(1, 1, 0, 2, 0x30); dc_obj(2, 1, 0, 3, 0x40); dc_obj(3, 0, 0, 1, 0x20);
        dc_mat(0, 1, T0, T1); dc_mat(1, 1, T0, T1); dc_mat(2, 6, T2, T1); dc_mat(3, 7, T2, T3);
        const uint32_t W0 = dc_w(0, 0.5f, 0.25f, 0);
        const uint32_t A0 = dc_a(0, {{0, 2}}, 1, false, {W0}), A1 = dc_a(1, {{2, 2}}, 1, false, {W0}), A2 = dc_a(2, {{0, 4}}, 1, false, {W0});
        const uint32_t I = mb_inst(0, true, false);
        dc_recs({{OPD_TC, A0, dc_b(0, I, false, 0)}, {OPD_TC, A1, dc_b(1, I, false, 0)}, {OPD_TC, A0, dc_b(2, I, false, 0)},
                 {OPD_TA, A2, dc_b(3, I, false, 0)}, {OPD_TB, A2, dc_b(4, I, false, 0)}, {OPD_TC, A2, dc_b(5, I, true, 0)}}, 0x30);
        ok &= mb_run(k++, 0x30, 6, OPD_DC, func_007D623C);
    }
    /* 644: FPs with patch slots (a ring copy: 08E4 unpredicted) for the three pair callbacks */
    {
        Opt o; fresh(o); mb_common(); dc_setup(23, 4);
        dc_obj(0, 1, 0, 1, 0x24); dc_obj(1, 0, 0, 2, 0x30);
        dc_mat(0, 1, dc_tex(0), dc_tex(1)); dc_mat(1, 2, dc_tex(1), 0);
        const uint32_t A = dc_a(0, {{0, 2}}, 1, false, {dc_w(0, 0.6f, 0.3f, 0)});
        const uint32_t I = mb_inst(0, true, false);
        dc_recs({{OPD_TA, A, dc_b(0, I, false, 0)}, {OPD_TB, A, dc_b(1, I, false, 0)}, {OPD_TC, A, dc_b(2, I, false, 0)}}, 0x30);
        ok &= mb_run(k++, 0x30, 3, OPD_DC, func_007D623C);
    }
    /* 645: decal_pairs (stride 0x20, the next OPD at +0x2C) on the pair list of 642's records plus same-OPD runs
       across pair boundaries; the guest runs the compacted list */
    {
        Opt o; fresh(o); mb_common(); dc_setup();
        dc_obj(0, 0, 0, 1, 0x24); dc_obj(1, 1, 0, 2, 0x30); dc_obj(2, 1, 1, 3, 0x40); dc_obj(3, 0, 0, 1, 0x60);
        dc_obj(4, 1, 0, 2, 0x18); dc_obj(5, 2, 0, 0, 0x50); dc_obj(6, 3, 0, 4, 0x33);
        const uint32_t T0 = dc_tex(0), T1 = dc_tex(1), T2 = dc_tex(2);
        dc_mat(0, 1, T0, T1); dc_mat(1, 2, T0, 0); dc_mat(3, 3, 0, T2); dc_mat(4, 4, T2, T2); dc_mat(5, 2, T0, 0); dc_mat(6, 5, T1, T1);
        const uint32_t W0 = dc_w(0, 0.5f, 0.25f, 0);
        const uint32_t A0 = dc_a(0, {{0, 4}, {4, 1}, {5, 2}}, 0x5, false, {W0}), A1 = dc_a(1, {{4, 3}, {0, 2}}, 0x3, true, {W0}),
                       A2 = dc_a(2, {{3, 4}}, 1, false, {W0});
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        const uint32_t B0 = dc_b(0, IA, false, 0), B1 = dc_b(1, IB, false, 0), B2 = dc_b(2, IC, true, 0);
        const std::vector<DcRec> v = {{OPD_TC, A0, B1}, {OPD_TA, A0, B0}, {OPD_TA, A1, B1}, {OPD_TB, A1, B0}, {OPD_TB, A0, B2},
                                      {OPD_TC, A1, B0}, {OPD_TC, A2, B2}, {OPD_TA, A2, B2}, {OPD_TB, A2, B1}};
        dc_pairs(v);
        ok &= mb_run(k++, 0x30, (uint32_t)v.size(), OPD_DC, func_007D623C, dc_pairs_model, DC_PAIRS);
    }
}