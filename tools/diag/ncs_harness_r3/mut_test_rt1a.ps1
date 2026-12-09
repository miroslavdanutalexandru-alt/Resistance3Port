# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test_rt1a.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_rt.cpp', 'uf(hk) ^ ld32(0x00B7DBD4u)', 'uf(hk)', 'viewport 0A34 sign [0x00B7DBD4]'),
    @('r3_native_rt.cpp', 'uf((float)x + wk); s.reg[0x0A24] = uf((float)y + hk);
    s.reg[0x0A28]', 'uf(wk); s.reg[0x0A24] = uf((float)y + hk);
    s.reg[0x0A28]', 'viewport 0A20 origin (vaddfp)'),
    @('r3_native_rt.cpp', 's.reg[0x0A00] = w << 16 | x;', 's.reg[0x0A00] = w << 16;', 'viewport 0A00 x'),
    @('r3_native_rt.cpp', 's.cst(6, uf(a + 0.0f), uf(b + 0.0f), uf(a), uf(b));', 's.cst(6, uf(b + 0.0f), uf(a + 0.0f), uf(a), uf(b));', 'c6 (00BAAE00) order'),
    @('r3_native_rt.cpp', 'ld16(e + 0xE4) * ld16(e + 0xE6) > ld32(view + 0x930)', 'ld16(e + 0xE4) + ld16(e + 0xE6) > ld32(view + 0x930)', 'stencil area test'),
    @('r3_native_rt.cpp', '< fu(ld32(0x001AB8C8u)) || same ||', '< fu(ld32(0x001AB8C8u)) ||', '033C order: same rect'),
    @('r3_native_rt.cpp', 'fu(ld32(e + 0xF8)) < fu(ld32(0x001AB8C8u))', 'fu(ld32(e + 0xF8)) > fu(ld32(0x001AB8C8u))', '033C order: +0xF8 < 0.001'),
    @('r3_native_rt.cpp', '((ld32(0x012B34A4u) - 1) & 0xFF) + 1', 'ld32(0x012B34A4u)', 'stencil 1824 count wrap'),
    @('r3_native_rt.cpp', '(((x + w + 3) & 0xFFFC) - x4)', '(((x + w) & 0xFFFC) - x4)', 'stencil scissor round-up'),
    @('r3_native_rt.cpp', '<< 16 | ld16(e + 0xE8);', '<< 16 | ld16(e + 0xEA);', 'scissor restore +0xE8'),
    @('r3_native_rt.cpp', '0x6Bu : ld8(e + 0xF7) ? 0x6Cu : 0x6Au', '0x6Bu : 0x6Au', 'FP 0x6C by +0xF7'),
    @('r3_native_rt.cpp', 'ld32(0x012B5210u) ? 0x6Bu', 'ld32(0x012B5210u) ? 0x6Au', 'FP 0x6B by [0x012B5210]'),
    @('r3_native_rt.cpp', 'const uint32_t vx[4] = {x0, x0, x1, x1}', 'const uint32_t vx[4] = {x1, x0, x1, x1}', 'imm vertex 0 x0'),
    @('r3_native_rt.cpp', 'lin(zero, fw, tk + t1, tk - t1, A[0], B[0]);', 'lin(zero, fw, tk - t1, tk + t1, A[0], B[0]);', 'tan mapping order'),
    @('r3_native_rt.cpp', 'lin(zero, fh, fy, fy + fh, A[3], B[3]);', 'lin(zero, fw, fy, fy + fh, A[3], B[3]);', 'y mapping range h'),
    @('r3_native_rt.cpp', 'fu(ld32(S + 0x10)) * half', 'fu(ld32(S + 0x10))', 'tanf(fov * 0.5)'),
    @('r3_native_rt.cpp', 'vy[v] << 16 | vx[v]', 'vx[v] << 16 | vy[v]', 'imm 1980 packing y << 16 | x'),
    @('r3_native_rt.cpp', 'if (ld32(view + 0x938) == 0) s.reg[0x0380] = 1;', '', '0380 without [view+0x938]'),
    @('r3_native_rt.cpp', 's.reg[0x1D6C] = 0x4A0;', 's.reg[0x1D6C] = 0x4A1;', '0x93C 1D6C'),
    @('r3_native_rt.cpp', 's.reg[0x0320] = 0x80078007u;', 's.reg[0x0320] = 0x80078006u;', 'prologue 0320'),
    @('r3_native_rt.cpp', 's.vp(ld32(0x00FE843Cu));', '', 'stencil VP [0x00FE843C]'),
    @('r3_native_rt.cpp', 's.reg[0x032C] = 0; s.reg[0x034C] = 0; s.reg[0x0348] = 0;', 's.reg[0x032C] = 0; s.reg[0x0348] = 0;', 'after stencil 034C = 0'),
    @('r3_native_rt.cpp', 's.reg[0x1D94] = 2;', '', 'stencil clear 1D94'),
    @('r3_native_rt.cpp', 's.formats(ld32(0x00CF582Cu), ld32(0x00CF5828u), 0xFFFFFFFFu);', 's.formats(ld32(0x00CF582Cu), ld32(0x00CF5828u), 3u);', 'stencil formats mask ~0'),
    @('r3_native_rt.cpp', 'if (ld32(view + 0x938) && aa) {', 'if (ld32(view + 0x938)) {', 'stencil needs MSAA'),
    @('r3_native_rt.cpp', 's.reg[0x0A38] = uf((z - 0.0f) * 1.0f);', 's.reg[0x0A38] = 0x3F800000u;', 'viewport 0A38 = z'),
    @('r3_native_rt.cpp', 'vy[4] = {y0, y1, y1, y0}', 'vy[4] = {y0, y0, y1, y0}', 'imm vertex 1 y1'),
    @('r3_native_rt.cpp', 'const uint32_t vx[4] = {x0, x0, x1, x1}, vy[4] = {y0, y1, y1, y0};', 'const uint32_t vx[4] = {x0, x1, x1, x0}, vy[4] = {y0, y0, y1, y1};', 'imm vertex order (winding)'),
    @('r3_native_rt.cpp', '            s.imm(0x1980, vy[v] << 16 | vx[v]);
            s.imm(0x1984, 0x10000);', '            s.imm(0x1984, 0x10000);
            s.imm(0x1980, vy[v] << 16 | vx[v]);', 'imm word order 1980 / 1984'),
    @('r3_native_rt.cpp', 'for (uint32_t v = 0; v < 4; v++) {
            s.imm(0x1C10, uf(', 'for (uint32_t v = 0; v < 3; v++) {
            s.imm(0x1C10, uf(', 'imm 4th vertex (incl. the last quad)'),
    @('r3_native_rt.cpp', 's.imm(0x1C18, uf(std::fmaf((float)vx[v], A[2], B[2])));', 's.imm(0x1C18, uf(std::fmaf((float)vx[v], A[0], B[0])));', 'imm 1C18 map (a2 / b2)')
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

