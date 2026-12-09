# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$nl = "`r`n"
$muts = @(
    @('r3_native_tie.cpp', 's.cst_ea(36 + j, inst + 0x40', 's.cst_ea(32 + j, inst + 0x40', 'instance block c[36] -> c[32] (R2 slot)'),
    @('r3_native_tie.cpp', 'inst + 0x40 + 0x10 * j', 'inst + 0x30 + 0x10 * j', 'instance block source inst+0x40'),
    @('r3_native_tie.cpp', '(0x7Fu - (b & 0x7F)) << 24', '(0x7Fu - (b & 0x3F)) << 24', '031C alpha ref mask'),
    @('r3_native_tie.cpp', '0x901 - e6', '0x900 - e6', '1834 formula'),
    @('r3_native_tie.cpp', '((s4 - r1738) & 0x1FFFFFFFu)', '((s4 - r1738) & 0x0FFFFFFFu)', '1690 offset mask'),
    @('r3_native_tie.cpp', '(s4 & 0x80000000u) |', '(0u) |', '1690 location bit'),
    @('r3_native_tie.cpp', '((report << 4) + 0x1000u)', '((report << 4) + 0x1010u)', 'GET_REPORT value'),
    @('r3_native_tie.cpp', 'if (report) s.clr(1);', 'if (report) s.clr(0);', 'CLEAR_REPORT value'),
    @('r3_native_tie.cpp', 'ld16(mesh + 4) * 0x14', 'ld16(mesh + 4) * 0x10', '1738 stride'),
    @('r3_native_tie.cpp', 'fpbase = a2c ? 0x2E7u : 0x2D7u', 'fpbase = a2c ? 0x2D7u : 0x2D7u', 'A2C FP base 0x2E7'),
    @('r3_native_tie.cpp', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0011u;', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0001u;', 'A2C AA_CONTROL'),
    @('r3_native_tie.cpp', 'leaf_out(ctx, func_00762F34, meshes + 0x30, 0, 1, v);', 'leaf_out(ctx, func_00762F34, meshes + 0x20, 0, 1, v);', 'c19 source (lvx aligns, so +0x20 not +0x32)'),
    @('r3_native_tie.cpp', 'for (uint32_t j = 0; j < 3; j++) s.cst(25 + j', 'for (uint32_t j = 0; j < 2; j++) s.cst(25 + j', 'c25..27 row count'),
    @('r3_native_tie.cpp', 'const uint32_t cf = (ld8(mat + 0x23) & 2) == 0;', 'const uint32_t cf = (ld8(mat + 0x23) & 1) == 0;', '183C cull flag bit'),
    @('r3_native_tie.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'c22 order'),
    @('r3_native_tie.cpp', 's.cst(21, ld32(mat + 0x30), ld32(mat + 0x34), 0, 0);', 's.cst(21, ld32(mat + 0x30), ld32(mat + 0x30), 0, 0);', 'c21 contents'),
    @('r3_native_tie.cpp', '((flags | c8) + 0x4C) * 4', '((flags | c8) + 0x4D) * 4', 'VP table index'),
    @('r3_native_tie.cpp', 's.reg[0x1E98] = 0x01001000u;', 's.reg[0x1E98] = 0x01000000u;', 'prologue 1E98'),
    @('r3_native_tie.cpp', 'if (ld32(inst + 0xB4) != 0 && s.pl_cur < s.pl_end)', 'if (false && s.pl_cur < s.pl_end)', 'deferred leaf'),
    @('r3_native_tie.cpp', 's.reg[0x181C] = ib & 0x1FFFFFFFu;', 's.reg[0x181C] = ib & 0x0FFFFFFFu;', '181C index offset mask'),
    @('r3_native_tie.cpp', 's.cst_ea(17, 0x00F23A78u);', 's.cst_ea(17, 0x00F23A88u);', 'c17 source'),
    @('r3_native_tie.cpp', 'm >>= 1, mesh += 0x40) {', 'm >>= 1, mesh += 0x20) {', 'mesh stride (first loop)'),
    @('r3_native_tie.cpp', 'leaf_out(ctx, func_007BC720, inst + 0x80,', 'leaf_out(ctx, func_007BC720, inst + 0x90,', 'c25 source'),
    @('r3_native_tie.cpp', 'const bool a2c = ld32(recs + 0xC) & 1;', 'const bool a2c = false;', 'A2C variant'),
    @('r3_native_tie.cpp', 's.reg[0x0A70] = 1; s.reg[0x0A74] = 1;', 's.reg[0x0A70] = 1;', 'prologue 0A74 omitted (draw-0 completeness)'),
    @('r3_native_tie.cpp', 's.reg[0x0310] = 1; s.reg[0x0314] = 0x80030001u;', 's.reg[0x0314] = 0x80030001u;', 'prologue 0310 omitted (draw-0 completeness; c20 is re-set by the VP, so not used)'),
    @('r3_native_sky.cpp', 'static const uint32_t w[3] = {0xFF000000u, 0xFF000100u, 0x57000200u};', 'static const uint32_t w[3] = {0xFF000000u, 0xFF000100u, 0x56000200u};', 'sky: dome DRAW_ARRAYS count'),
    @('r3_native_sky.cpp', 's.draw_arrays(6, w, 3);', 's.draw_arrays(5, w, 3);', 'sky: dome primitive (strip)'),
    @('r3_native_sky.cpp', 's.formats(ld32(0x00CF584Cu), ld32(0x00CF5848u), 3);', 's.formats(ld32(0x00CF584Cu), ld32(0x00CF5848u), 7);', 'sky: dome vertex-array mask'),
    @('r3_native_sky.cpp', 's.reg[0x1680] = vb; s.reg[0x1684] = vb + 0x10;', 's.reg[0x1680] = vb; s.reg[0x1684] = vb + 0x14;', 'sky: dome 1684 offset'),
    @('r3_native_sky.cpp', 's.vp(ld32(VPTAB + 0x68));', 's.vp(ld32(VPTAB + 0x6C));', 'sky: dome VP'),
    @('r3_native_sky.cpp', 's.fp(ld32(FPTAB + 0x14C));', 's.fp(ld32(FPTAB + 0x150));', 'sky: dome FP'),
    @('r3_native_sky.cpp', 's.cst_ea(42, SKY + 0x90);', 's.cst_ea(42, SKY + 0xA0);', 'sky: dome c42 source'),
    @('r3_native_sky.cpp', 'for (uint32_t j = 0; j < 4; j++) s.cst_ea(32 + j, m + 16 * j);', 'for (uint32_t j = 0; j < 4; j++) s.cst_ea(36 + j, m + 16 * j);', 'sky: c32 block slot'),
    @('r3_native_sky.cpp', 's.reg[0x0310] = 1; s.reg[0x0314] = 0x302u; s.reg[0x0318] = 0x03030303u;', 's.reg[0x0310] = 1; s.reg[0x0314] = 0x302u; s.reg[0x0318] = 0x03030301u;', 'sky: clouds blend dfactor'),
    @('r3_native_sky.cpp', 'c2.gpr[5] = SKY + (h ? 0x40 : 0x28);', 'c2.gpr[5] = SKY + (h ? 0x28 : 0x40);', 'sky: clouds layer order (c36 / c39)'),
    @('r3_native_sky.cpp', 'c2.gpr[6] = dat + (h ? 0x7C : 0x60);', 'c2.gpr[6] = dat + (h ? 0x80 : 0x60);', 'sky: clouds layer-B params'),
    @('r3_native_sky.cpp', 'fp = ld32(FPTAB + 0x150);', 'fp = ld32(FPTAB + 0x154);', 'sky: clouds blend FP'),
    @('r3_native_sky.cpp', 's.reg[0x1688] = vb + 0x14;', 's.reg[0x1688] = vb + 0x18;', 'sky: clouds 1688 offset'),
    @('r3_native_sky.cpp', 's.reg[0x0314] = add ? 0x03020000u : 0x302u;', 's.reg[0x0314] = add ? 0x302u : 0x302u;', 'sky: additive items blend sfactor'),
    @('r3_native_sky.cpp', 's.reg[0x1680] = v; s.reg[0x1684] = v + 8;', 's.reg[0x1680] = v; s.reg[0x1684] = v + 4;', 'sky: items 1684 offset'),
    @('r3_native_sky.cpp', 's.reg[0x1820] = ib >> 31 | 0x10u;', 's.reg[0x1820] = 0x10u;', 'sky: items index location bit'),
    @('r3_native_sky.cpp', 'const uint32_t skyfp = ld32(FPTAB + (add ? 0x15C : 0x158));', 'const uint32_t skyfp = ld32(FPTAB + (add ? 0x158 : 0x158));', 'sky: additive items FP'),
    @('r3_native_sky.cpp', 'if (t8 && s.tex[8]) { s.reg[0x1B0C] = 0; s.tex[8] = 0; }', '', 'sky: unit 8 disable after an item-FP draw'),
    @('r3_native_sky.cpp', 'if (t9 && s.tex[9]) { s.reg[0x1B2C] = 0; s.tex[9] = 0; }', 'if (t9 && s.tex[9]) { s.reg[0x1B2C] = 1; s.tex[9] = 0; }', 'sky: unit 9 disable value'),
    @('r3_native_sky.cpp', 's.draw(ld32(it), ld16(it + 4), false);', 's.draw(ld32(it), ld16(it + 6), false);', 'sky: item index count u16 +4'),
    @('r3_native_sky.cpp', 'c2.gpr[4] = it + 0x28;', 'c2.gpr[4] = it + 0x20;', 'sky: item FP key +0x28'),
    @('r3_native_misc.cpp', 'for (uint32_t j = 0; j < 32; j++) s.cst_ea(52 + j, 0x012C5930u + 16 * j);', 'for (uint32_t j = 0; j < 31; j++) s.cst_ea(52 + j, 0x012C5930u + 16 * j);', 'fixed: c52..83 row count'),
    @('r3_native_misc.cpp', 's.cst(45, 0x38000000u, 0x3A800000u, 0x3D000000u, 0x3A800000u);', 's.cst(45, 0x38000000u, 0x3A800000u, 0x3D000000u, 0x3D000000u);', 'fixed: c45'),
    @('r3_native_misc.cpp', 's.reg[0x0304] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 0;', 's.reg[0x0304] = 0; s.reg[0x0A74] = 0; s.reg[0x0310] = 0;', 'fixed: 0A74 prologue (first match = 0xB)'),
    @('r3_native_misc.cpp', '(cond ? 0x92u : 0x94u)', '(cond ? 0x94u : 0x94u)', 'fixed: 0x40 VP table base 0x92'),
    @('r3_native_misc.cpp', '(cond ? 0x92u : 0x94u) + ((r >> 8) & 1)', '(cond ? 0x92u : 0x94u) + ((r >> 9) & 1)', 'fixed: VP select bit 8'),
    @('r3_native_misc.cpp', 's.reg[0x1684] = ld32(p) + 8;', 's.reg[0x1684] = ld32(p) + 0xC;', 'fixed: 1684 offset'),
    @('r3_native_misc.cpp', 's.reg[0x1820] = ld32(p + 4) >> 31 | 0x10u;', 's.reg[0x1820] = 0x10u;', 'fixed: index location bit'),
    @('r3_native_misc.cpp', 's.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0;', 's.reg[0x183C] = (ld8(mat + 0x23) & 1) == 0;', 'fixed: 183C cull bit'),
    @('r3_native_misc.cpp', 'const uint32_t cnt = ld32(p + 8), f1 = fq(ld32(p + 0x10));', 'const uint32_t cnt = ld32(p + 8), f1 = ld32(p + 0x10);', 'fixed: f1 SNaN quieting'),
    @('r3_native_misc.cpp', 's.cst(50, f1, 0, 0, fq(ld32(in + 4)));', 's.cst(50, f1, 0, 0, ld32(in + 4));', 'fixed: w SNaN quieting'),
    @('r3_native_misc.cpp', 'const uint32_t idx = k < lim ? base + k : 0u;', 'const uint32_t idx = k <= lim ? base + k : 0u;', 'fixed: report limit'),
    @('r3_native_misc.cpp', 'if (idx) s.rep(((idx << 4) + 0x1000u) | 0x01000000u);', 'if (idx) s.rep(((idx << 4) + 0x1000u));', 'fixed: GET_REPORT type bit'),
    @('r3_native_misc.cpp', 'if (idx) s.clr(1);', '', 'fixed: CLEAR_REPORT before a reported draw'),
    @('r3_native_misc.cpp', 'if (cond) s.reg[0x1688] = ld32(mtx + 0x2C);', 'if (cond) s.reg[0x1688] = ld32(mtx + 0x28);', 'fixed: 0x40 1688 from mtx+0x2C'),
    @('r3_native_misc.cpp', '0x02000000u | ((idx << 4) + 0x1000u) : 0x01001000u;', '0x02000000u | ((idx << 4) + 0x1000u) : 0x02001000u;', 'fixed: 0x40 1E98 for no report'),
    @('r3_native_misc.cpp', 'for (uint32_t j = 0; j < 3; j++) s.cst_ea(25 + j, m0 + 16 * j);', 'for (uint32_t j = 0; j < 3; j++) s.cst_ea(26 + j, m0 + 16 * j);', 'fixed: c25..27 slot'),
    @('r3_native_misc.cpp', 's.fp(ld32(FPTAB + 0xBF4));', 's.fp(ld32(FPTAB + 0xB58));', 'fixed: 0xB FP'),
    @('r3_native_misc.cpp', 'if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }', 'if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 1; }', 'fixed: 0x40 gated 0A70'),
    @('r3_native_misc.cpp', 's.formats(ld32(0x00CF58D4u), ld32(0x00CF58D0u), ~0u);', 's.formats(ld32(0x00CF58D4u), ld32(0x00CF58D0u), 3);', 'fixed: 0x40 vertex-array mask'),
    @('r3_native_misc.cpp', 's.cst_ea(51, out);', 's.cst_ea(51, out + 0x10);', 'fixed: 0x40 c51 = the first output'),
    @('r3_native_misc.cpp', 'k0 += ni;', 'k0 += ni - 1;', 'fixed: report index k0 accumulation'),
    @('r3_native_misc.cpp', 's.reg[0x030C] = 0x80;', 's.reg[0x030C] = 0x81;', 'list: 030C prologue'),
    @('r3_native_misc.cpp', 's.reg[0x1684] = vb + 6;', 's.reg[0x1684] = vb + 4;', 'list: 1684 offset'),
    @('r3_native_misc.cpp', 's.reg[0x1FF8] = ld8(mat + 0x24);', 's.reg[0x1FF8] = ld8(mat + 0x25);', 'list: 1FF8 = mat.b24'),
    @('r3_native_misc.cpp', 's.cst_ea(80 + j, obj + 16 * j);', 's.cst_ea(80 + j, obj + 16 * j + 4);', 'list: c80..82 source'),
    @('r3_native_misc.cpp', 's.cst_ea(88 + j, dat + 0x60 + 16 * j);', 's.cst_ea(88 + j, dat + 0x50 + 16 * j);', 'list: c88..92 source'),
    @('r3_native_misc.cpp', 'b25 == 0x7F || b25 == 0x80 || (', 'b25 == 0x7F || (', 'list: static rows for b25 0x80'),
    @('r3_native_misc.cpp', 's.reg[0x1688] = vb + 0xA;', 's.reg[0x1688] = vb + 0xC;', 'list: 1688 offset'),
    @('r3_native_misc.cpp', 'ld32(obj + 0x3C) == frame)', 'ld32(obj + 0x3C) != frame)', 'list: frame stamp check'),
    @('r3_native_misc.cpp', '((cnt & 0xFF) - 1) << 24', '(cnt & 0xFF) << 24', 'list: draw remainder count'),
    @('r3_native_misc.cpp', 's.reg[0x168C] = ld32(obj + 0x54);', 's.reg[0x168C] = ld32(obj + 0x50);', 'list: 168C = obj[0x54]'),
    @('r3_native_misc.cpp', 'f_fma((double)(int64_t)i, f25, f23)', 'f_fma((double)(int64_t)i, f23, f25)', 'list: wave phase fma'),
    @('r3_native_misc.cpp', 'f_rsp(f_rsp(f3) >= 0.0 ? f23 : f1)', 'f_rsp(f_rsp(f3) >= 0.0 ? f1 : f23)', 'list: wave fsel clamp'),
    @('r3_native_misc.cpp', 'o[5] = fq(ld32(loc + 0xA4));', 'o[5] = fq(ld32(loc + 0xA8));', 'list: wave row matrix pick'),
    @('r3_native_misc.cpp', 'formats6(s, ld32(0x00CF5904u), ld32(0x00CF5900u), ~0u);', 'formats6(s, ld32(0x00CF5904u), ld32(0x00CF5900u), 1u);', 'list: format mask'),
    @('r3_native_misc.cpp', '(uint32_t)ld8(e + 4) << 16', '(uint32_t)ld8(e + 4) << 12', 'list: formats6 byte 4'),
    @('r3_native_misc.cpp', 's.reg[0x1FC0] = freq;', 's.reg[0x1FC0] = 0;', 'list: formats6 1FC0 dividers'),
    @('r3_native_misc.cpp', 's.vp(ld32(VPTAB + 0x260));', 's.vp(ld32(VPTAB + 0x264));', 'list: VP slot'),
    @('r3_native_misc.cpp', 's.reg[0x183C] = 0;', 's.reg[0x183C] = 1;', 'list: 183C prologue'),
    @('r3_native_misc.cpp', '0x03020302u : 0x302u', '0x302u : 0x03020302u', 'particles: 0314 blend branch'),
    @('r3_native_misc.cpp', 's.reg[0x0310] = 1; s.reg[0x0320] = 0x80068006u;', 's.reg[0x0310] = 1; s.reg[0x0320] = 0x80068007u;', 'particles: 0320'),
    @('r3_native_misc.cpp', 's.reg[0x1680] = (vb - base) | 0x80000000u;', 's.reg[0x1680] = vb | 0x80000000u;', 'particles: 1680 io base'),
    @('r3_native_misc.cpp', '(vb + 0x10 - base)', '(vb + 0x14 - base)', 'particles: 1684 offset'),
    @('r3_native_misc.cpp', 's.reg[0x1688] = (ld32(obj + 0x4C) - base)', 's.reg[0x1688] = (ld32(obj + 0x50) - base)', 'particles: 1688 = obj[0x4C]'),
    @('r3_native_misc.cpp', 's.cst_ea(32, obj + 0x30);', 's.cst_ea(32, obj + 0x40);', 'particles: c32 source'),
    @('r3_native_misc.cpp', 's.cst_ea(34 + 5 * j + m', 's.cst_ea(34 + 5 * passed + m', 'particles: light slot by entry index'),
    @('r3_native_misc.cpp', 'if (ld32(L + 0x40) & 1) continue;', 'if (ld32(L + 0x40) & 2) continue;', 'particles: light flag skip'),
    @('r3_native_misc.cpp', 'passed < 10;', 'passed < 11;', 'particles: 10-light cap'),
    @('r3_native_misc.cpp', 's.cst(33, pb, 0, 0, 0);', 's.cst(33, pb, pb, 0, 0);', 'particles: c33 count'),
    @('r3_native_misc.cpp', 's.reg[0x1748] = 0x41042;', 's.reg[0x1748] = 0x42042;', 'particles: 1748 format'),
    @('r3_native_misc.cpp', 'const uint32_t cnt = 4 * q;', 'const uint32_t cnt = 4 * q + 4;', 'particles: draw count 4q'),
    @('r3_native_misc.cpp', 's.reg[0x1DAC] = 0; s.reg[0x183C] = 1;', 's.reg[0x183C] = 1;', 'particles: per-record epilogue 1DAC'),
    @('r3_native_misc.cpp', 'if (!(uint32_t)c.gpr[3]) continue;', 'if (false) continue;', 'particles: frustum light test'),
    @('r3_native_misc.cpp', 'c.fpr[1] = lfs(L + 0xC + 0x10 * m);', 'c.fpr[1] = lfs(L + 0x10 * m);', 'particles: light row scale'),
    @('r3_native_misc.cpp', 'if (!tex) continue;', 'if (!tex) {}', 'particles: texture-0 record skip'),
    # tie main pass (r3_native_tie_main.cpp, frames 100-106)
    @('r3_native_tie_main.cpp', 's.cst_ea(36 + j, inst + 0x40 + 0x10 * j)', 's.cst_ea(32 + j, inst + 0x40 + 0x10 * j)', 'main: instance block c[36] -> c[32]'),
    @('r3_native_tie_main.cpp', 'for (uint32_t j = 0; j < 7; j++) s.cst_ea(36 + j', 'for (uint32_t j = 0; j < 6; j++) s.cst_ea(36 + j', 'main: c[36..42] count'),
    @('r3_native_tie_main.cpp', 's.cst_ea(17, inst + 0xC0);', 's.cst_ea(17, inst + 0xD0);', 'main: c17 source inst+0xC0'),
    @('r3_native_tie_main.cpp', 's.cst(19, v[0], v[1], v[2], v[3]);', 's.cst(18, v[0], v[1], v[2], v[3]);', 'main: c19 slot'),
    @('r3_native_tie_main.cpp', 's.cst(4, ld32(buf + 8),', 's.cst(4, ld32(buf + 0xC),', 'main: c4 (00783868) words'),
    @('r3_native_tie_main.cpp', '(r ? 0x02000000u : 0x01000000u)', '(r ? 0x01000000u : 0x01000000u)', 'main: 1E98 mode'),
    @('r3_native_tie_main.cpp', '((r << 4) + 0x1000u)', '((r << 4) + 0x1010u)', 'main: 1E98 report offset'),
    @('r3_native_tie_main.cpp', 'idx < ld32(0x012C8D20u)', 'idx <= ld32(0x012C8D20u)', 'main: report range'),
    @('r3_native_tie_main.cpp', 's.reg[0x1834] = 0x901 - ld16(r.inst + 0xE6);', 's.reg[0x1834] = 0x900 - ld16(r.inst + 0xE6);', 'main: 1834 formula'),
    @('r3_native_tie_main.cpp', 's.call(1); s.formats', 's.call(0); s.formats', 'main 0x23: CALL block 1 for flags & 2 == 0'),
    @('r3_native_tie_main.cpp', 's.call(key ? 3 : 2);', 's.call(key ? 2 : 3);', 'main 0x24: CALL block by mat2 key'),
    @('r3_native_tie_main.cpp', 'ld32(0x00CF586Cu), ld32(0x00CF5868u)', 'ld32(0x00CF5864u), ld32(0x00CF5860u)', 'main 0x23: formats table (flags & 2 == 0)'),
    @('r3_native_tie_main.cpp', 'ld32(0x00CF585Cu), ld32(0x00CF5858u)', 'ld32(0x00CF5864u), ld32(0x00CF5860u)', 'main 0x24: formats table (no mat2)'),
    @('r3_native_tie_main.cpp', 'k = (w0c >> 2) & 7;', 'k = (w0c >> 1) & 7;', 'main: packet index'),
    @('r3_native_tie_main.cpp', 'base = v == 0 ? 0x132u', 'base = v == 0 ? 0x133u', 'main: 00784F10 FP base'),
    @('r3_native_tie_main.cpp', ': v == 1 ? 0xB2u : 0x1C2u', ': v == 1 ? 0xB3u : 0x1C2u', 'main: 007848A8 FP base'),
    @('r3_native_tie_main.cpp', ': v == 1 ? 0xB2u : 0x1C2u', ': v == 1 ? 0xB2u : 0x1C3u', 'main: 00785528 FP base'),
    @('r3_native_tie_main.cpp', 'if (v == 2 && fp == 0)', 'if (false && fp == 0)', 'main: 00785528 FP-0 fallback'),
    @('r3_native_tie_main.cpp', 'mat2id != 0xFFFF ? 0x40u : 0u', 'mat2id != 0xFFFF ? 0x20u : 0u', 'main: FP mat2 select bit'),
    @('r3_native_tie_main.cpp', 'fmul_bits(ld32(mat + 0x34), ld32(inst + 0xF4))', 'ld32(mat + 0x34)', 'main: c21.y fade product'),
    @('r3_native_tie_main.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'main: c22 order'),
    @('r3_native_tie_main.cpp', 's.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0;', 's.reg[0x183C] = (ld8(mat + 0x23) & 1) == 0;', 'main: 183C cull bit'),
    # equivalent, dropped: mat2 FP re-select on an FP change (b is already set by fp0 != fp); 1AEC = 0 unp (tex[7] != 0 means texture(7) already set unp earlier in the run, and the oracle's unp is per run)
    @('r3_native_tie_main.cpp', 'ld16(inst + 0xE4) == 0xFFFF ?', 'ld16(inst + 0xE4) != 0xFFFF ?', 'main: 007844CC index kind'),
    @('r3_native_tie_main.cpp', 'if (mode == 1) s4 = ld32(inst + 0xD8)', 'if (mode == 1) s4 = ld32(inst + 0xD0)', 'main: 1690 stream (mode 1)'),
    @('r3_native_tie_main.cpp', 's4 = ld32(inst + 0xD0) + i4;', 's4 = ld32(inst + 0xD8) + i4;', 'main: 1690 stream (007844CC)'),
    @('r3_native_tie_main.cpp', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 0);', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 1);', 'main 0x24: no 1690 without mat2'),
    @('r3_native_tie_main.cpp', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 2);', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 1);', 'main 0x23: 007844CC loop'),
    @('r3_native_tie_main.cpp', '* 0x14) & 0x7FFFFFFFu;', '* 0x10) & 0x7FFFFFFFu;', 'main: 1738 stride'),
    @('r3_native_tie_main.cpp', 'if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }', 'if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 1; }', 'main: gate 0A70'),
    @('r3_native_tie_main.cpp', 'else s.reg[0x0A70] = 1;', 'else s.reg[0x0A70] = 0;', 'main: gate closed 0A70'),
    @('r3_native_tie_main.cpp', 'if (r.flags & 8) { s.unsupported = true; return false; }', 'if (false) { s.unsupported = true; return false; }', 'main 0x23: flags & 8 (00787798) unsupported'),
    @('r3_native_ncs.h', 'const uint32_t m = ni ? m0 : m0 + 4 * j', 'const uint32_t m = m0 + 4 * j', 'CALL block: non-incrementing packets'),
    @('r3_native_ncs.h', 'const uint32_t x = cload * 4 + (m - 0x1F00) / 4;', 'const uint32_t x = cload * 4 + (m - 0x1F00) / 8;', 'CALL block: constant word index'),
    @('r3_native_ncs.h', '{ cload = v; cload_ok = true; continue; }', '{ cload = v + 1; cload_ok = true; continue; }', 'CALL block: 1EFC cursor'),
    @('r3_native_ncs.h', 'words(ld32(entry) + 4 * (uint32_t)ld16(entry + 4), 4096, true);', 'words(ld32(entry) + 2 * (uint32_t)ld16(entry + 4), 4096, true);', 'CALL block: code offset in words'),
    @('r3_native_ncs.h', 'words(ld32(vp_cur) + k * 0x20, 7, false);', 'words(ld32(vp_cur) + k * 0x1C, 7, false);', 'packet stride 0x20'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A00] = w << sh | x;', 's.reg[0x0A00] = w << (sh - 1) | x;', 'far: viewport shift [0x0078D8D8] (16 in the image)'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A04] = h << sh | y;', 's.reg[0x0A04] = h << sh | x;', 'far: viewport y origin'),
    @('r3_native_tie_far.cpp', 's.reg[0x0394] = mz;', 's.reg[0x0394] = 0;', 'far: clip min'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A20] = uf((float)x + sw);', 's.reg[0x0A20] = uf(sw);', 'far: offset origin'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A34] = uf(sy) ^ ld32(0x0078D8E4u);', 's.reg[0x0A34] = uf(sy);', 'far: y scale sign'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A38] = uf(fu(one) - fu(mz));', 's.reg[0x0A38] = uf(fu(one));', 'far: z scale'),
    @('r3_native_tie_far.cpp', '    s.reg[0x0A3C] = 0;', '', 'far: 0A3C omitted (draw-0 completeness)'),
    @('r3_native_tie_far.cpp', 'return tie_main_24(ctx, bucket, recs, n, s);', 'return tie_main_23(ctx, bucket, recs, n, s);', 'far 0x28: target 0078BCCC'),
    # blended ties 0x3A / 0x3B (00789E58 / 0078C500); $nl patterns span lines. Equivalent / oracle-blind, dropped: eps tripled (any e in
    # (ulp/2, 1.5 ulp] rounds to w - 1 ulp); fnmsubs single rounding (with single inputs the double sum is exact or far from a single
    # tie); 0x3B NaN alpha writes (the fade is never NaN); 00783948 re-emit (same 08E4 value); units 13 / 6 / 4 (texture writes are
    # UNPREDICTED); 0x3B mesh loop with 1690 (a register the guest never writes in the run is inherited, not judged)
    # alpha-test ties 0x3F (0078B400). Dropped: unit 0 = material +4 (texture writes are UNPREDICTED)
    @('r3_native_tie_main.cpp', 'r == w; j++)', 'false; j++)', 'blend: c[10] eps loop'),
    @('r3_native_tie_main.cpp', 'f32(ld32(cfg + 0x1B8))', 'f32(ld32(cfg + 0x1A8))', 'blend: c[10].w source'),
    @('r3_native_tie_main.cpp', 'ld32(cfg + 0x188), ld32(cfg + 0x198)', 'ld32(cfg + 0x198), ld32(cfg + 0x188)', 'blend: c[10] xy order'),
    @('r3_native_tie_main.cpp', 'q >= 0 ? (double)q : d18', '(double)q', 'blend: fade a-path clamp at D18'),
    @('r3_native_tie_main.cpp', '(fa - dist) / (fa * k8)', '(fa - dist) / fa', 'blend: fade a-path scale K8'),
    @('r3_native_tie_main.cpp', 'fnmsubs(fb, f32(ld32(POOL3A + 0x10)), dist)', 'fnmsubs(fb, f32(ld32(POOL3A + 8)), dist)', 'blend: fade b-path K10'),
    @('r3_native_tie_main.cpp', 'x >= 0 ? (double)x : d18', '(double)x', 'blend: fade b-path low clamp'),
    @('r3_native_tie_main.cpp', 'z >= 0 ? d20 : (double)y', '(double)y', 'blend: fade b-path high clamp'),
    @('r3_native_tie_main.cpp', 'ld32(rec + 0xC) & 0x100), false', 'ld32(rec + 0xC) & 0x200), false', 'blend 0x3A: fade bit 0x100'),
    @('r3_native_tie_main.cpp', 'th = f32(ld32(POOL3A + 0xC))', 'th = f32(ld32(POOL3A + 4))', 'blend: alpha threshold'),
    @('r3_native_tie_main.cpp', '        prev = al;', '', 'blend: alpha tracker update'),
    @('r3_native_tie_main.cpp', '(blend ? 0x20u : 0u)', '(blend ? 0x10u : 0u)', 'blend: FP index bit 0x20'),
    @('r3_native_tie_main.cpp', 's.reg[0x0310] = 1;', 's.reg[0x0310] = 0;', 'blend: 0310 enable'),
    @('r3_native_tie_main.cpp', 's.reg[0x0314] = 0x302;', 's.reg[0x0314] = 0x303;', 'blend: 0314 sfactor'),
    @('r3_native_tie_main.cpp', 's.reg[0x0318] = 0x03030303u;', 's.reg[0x0318] = 0x03020302u;', 'blend: 0318 dfactor'),
    @('r3_native_tie_main.cpp', 's.reg[0x0A70] = 0; s.reg[0x0310]', 's.reg[0x0A70] = 1; s.reg[0x0310]', 'blend: 0A70'),
    @('r3_native_tie_main.cpp', "{$nl    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u;", "{$nl    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000004u;", 'blend: 1684'),
    @('r3_native_tie_main.cpp', 'material(s, t, 1, r.inst, r.matid, 0xFFFF,', 'material(s, t, 1, r.inst, r.matid, r.mat2id,', 'blend 0x3A: mat2 forced 0xFFFF'),
    @('r3_native_tie_main.cpp', 'material(s, t, 1, r.inst, r.matid, 0xFFFF', 'material(s, t, 2, r.inst, r.matid, 0xFFFF', 'blend 0x3A: 007848A8 variant'),
    @('r3_native_tie_main.cpp', "return false; }$nl            if (r.flags & 2) { s.call(0);", "return false; }$nl            if (r.flags & 2) { s.call(1);", 'blend 0x3A: CALL 0 for flags & 2'),
    @('r3_native_tie_main.cpp', "if (r.flags & 8) { s.unsupported = true; return false; }$nl            if (r.flags & 2) { s.call(0);", "if (false) { s.unsupported = true; return false; }$nl            if (r.flags & 2) { s.call(0);", 'blend 0x3A: flags & 8 unsupported'),
    @('r3_native_tie_main.cpp', "0x901 - ld16(r.inst + 0xE6);$nl        instance(ctx, s, r.inst, r.m0);$nl        s.packet(r.k);$nl        c4(ctx, s, r.inst);$nl        alpha(", "0x900 - ld16(r.inst + 0xE6);$nl        instance(ctx, s, r.inst, r.m0);$nl        s.packet(r.k);$nl        c4(ctx, s, r.inst);$nl        alpha(", 'blend 0x3A: 1834'),
    @('r3_native_tie_main.cpp', "r.lm, true);$nl            meshes(s, r.m0, r.mask, r.lod, r.inst, 1);", "r.lm, true);$nl            meshes(s, r.m0, r.mask, r.lod, r.inst, 2);", 'blend 0x3A: inline mesh loop (1690)'),
    @('r3_native_tie_main.cpp', "ld32(0x00CF5858u), 0xFFFFFFFFu);$nl    s.call(2);", "ld32(0x00CF5868u), 0xFFFFFFFFu);$nl    s.call(2);", 'blend 0x3B: formats 0x00CF5858'),
    @('r3_native_tie_main.cpp', "0xFFFFFFFFu);$nl    s.call(2);", "0xFFFFFFFFu);$nl    s.call(1);", 'blend 0x3B: CALL 2'),
    @('r3_native_tie_main.cpp', 's.vp(ld32(0x00FE84ACu));', 's.vp(ld32(0x00FE84B0u));', 'alpha-test 0x3F: VP 0x00FE84AC'),
    @('r3_native_tie_main.cpp', 's.fp(ld32(0x00FCAD00u));', 's.fp(ld32(0x00FCAD04u));', 'alpha-test 0x3F: FP 0x00FCAD00'),
    @('r3_native_tie_main.cpp', 'ld32(0x00CF5858u), 3);', 'ld32(0x00CF5858u), 7);', 'alpha-test 0x3F: formats mask 3'),
    @('r3_native_tie_main.cpp', 's.reg[0x1834] = 0x901 - e6;', 's.reg[0x1834] = 0x900 - e6;', 'alpha-test 0x3F: 1834'),
    @('r3_native_tie_main.cpp', "& 0x100), false);$nl        meshes(s, r.m0, r.mask, r.lod, r.inst, 0);", "& 0x200), false);$nl        meshes(s, r.m0, r.mask, r.lod, r.inst, 0);", 'alpha-test 0x3F: fade bit 0x100'),
    @('r3_native_tie_main.cpp', "if (!c10(s)) { s.unsupported = true; return false; }$nl    const uint32_t pool = ld32(0x012C8D18u), mats", "if (false) { s.unsupported = true; return false; }$nl    const uint32_t pool = ld32(0x012C8D18u), mats", 'alpha-test 0x3F: c[10]'),
    @('r3_native_tie_main.cpp', "s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u;$nl    s.formats", "s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000004u;$nl    s.formats", 'alpha-test 0x3F: 1684')
)

