# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test_rt.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_rt.cpp', 's.reg[0x0A00] = w << sh;', 's.reg[0x0A00] = w << 15;', 'viewport 0A00 shift [0x00778958]'),
    @('r3_native_rt.cpp', 'uf(sy) ^ ld32(RT_K + 8)', 'uf(sy)', 'viewport 0A34 sign flip'),
    @('r3_native_rt.cpp', 's.reg[0x0A38] = 0x3F800000u;', 's.reg[0x0A38] = 0x3F000000u;', 'viewport 0A38 = 1.0'),
    @('r3_native_rt.cpp', 's.reg[0x08C4] = h << 16;', 's.reg[0x08C4] = w << 16;', 'scissor 08C4 height'),
    @('r3_native_rt.cpp', 's.reg[0x1D94] = 1;', '', 'omit CLEAR_SURFACE 1D94'),
    @('r3_native_rt.cpp', 'ld32(e + 4 * j), ld32(e + 0x10 + 4 * j)', 'ld32(e + 0x10 + 4 * j), ld32(e + 4 * j)', 'c8..11 transpose'),
    @('r3_native_rt.cpp', 't = t >= 0.0f ? t : (float)f30;', '', 'polygon offset fsel >= 0'),
    @('r3_native_rt.cpp', '? (float)f29 : t;', '? t : t;', 'polygon offset clamp 1.0'),
    @('r3_native_rt.cpp', 's.reg[0x0A78] = uf(fb);', 's.reg[0x0A78] = uf(fa);', '0A78 range +0x924/0x928'),
    @('r3_native_rt.cpp', 's.reg[0x0A7C] = uf(fa + fa);', 's.reg[0x0A7C] = uf(fa);', '0A7C doubling'),
    @('r3_native_rt.cpp', '!= 0 ? 1u : 0u);', '!= 0 ? 0u : 0u);', 'surface 1D7C AA bit'),
    @('r3_native_rt.cpp', '0x20, 0x40, 0x24, 0x14', '0x20, 0x24, 0x40, 0x14', 'surface 0200-021C order'),
    @('r3_native_rt.cpp', 's.reg[0x0198] = ld32(S + 0x48);', 's.reg[0x0198] = ld32(S + 0x30);', 'surface 0198'),
    @('r3_native_rt.cpp', 's.reg[0x030C] = ld32(RT_VIEW + 0x92C);', 's.reg[0x030C] = ld32(RT_VIEW + 0x928);', 'prologue alpha ref 030C'),
    @('r3_native_rt.cpp', 's.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0 ? 1u : 0u;', 's.reg[0x183C] = (ld8(mat + 0x23) & 1) == 0 ? 1u : 0u;', '183C cull bit'),
    @('r3_native_rt.cpp', 'ld8(mat + 0x21) == 0 ? 1u : 0u', 'ld8(mat + 0x21) == 0 ? 0u : 1u', 'alpha selector mat+0x21'),
    @('r3_native_rt.cpp', 's.reg[0x0304] = a ? 0u : 1u;', 's.reg[0x0304] = a ? 1u : 0u;', '0304 alpha test'),
    @('r3_native_rt.cpp', 'base = a ? 0x9Au : 0x9Eu;', 'base = a ? 0x9Bu : 0x9Eu;', 'VP base 0x9A'),
    @('r3_native_rt.cpp', '3u >> a)', '3u)', 'format mask 3 >> a'),
    @('r3_native_rt.cpp', 'if (!a && matid != prev_mat) {', 'if (false) {', 'unit 0 per alpha material'),
    @('r3_native_rt.cpp', 's.reg[0x1684] = b + 8;', 's.reg[0x1684] = b + 4;', '1684 location'),
    @('r3_native_rt.cpp', 'L.ceb20(mesh, inst, lb - 1, false, -1)', 'L.ceb20(mesh, inst, lb, false, -1)', 'LOD = +0xF - 1'),
    @('r3_native_rt.cpp', 's.reg[0x1834] = 0x900;', 's.reg[0x1834] = 0x901;', 'prologue 1834'),
    @('r3_native_rt.cpp', 'if (md != prev_md || base != prev_base) {', 'if (md != prev_md) {', 'formats / VP on a base change'),
    @('r3_native_rt.cpp', 's.reg[0x0A20] = uf(sw);', 's.reg[0x0A20] = uf(sy);', 'viewport 0A20 width'),
    @('r3_native_rt.cpp', 'ld32(a ? 0x00FCAA74u : 0x00FCABA0u)', 'ld32(a ? 0x00FCABA0u : 0x00FCAA74u)', 'FP 0x00FCAA74 / 0x00FCABA0')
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

