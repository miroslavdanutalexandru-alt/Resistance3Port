/* R3 NCS harness: the screen pixel-count queries 0073F32C, bucket 0x5A (NATIVE_RE §14.20, project\r3_native_squery.cpp),
 * frames 805-809. Included by ncs_harness.cpp at file scope; main() calls squery_frames(fresh, ok). On top of common():
 * the room chain (the side entries are carved below [0x012D70A4]), VP [0x00FE8420], FP [0x00FCABB0], unit 0's words
 * 0x012B28B4..0x012B28D0, the screen size 0x012B1F20 / 24, the color-mask flag [0x012B2B94], the report base
 * [0x00F243E0], the FP patch table 0x012B2A10 + 8 idx; records {-, idx, -, -} at RECS. */
enum : uint32_t { SQ_OPD = 0x00EF7AB8 };

static void sq_setup(uint32_t vpk, uint32_t ni, uint32_t fpk, uint32_t nslots, bool fp_zero, uint32_t w, uint32_t h,
                     uint32_t flag, uint32_t repbase, const std::vector<uint32_t>& idx)
{
    W32(0x012D7090, GCTX); W32(0x012B1FD8, 0);
    static const uint32_t ids[4] = {3, 17, 40, 41};
    W32(0x00FE8420, vpobj(vpk, ni, 1 + vpk % 4, ids));
    W32(0x00FCABB0, fpobj(fpk, nslots, fp_zero));
    for (uint32_t j = 0; j < 8; j++) W32(0x012B28B4 + 4 * j, 0x5A5A0000u ^ (0x01110111u * (j + 1)) ^ (vpk << 20) ^ (j == 1 && vpk != 2 ? 0x4000u : 0u));
    W32(0x012B1F20, w); W32(0x012B1F24, h);
    W32(0x00F243E0, repbase);
    for (uint32_t i = 0; i < 64; i++) { W32(0x012B2A10 + 8 * i, fbits(0.125f * i)); W32(0x012B2A14 + 8 * i, fbits(1.0f - 0.25f * i)); }
    W32(0x012B2B94, flag);   /* after the table: entry 48's second word aliases the flag (idx 48 unused) */
    for (size_t i = 0; i < idx.size(); i++) {
        const uint32_t r = RECS + 0x10 * (uint32_t)i;
        W32(r, 0x5A); W32(r + 4, idx[i]); W32(r + 8, 0xDEAD0000u + (uint32_t)i); W32(r + 0xC, SQ_OPD);
    }
}

template <class Fresh> static void squery_frames(Fresh fresh, bool& ok)
{
    uint32_t k = 805;
    /* 805: three records, FP with patch slots (ring copy: 08E4 unpredicted), color mask flag clear (0324 / 0370 = 0),
       VP 9 instructions (one 8-block + 1), 960x704 */
    {
        Opt o; fresh(o); sq_setup(1, 9, 2, 12, false, 960, 704, 0, 0x60, {0, 5, 63});
        ok &= run(k++, 0x5A, 3, SQ_OPD, func_0073F32C);
    }
    /* 806: two records, a plain FP (08E4 = [f+0xC]), flag bit 1 set (no 0324 / 0370 = 0), VP 16 instructions (two
       blocks, no remainder), sizes past 2^24 (vcfux rounds), report base below 0x4C (the index wraps) */
    {
        Opt o; fresh(o); sq_setup(2, 16, 3, 0, false, 0xFFFFFFFFu, 0x01000001u, 2, 0x10, {7, 7});
        ok &= run(k++, 0x5A, 2, SQ_OPD, func_0073F32C);
    }
    /* 807: one record, FP with 08E4 == 0 (ring copy without a patch), VP 3 instructions (remainder only), flag 0xFD */
    {
        Opt o; fresh(o); sq_setup(3, 3, 5, 0, true, 1280, 720, 0xFD, 0x1234, {2});
        ok &= run(k++, 0x5A, 1, SQ_OPD, func_0073F32C);
    }
    /* 808: no records (007E6AD8 only, no draw) */
    {
        Opt o; fresh(o); sq_setup(0, 4, 1, 0, false, 640, 360, 0, 0x60, {});
        ok &= run(k++, 0x5A, 0, SQ_OPD, func_0073F32C);
    }
    /* 809: five records, alternating flag-free FP, VP with 8 instructions (one block), zero screen size */
    {
        Opt o; fresh(o); sq_setup(4, 8, 4, 13, false, 0, 0, 0, 0x4C, {1, 2, 3, 4, 0x3F});
        ok &= run(k++, 0x5A, 5, SQ_OPD, func_0073F32C);
    }
}