$caught = 0; $total = 0; $rows = @()
for ($k = 0; $k -lt $muts.Count; $k++) {
    if ($Only -ge 0 -and $k -ne $Only) { continue }
    $m = $muts[$k]
    New-Item -ItemType Directory -Force $mutdir | Out-Null
    Get-ChildItem "$root\project" -Filter 'r3_native*' | Copy-Item -Destination $mutdir -Force
    $f = "$mutdir\$($m[0])"
    $src = [IO.File]::ReadAllText($f)
    $idx = $src.IndexOf($m[1])
    if ($idx -lt 0) { Write-Host "mutation $k pattern not found: $($m[1])"; exit 2 }
    $src = $src.Substring(0, $idx) + $m[2] + $src.Substring($idx + $m[1].Length)
    [IO.File]::WriteAllText($f, $src)
    $out = & powershell -NoProfile -File "$here\run_harness.ps1" -NoExtract -Src $mutdir 2>&1 | Out-String
    $rc = $LASTEXITCODE
    $total++
    $ok = $rc -ne 0 -and $out -match '\| FAIL |run\(s\) differ'
    if ($ok) { $caught++ }
    $line = ($out -split "`n" | Where-Object { $_ -match '^Result:|MISMATCH|FAIL' } | Select-Object -First 1)
    $rows += ('{0,2} {1,-7} {2} :: {3}' -f $k, ($(if ($ok) { 'caught' } else { 'MISSED' })), $m[3], "$line".Trim())
    Write-Host $rows[-1]
}
Write-Host "mutations caught: $caught/$total"
if ($caught -ne $total) { exit 1 }
exit 0
