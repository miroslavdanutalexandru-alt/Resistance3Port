/* R3 NCS harness: the guppy sorted pass (NATIVE_RE §14.15, project\r3_native_guppy.cpp), frames 800-899. Included by
 * ncs_harness.cpp after ncs_harness_moby.inc (it reuses mb_common / mb_mesh / mb_inst / mb_run); main() calls
 * guppy_frames(fresh, ok). The run OPD is a synthetic {00727C5C, TOC}; the records are 0x20-byte pairs whose +0x1C
 * is a group OPD ({007D5500} = 0x00EF7D08 or a synthetic copy; 006E5780 = a foreign one). 00727C5C's bdnzctrl reaches
 * the harness's ps3_indirect_call, dispatched by gp_icall. */
enum : uint32_t {
    GP_OPD = 0x20003000, GP_OPD2 = 0x20003010, GP_OPDX = 0x20003020, GP_W = 0x20C00000, GP_L = 0x20C40000,
    GP_TINT = 0x20C80000, GP_TB = 0x20CC0000,
};

void func_00727C5C(ppu_context* ctx);
void func_007D5500(ppu_context* ctx);

static bool gp_icall(ppu_context* c)
{
    if ((uint32_t)c->ctr == 0x007D5500u) { func_007D5500(c); return true; }
    if ((uint32_t)c->ctr == 0x006E5780u) return true;    /* a bare blr */
    return false;
}

/* the guppy tables on top of mb_common(): VPs [0x00FE8400 + 4 * (0xAE..0xBB)], formats for mesh +0xD = 2, FPs
   [0x00FCAA40 + 4 * (0x1B2.. / 0x1E2 + lowb / 0x262 + lowb / 0x2C2)], material colours / +0x40 / +0x23 bit 4, unit 8's
   descriptor 0x012CAB30, 00761230's 0x012B2200, the flags [0x012CAB00], the stale sp+A0..AC */
static void gp_common(uint32_t flags = 0, float stale_a = 0.0f, uint32_t ring_every = 0)
{
    W32(GP_OPD, 0x00727C5Cu); W32(GP_OPD + 4, R32(0x00EF7D08 + 4));
    W32(GP_OPD2, 0x007D5500u); W32(GP_OPD2 + 4, R32(0x00EF7D08 + 4));
    W32(GP_OPDX, 0x006E5780u); W32(GP_OPDX + 4, R32(0x00EF7D08 + 4));
    static const uint32_t ids_a[2] = {30, 31}, ids_b[3] = {33, 34, 35}, ids_c[1] = {40};
    for (uint32_t i = 0; i < 14; i++)
        W32(0x00FE8400 + 4 * (0xAE + i), vpobj(8 + i, 3 + i % 4, 1 + i % 3, i % 3 == 0 ? ids_c : i % 3 == 1 ? ids_a : ids_b));
    W32(0x00CF5894, VATAB + 0x80); W32(0x00CF5890, 3);
    for (uint32_t j = 0; j < 3; j++) { W8(VATAB + 0x80 + 4 * j, j * 5 + 2); W8(VATAB + 0x81 + 4 * j, 2 + j); W8(VATAB + 0x82 + 4 * j, 2); W8(VATAB + 0x83 + 4 * j, 0x18 + 4 * j); }
    const auto fpk = [&](uint32_t k) { return fpobj(k, ring_every && k % ring_every == 0 ? 12 : 0, k % 7 == 3); };
    for (uint32_t i = 0; i < 0x10; i++) W32(0x00FCAA40 + 4 * (0x1B2 + i), fpk(30 + i));
    for (uint32_t l = 0; l < 0x80; l++) {
        W32(0x00FCAA40 + 4 * (0x1E2 + l), fpk(50 + l % 0x18));
        W32(0x00FCAA40 + 4 * (0x262 + l), fpk(80 + l % 0x10));
    }
    W32(0x00FCAA40 + 4 * 0x2C2, fpk(100));
    for (uint32_t m = 0; m < 10; m++) {
        const uint32_t a = MATS + m * 0x80;
        W32(a + 0x24, fbits(0.125f * m + 0.25f)); W32(a + 0x28, fbits(1.0f - 0.0625f * m)); W32(a + 0x2C, fbits(0.5f + 0.03125f * m));
        W32(a + 0x40, m % 4);
        W8(a + 0x23, (m & 2) | (m == 3 || m == 7 ? 0x10 : 0));
    }
    for (uint32_t w = 0; w < 8; w++) { W32(0x012CAB30 + 4 * w, 0x55550000u + w); W32(0x012B2200 + 4 * w, 0x66660000u + w); }
    for (uint32_t w = 0; w < 0x100; w++) W32(GP_TB + 4 * w, 0x77000000u + w * 0x10101u);
    W32(0x012CAB00, flags);
    const uint32_t sp = STACK - 0x90 - 0x1E0;
    for (uint32_t j = 0; j < 4; j++) W32(sp + 0xA0 + 4 * j, fbits(j == 3 ? stale_a : 0.2f + j));
    g_icall = gp_icall;
}

