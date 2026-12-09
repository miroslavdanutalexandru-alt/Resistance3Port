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
    @('r3_native_sky.cpp', 'c2.gpr[4] = it + 0x28;', 'c2.gpr[4] = it + 0x20;', 'sky: item FP key +0x28')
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
