/*
 * R3_NATIVE: the far-depth-range tie wrappers (NATIVE_RE §14.3): bucket 6 0078D8E8 -> 007867A0 (pre-pass), 0x27 0078E028
 * -> 00788678 and 0x28 0078DC88 -> 0078BCCC (main pass). The three are instruction-identical but the call target, and
 * the same sequence as the shrub wrapper 00799248: VIEWPORT_HORIZONTAL / VERTICAL = size << [0x0078D8D8] | origin,
 * CLIP_MIN / MAX = [cfg2+0x48] / 1.0, VIEWPORT_OFFSET = origin + size * [0x0078D8E0] (vmaddfp with -0, vaddfp), z
 * [cfg2+0x48], SCALE = size * k, the y scale ^ [0x0078D8E4], z [0x0078D8DC] - [cfg2+0x48] (cfg2 = [[0x00F1F070]+0x10]:
 * x / y +0x20 / 0x24, w / h +0x30 / 0x34; vcfux: u32 -> f32 round to nearest). The restore after the call (clip
 * 0 / [cfg2+0x48]) follows the last draw and is not judged.
 * RE: wt\r3-native\scratch\dis_78d8e8.txt, dis_78e028.txt, dis_78dc88.txt.
 */
#include "r3_native_ncs.h"

namespace r3nv {

namespace {

inline float fu(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
inline uint32_t uf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

void far_range(Ncs& s)
{
    const uint32_t c2 = ld32(ld32(0x00F1F070u) + 0x10);
    const uint32_t x = ld32(c2 + 0x20), y = ld32(c2 + 0x24), w = ld32(c2 + 0x30), h = ld32(c2 + 0x34);
    const uint32_t sh = ld32(0x0078D8D8u) & 31, one = ld32(0x0078D8DCu), mz = ld32(c2 + 0x48);
    const float k = fu(ld32(0x0078D8E0u));
    s.reg[0x0A00] = w << sh | x;
    s.reg[0x0A04] = h << sh | y;
    s.reg[0x0394] = mz;
    s.reg[0x0398] = 0x3F800000u;
    const float sw = (float)w * k, sy = (float)h * k;
    s.reg[0x0A20] = uf((float)x + sw);
    s.reg[0x0A24] = uf((float)y + sy);
    s.reg[0x0A28] = mz;
    s.reg[0x0A2C] = 0;
    s.reg[0x0A30] = uf(sw);
    s.reg[0x0A34] = uf(sy) ^ ld32(0x0078D8E4u);
    s.reg[0x0A38] = uf(fu(one) - fu(mz));
    s.reg[0x0A3C] = 0;
}

} // namespace

bool tie_far_06(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s)
{
    far_range(s);
    return tie_prepass(ctx, bucket, recs, n, s);
}

bool tie_far_27(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s)
{
    far_range(s);
    return tie_main_23(ctx, bucket, recs, n, s);
}

bool tie_far_28(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s)
{
    far_range(s);
    return tie_main_24(ctx, bucket, recs, n, s);
}

} // namespace r3nv