/* the mode (+0x25) / tint index (+0x28) bytes of an mb_mesh */
static uint32_t gp_mesh(uint32_t k, uint32_t mat, uint32_t nb, bool list, uint32_t md, uint32_t slot, uint32_t cnt0, uint32_t mode, uint32_t tint)
{
    const uint32_t m = mb_mesh(k, mat, nb, list, md, slot, cnt0);
    W8(m + 0x25, mode); W8(m + 0x28, tint);
    return m;
}

/* object k: +0 instance, +4 u16 (0x8000 viewport swap, 0x2000 FP set, 0x200 tint index), +8 tint table, +0xC unit 4,
   +0x18 skin, +0x1C light block (+0xC4 colour), +0x20 / +0x24 unit 7 / 15 bases, +0x2C c21.y scale, +0x30 / +0x3C */
struct GpObj { uint32_t inst, fl = 0; int32_t skin = -1; uint32_t light = 0; bool t20 = false, t24 = false; float f30 = -1.0f, f3c = -1.0f; };

static uint32_t gp_obj(uint32_t k, const GpObj& o)
{
    const uint32_t w = GP_W + k * 0x80, t = GP_TINT + k * 0x100;
    W32(w, o.inst);
    W16(w + 4, o.fl | 0x41);
    for (uint32_t j = 0; j < 16; j++) W32(t + 4 * j, fbits(0.5f + 0.0625f * j + 0.25f * k));
    W32(w + 8, t);
    W32(w + 0xC, texd(40 + k % 8));
    W32(w + 0x18, (uint32_t)o.skin);
    if (o.light) { W32(GP_L + k * 0x100 + 0xC4, o.light); W32(w + 0x1C, GP_L + k * 0x100); } else W32(w + 0x1C, 0);
    W32(w + 0x20, o.t20 ? GP_TB + k * 0x10 : 0);
    W32(w + 0x24, o.t24 ? GP_TB + 0x200 + k * 0x10 : 0);
    W32(w + 0x2C, fbits(1.5f - 0.25f * k));
    W32(w + 0x30, fbits(o.f30)); W32(w + 0x3C, fbits(o.f3c));
    return w;
}

struct GpRec { uint32_t mesh, lod, obj, lowb, alpha, opd = 0x00EF7D08; };

static void gp_pairs(const std::vector<GpRec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x20;
        W32(r, 0xDEAD0000u + (uint32_t)i);
        W32(r + 4, v[i].mesh | v[i].lod);
        W32(r + 8, v[i].obj);
        W32(r + 0xC, v[i].alpha << 8 | v[i].lowb);
        W32(r + 0x10, 0x3F800000u);
        W16(r + 0x14, 0x100 + (uint32_t)i); W16(r + 0x16, 0x200 + (uint32_t)i);
        W32(r + 0x18, 0);
        W32(r + 0x1C, v[i].opd);
    }
}

