/* R3 NCS harness: the occlusion proxies 0074ED10, buckets 0x16 / 0x29 (NATIVE_RE §14.19, project\r3_native_occl.cpp),
 * frames 800-819. Included by ncs_harness.cpp at file scope; main() calls occl_frames(fresh, ok). On top of common():
 * the view's lists at B = 0x012B3400 (counts u16 B + 2v + 0x2C / 0x44 / 0x5C, pointers B + 4v + 0x34 / 0x4C / 0x64),
 * the draw globals B + 0x8C..0xAC, the report-index lists (B + 0x74 + 4v / B + 0x84 + 2v), the camera matrices
 * cam + 0x140 / 0x180 and position cam + 0x200 (cam = [[0x00F1F070] + 0x10] = CFG2), VP / FP / format table. */
enum : uint32_t { OC_B = 0x012B3400, OC_OPD = 0x00EF7AF0, OC_L1 = 0x20D00000, OC_L2 = 0x20D10000, OC_L3 = 0x20D20000,
                  OC_RIDX = 0x20D80000, OC_FMT = 0x20D90000 };

struct OcP1 { uint32_t idx, flags; float x, y, z, rad; };
struct OcP2 { uint32_t idx, flags; float base; };
struct OcP3 { uint32_t idx, flags, r1680, r181c, cnt; };

static void oc_setup(uint32_t v, uint32_t g8c, uint32_t g98, uint32_t ga4)
{
    const uint32_t cam = CFG2;
    for (uint32_t w = 0; w < 16; w++) {
        W32(cam + 0x140 + 4 * w, fbits(0.5f + w * 0.25f));
        W32(cam + 0x180 + 4 * w, fbits(w % 5 == 0 ? 1.0f : -0.125f * w));
    }
    W32(cam + 0x200, fbits(10.0f)); W32(cam + 0x204, fbits(2.0f)); W32(cam + 0x208, fbits(-4.0f)); W32(cam + 0x20C, fbits(1.0f));
    static const uint32_t ids[2] = {7, 9};
    W32(0x00FE843C, vpobj(2, 5, 2, ids));
    W32(0x00FCABF8, fpobj(4, 0, false));
    W32(0x00CF582C, OC_FMT); W32(0x00CF5828, 2);
    W8(OC_FMT, 0); W8(OC_FMT + 1, 2); W8(OC_FMT + 2, 3); W8(OC_FMT + 3, 0x0C);
    W8(OC_FMT + 4, 3); W8(OC_FMT + 5, 4); W8(OC_FMT + 6, 1); W8(OC_FMT + 7, 0x10);
    W32(0x012B1F20 + 0xB4, 0x1234);
    W32(OC_B + 0x74 + 4 * v, OC_RIDX); W16(OC_B + 0x84 + 2 * v, 3);
    W32(OC_B + 0x8C, g8c); W32(OC_B + 0x90, 0x80031000u); W32(OC_B + 0x94, 0x80044000u);
    W32(OC_B + 0x98, g98); W32(OC_B + 0x9C, 0x00052000u); W32(OC_B + 0xA0, 0x00066000u);
    W32(OC_B + 0xA4, ga4); W32(OC_B + 0xA8, 0x80077000u); W32(OC_B + 0xAC, 0x00088000u);
    W32(RECS, 0x16); W32(RECS + 4, v); W32(RECS + 0xC, OC_OPD);
}

static void oc_lists(uint32_t v, const std::vector<OcP1>& a, const std::vector<OcP2>& b, const std::vector<OcP3>& c)
{
    W16(OC_B + 0x2C + 2 * v, (uint32_t)a.size()); W32(OC_B + 0x34 + 4 * v, a.empty() ? 0 : OC_L1);
    W16(OC_B + 0x44 + 2 * v, (uint32_t)b.size()); W32(OC_B + 0x4C + 4 * v, b.empty() ? 0 : OC_L2);
    W16(OC_B + 0x5C + 2 * v, (uint32_t)c.size()); W32(OC_B + 0x64 + 4 * v, c.empty() ? 0 : OC_L3);
    for (size_t i = 0; i < a.size(); i++) {
        const uint32_t r = OC_L1 + 0x20 * (uint32_t)i;
        W32(r, a[i].idx); W32(r + 4, a[i].flags); W32(r + 8, 0xDEAD0000u + (uint32_t)i); W32(r + 0xC, 0);
        W32(r + 0x10, fbits(a[i].x)); W32(r + 0x14, fbits(a[i].y)); W32(r + 0x18, fbits(a[i].z)); W32(r + 0x1C, fbits(a[i].rad));
    }
    for (size_t i = 0; i < b.size(); i++) {
        const uint32_t r = OC_L2 + 0x40 * (uint32_t)i;
        for (uint32_t w = 0; w < 12; w++) W32(r + 4 * w, fbits(b[i].base + 0.75f * w - (w % 4 == 0 ? 3.0f : 0.0f)));
        W32(r + 0x30, b[i].idx); W32(r + 0x34, b[i].flags);
    }
    for (size_t i = 0; i < c.size(); i++) {
        const uint32_t r = OC_L3 + 0x14 * (uint32_t)i;
        W32(r, c[i].idx); W32(r + 4, c[i].flags); W32(r + 8, c[i].r1680); W32(r + 0xC, c[i].r181c); W32(r + 0x10, c[i].cnt);
    }
}

