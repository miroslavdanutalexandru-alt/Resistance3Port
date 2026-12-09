# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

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
    @('r3_native_misc.cpp', 'if (!tex) continue;', 'if (!tex) {}', 'particles: texture-0 record skip')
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
    $ok = $rc -ne 0
    if ($ok) { $caught++ }
    $line = ($out -split "`n" | Where-Object { $_ -match '^Result:|MISMATCH|FAIL' } | Select-Object -First 1)
    $rows += ('{0,2} {1,-7} {2} :: {3}' -f $k, ($(if ($ok) { 'caught' } else { 'MISSED' })), $m[3], "$line".Trim())
    Write-Host $rows[-1]
}
Write-Host "mutations caught: $caught/$total"
if ($caught -ne $total) { exit 1 }
exit 0