template <class Fresh> static void guppy_frames(Fresh fresh, bool& ok)
{
    uint32_t k = 800;
    /* 800: blend modes 0 / 2 / 1 (0314 / 0318, c[10].w nudged for mode 2), formats by mesh +0xD (0 / 1 / 2), the
       location bit, lowb 0 / 2 / 6 / 0x14 (units 7 / 15 with the W bases), alpha 0 (1.0) / 0x80 / 0x1FF, the tint
       (W +4 & 0x200 with mesh +0x28; material 3 skips it), a repeated colour (c[20] kept), material repeats */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0), MB = gp_mesh(1, 1, 3, true, 1, 2, 0x60, 2, 3),
                       MC = gp_mesh(2, 3, 0, false, 2, 3, 0x30, 1, 1), MD = gp_mesh(3, 4, 0, false, 0, 0, 0x200, 2, 2);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true), IC = mb_inst(2, true, true);
        GpObj a{IA}, b{IB}, c{IC};
        b.fl = 0x200; b.skin = 4; b.t20 = true;
        c.fl = 0x200; c.t20 = true; c.t24 = true;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(1, b), WC = gp_obj(2, c);
        gp_pairs({{MA, 0, WA, 0, 0}, {MA, 0, WA, 0, 0}, {MB, 0, WB, 2, 0x80}, {MC, 1, WC, 6, 0x1FF}, {MD, 0, WC, 0x14, 0},
                  {MB, 2, WA, 0, 0x80}, {MA, 0, WB, 2, 0}, {MC, 0, WC, 4, 0x40}, {MD, 3, WA, 0x11, 0}});
        ok &= mb_run(k++, 0x56, 18, GP_OPD, func_00727C5C);
    }
    /* 801: the light block: a colour word per object (sp+A0..AC, VP 0xB4 + d, FP 0x2C2, unit 8), an object without one
       after it (the slots keep the last colour), stale slots > 0 at the start (lit with the stale colour) */
    {
        Opt o; fresh(o); mb_common(); gp_common(0, 0.75f);
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0), MB = gp_mesh(1, 2, 2, true, 1, 2, 0x40, 2, 1);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, true);
        GpObj a{IA}, b{IB}, c{IA}, d{IB};
        b.light = 0x80FF4020u; c.light = 0x00102030u; d.t20 = true;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(1, b), WC = gp_obj(2, c), WD = gp_obj(3, d);
        gp_pairs({{MA, 0, WA, 0, 0}, {MB, 0, WB, 2, 0x10}, {MA, 1, WA, 0, 0}, {MB, 0, WC, 4, 0}, {MA, 0, WD, 2, 0x20},
                  {MB, 1, WB, 0, 0}});
        ok &= mb_run(k++, 0x56, 12, GP_OPD, func_00727C5C);
    }
    /* 802: the FP set (W +4 & 0x2000: 0x1B2 + 8 * r19 + 4 + 2 * (lowb & 0x10) + r21), W +0x30 / +0x3C off -1.0, the
       unchanged path (same FP / material, no unit 15: fp_program + unit 4 only), flags 3 at the start with unit 7
       bound in the context (released at the first record without units 7 / 15) */
    {
        Opt o; o.ring_fp = false; fresh(o); mb_common(); gp_common(3);
        const uint32_t MA = gp_mesh(0, 5, 0, false, 0, 1, 0x24, 1, 0), MB = gp_mesh(1, 6, 0, false, 1, 2, 0x30, 1, 0);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, false);
        GpObj a{IA}, b{IB}, c{IA}, d{IB}, e{IA};
        a.fl = 0x2000; b.fl = 0x2000; b.t20 = true; b.t24 = true; c.f30 = 0.5f; d.f3c = 2.0f; d.t20 = true; e.fl = 0x2000;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(1, b), WC = gp_obj(2, c), WD = gp_obj(3, d), WE = gp_obj(4, e);
        gp_pairs({{MA, 0, WA, 0, 0}, {MA, 0, WA, 0, 0}, {MA, 0, WE, 0, 0}, {MA, 1, WA, 0x10, 0}, {MB, 0, WB, 0x12, 0},
                  {MB, 0, WB, 2, 0}, {MB, 0, WD, 6, 0}, {MA, 0, WC, 0, 0}, {MA, 0, WC, 0, 0}, {MB, 0, WD, 6, 0},
                  {MB, 0, WD, 6, 0}, {MB, 0, WB, 2, 0}, {MA, 0, WA, 0, 0}});
        ok &= mb_run(k++, 0x56, 26, GP_OPD, func_00727C5C);
    }
    /* 803: three groups (OPD 0x00EF7D08, a copy {007D5500}, 0x00EF7D08 again): each call resets its caches and
       restores c[10] / 0A70 / 0310 / 183C / 1738; units 7 / 15 bound at the end of a group are released */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 2, 0), MB = gp_mesh(1, 1, 2, true, 1, 2, 0x50, 0, 2);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, false, true);
        GpObj a{IA}, b{IB};
        b.t20 = true; b.t24 = true; b.fl = 0x200;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(1, b);
        gp_pairs({{MA, 0, WA, 0, 0}, {MB, 0, WB, 6, 0x30}, {MB, 1, WB, 2, 0, GP_OPD2}, {MA, 0, WA, 0, 0x30, GP_OPD2},
                  {MA, 0, WB, 6, 0}, {MB, 0, WA, 0, 0}});
        ok &= mb_run(k++, 0x56, 12, GP_OPD, func_00727C5C);
    }
    /* 804: the viewport swap (W +4 & 0x8000, [cfg+0x14] and back, c[7]), a CPU-skinned segment, a segment cached by an
       earlier frame, ring FPs */
    {
        Opt o; fresh(o); mb_common(2); gp_common(0, 0.0f, 3);
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0), MB = gp_mesh(1, 1, 3, true, 1, 2, 0x50, 2, 1);
        const uint32_t IA = mb_inst(0, true, false), IB = mb_inst(1, true, true);
        uint32_t a2 = MB_OLDSEG;
        const auto put = [&](uint32_t v) { W32(a2, v); a2 += 4; };
        W32(MB_CACHE + 0 * 0x40 + 4 * 1, MB_OLDSEG | 0x80000000u);
        put(0x00141EFC); put(0x12); for (uint32_t w = 0; w < 4; w++) put(fbits(-9.0f - w));
        put(0x00341EFC); put(0x20); for (uint32_t w = 0; w < 12; w++) put(fbits(100.0f + w));
        put(0x00041738); put(0x01234560); put(0x0008181C); put(0x00765400); put(0x11); put(0x00020000);
        GpObj a{IA}, b{IB};
        a.fl = 0x8000; b.skin = 3; b.fl = 0x8200;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(1, b);
        gp_pairs({{MA, 0, WA, 0, 0}, {MB, 0, WB, 2, 0x40}, {MA, 1, WB, 0, 0}, {MB, 2, WA, 4, 0}});
        ok &= mb_run(k++, 0x56, 8, GP_OPD, func_00727C5C);
    }
    /* 805: a group of another OPD (006E5780): unsupported (not judged) */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0);
        const uint32_t WA = gp_obj(0, GpObj{mb_inst(0, true, false)});
        gp_pairs({{MA, 0, WA, 0, 0}, {MA, 0, WA, 0, 0, GP_OPDX}});
        ok &= mb_run(k++, 0x56, 4, GP_OPD, func_00727C5C);
    }
    /* 806: no records: 00727AC0 only */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        gp_pairs({});
        ok &= mb_run(k++, 0x56, 0, GP_OPD, func_00727C5C);
    }
    /* 807: an odd count (5: two pairs); LOD 7 (mesh +0x2C / +0x2E: the full 4-bit LOD field) */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 1, 0), MB = gp_mesh(1, 2, 0, false, 2, 2, 0x30, 2, 0);
        W16(MB + 0x2C, 0x17); W16(MB + 0x2E, 0x45);
        const uint32_t WA = gp_obj(0, GpObj{mb_inst(0, true, false)});
        gp_pairs({{MA, 0, WA, 0, 0}, {MB, 7, WA, 0, 0x7F}, {MA, 0, WA, 0, 0}});
        ok &= mb_run(k++, 0x56, 5, GP_OPD, func_00727C5C);
    }
    /* 808: FIFO room under 0x8000 bytes: the group loop stops before its first record (prologue / epilogue only) */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        W32(0x012D70A4, FIFO + 0x6000);
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0);
        const uint32_t WA = gp_obj(0, GpObj{mb_inst(0, true, false)});
        gp_pairs({{MA, 0, WA, 0, 0}, {MA, 0, WA, 0, 0}});
        ok &= mb_run(k++, 0x56, 4, GP_OPD, func_00727C5C);
    }
    /* 809: room just above 0x8000: unsupported */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        W32(0x012D70A4, FIFO + 0x9000);
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0);
        const uint32_t WA = gp_obj(0, GpObj{mb_inst(0, true, false)});
        gp_pairs({{MA, 0, WA, 0, 0}, {MA, 0, WA, 0, 0}, {MA, 0, WA, 0, 0}});
        ok &= mb_run(k++, 0x56, 6, GP_OPD, func_00727C5C);
    }
    /* 810-812: mode 2's epsilon loop: w = 3000 (1e-4 is under half an ulp: one doubling), 1e6 (several doublings),
       -0.5 (plain) */
    static const float ws[3] = {3000.0f, 1.0e6f, -0.5f};
    for (uint32_t j = 0; j < 3; j++) {
        Opt o; fresh(o); mb_common(); gp_common();
        W32(CFG2 + 0x180 + 0x38, fbits(ws[j]));
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 2, 0), MB = gp_mesh(1, 1, 0, false, 0, 2, 0x30, 0, 0);
        const uint32_t WA = gp_obj(0, GpObj{mb_inst(0, true, false)});
        gp_pairs({{MA, 0, WA, 0, 0}, {MB, 0, WA, 0, 0}, {MA, 0, WA, 0, 0}});
        ok &= mb_run(k++, 0x56, 6, GP_OPD, func_00727C5C);
    }
    /* 813: colours within 1e-4 of the previous (c[20] kept), one just over it, an alpha-only change; a light word with
       a zero alpha byte (sp+AC = 0: not lit) */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        const uint32_t MA = gp_mesh(0, 7, 0, false, 0, 1, 0x24, 0, 0), MB = gp_mesh(1, 3, 0, false, 1, 2, 0x30, 0, 0),
                       MC = gp_mesh(2, 8, 0, false, 1, 3, 0x30, 0, 0);
        W32(MATS + 3 * 0x80 + 0x24, fbits(1.0f)); W32(MATS + 3 * 0x80 + 0x28, fbits(1.0f)); W32(MATS + 3 * 0x80 + 0x2C, fbits(1.0f));
        W32(MATS + 7 * 0x80 + 0x24, fbits(1.00005f)); W32(MATS + 7 * 0x80 + 0x28, fbits(1.0f)); W32(MATS + 7 * 0x80 + 0x2C, fbits(1.00005f));
        W32(MATS + 8 * 0x80 + 0x24, fbits(1.0f)); W32(MATS + 8 * 0x80 + 0x28, fbits(1.0002f)); W32(MATS + 8 * 0x80 + 0x2C, fbits(1.0f));
        W8(MATS + 8 * 0x80 + 0x23, 0x10);
        GpObj a{mb_inst(0, true, false)}, b{mb_inst(1, true, false)};
        b.light = 0x00FFFFFFu;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(1, b);
        gp_pairs({{MB, 0, WA, 0, 0}, {MA, 0, WA, 0, 0}, {MB, 0, WB, 0, 0}, {MA, 0, WA, 0, 0}, {MC, 0, WA, 0, 0},
                  {MC, 0, WA, 0, 0x80}});
        ok &= mb_run(k++, 0x56, 12, GP_OPD, func_00727C5C);
    }
    /* 814: unit 15 released by an r21-only record (cache cleared) and re-bound to the same descriptor by the next one;
       objects 0 / 8 share unit 4 and unit 7, so only unit 15 changes */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0);
        const uint32_t IA = mb_inst(0, true, false);
        GpObj a{IA}, b{IA};
        a.t20 = true; a.t24 = true; b.t20 = true;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(8, b);
        W32(WB + 0x20, R32(WA + 0x20));
        gp_pairs({{MA, 0, WA, 2, 0}, {MA, 0, WB, 2, 0}, {MA, 0, WA, 2, 0}});
        ok &= mb_run(k++, 0x56, 6, GP_OPD, func_00727C5C);
    }
    /* 815: four one-record groups WA | WB | WA | WA (WA binds unit 7, WB has no t20; f30 / f3c at the cache default so
       only a fresh 007CFAB8 cache re-binds). Group 2's draw sees group 1's release (1AEC = 0, unit 7 not re-bound);
       group 4's first record is cache-equal to group 3's and re-binds unit 7 only because each group starts with fresh caches */
    {
        Opt o; fresh(o); mb_common(); gp_common();
        const uint32_t MA = gp_mesh(0, 0, 0, false, 0, 1, 0x24, 0, 0);
        const uint32_t IA = mb_inst(0, true, false);
        GpObj a{IA}, b{IA};
        a.t20 = true;
        const uint32_t WA = gp_obj(0, a), WB = gp_obj(1, b);
        gp_pairs({{MA, 0, WA, 2, 0}, {MA, 0, WB, 2, 0, GP_OPD2}, {MA, 0, WA, 2, 0}, {MA, 0, WA, 2, 0, GP_OPD2}});
        ok &= mb_run(k++, 0x56, 8, GP_OPD, func_00727C5C);
    }
    g_icall = nullptr;
}