template <class Fresh> static void occl_frames(Fresh fresh, bool& ok)
{
    uint32_t k = 800;
    const float qn = std::numeric_limits<float>::quiet_NaN();
    /* 800: view 0, all three lists: inside / outside / on the boundary (d2 == r2: outside, fsel K2), cull toggles,
       M1 -> M2 -> M1 switches in list 2 (M2 last: c8..11 restored after), list 3 counts 300 / 5 / 256 */
    {
        Opt o; fresh(o); oc_setup(0, 20, 600, 36);
        oc_lists(0,
                 {{5, 0, 10.5f, 2.0f, -4.0f, 1.0f}, {6, 1, 40.0f, 2.0f, -4.0f, 0.5f}, {7, 1, 10.0f, 18.0f, -4.0f, 1.0f},
                  {0x0FFFFFFF, 0, 11.0f, 3.0f, -3.0f, 0.125f}, {9, 2, -100.0f, 0.0f, 0.0f, 2.0f}},
                 {{20, 0, 1.0f}, {21, 2, 2.0f}, {22, 3, -1.5f}, {23, 1, 0.25f}, {24, 2, 8.0f}},
                 {{30, 1, 0x00011000u, 0x80022000u, 300}, {31, 0, 0x80033000u, 0x00044000u, 5}, {32, 1, 0, 0x1FFFFFF0u, 256}});
        ok &= run(k++, 0x16, 1, OC_OPD, func_0074ED10);
    }
    /* 801: view 3, outside with [B+0x8C] = 0 (one word 0xFF000000: 256), inside with [B+0x98] = 0 (empty DRAW_INDEX
       packet), list 2 with [B+0xA4] = 0x101 (the index word wraps to 1) ending on M1, list 3 counts 0 / 0x200 / 1 */
    {
        Opt o; fresh(o); oc_setup(3, 0, 0, 0x101);
        oc_lists(3, {{1, 1, 10.0f, 2.0f, -4.0f, 4.0f}, {2, 1, 500.0f, 2.0f, -4.0f, 1.0f}},
                 {{40, 2, 3.0f}, {41, 0, 4.0f}},
                 {{50, 0, 0x00099000u, 0x000AA000u, 0}, {51, 1, 0x000BB000u, 0x800CC000u, 0x200}, {52, 0, 0x000DD000u, 0x000EE000u, 1}});
        ok &= run(k++, 0x29, 1, OC_OPD, func_0074ED10);
    }
    /* 802: view 1, list 1 only: NaN radius / position (outside, fsel NaN -> K1), negative radius, zero radius at the
       camera (d2 = 0 = r2: outside), infinite radius (inside) */
    {
        Opt o; fresh(o); oc_setup(1, 300, 9, 36);
        oc_lists(1, {{11, 0, 10.0f, 2.0f, -4.0f, qn}, {12, 0, qn, 2.0f, -4.0f, 1.0f}, {13, 1, 10.25f, 2.0f, -4.0f, -1.0f},
                     {14, 1, 10.0f, 2.0f, -4.0f, 0.0f}, {15, 0, 1e6f, 2.0f, -4.0f, std::numeric_limits<float>::infinity()}},
                 {}, {});
        ok &= run(k++, 0x16, 1, OC_OPD, func_0074ED10);
    }
    /* 803: view 2, list 2 only, every record flags & 2 (M2 from the first, restored after), all culled */
    {
        Opt o; fresh(o); oc_setup(2, 20, 600, 12);
        oc_lists(2, {}, {{60, 3, 1.0f}, {61, 3, 2.0f}, {62, 2, 5.0f}}, {});
        ok &= run(k++, 0x29, 1, OC_OPD, func_0074ED10);
    }
    /* 804: all lists empty (prologue / epilogue only, no draw) */
    {
        Opt o; fresh(o); oc_setup(0, 20, 600, 36);
        oc_lists(0, {}, {}, {});
        ok &= run(k++, 0x16, 1, OC_OPD, func_0074ED10);
    }
}
