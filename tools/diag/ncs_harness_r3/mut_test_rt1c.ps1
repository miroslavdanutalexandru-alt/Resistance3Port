# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test_rt1c.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_rt.cpp', 's.reg[0x0A00] = w << sh | x; s.reg[0x0A04] = h << sh | y;', 's.reg[0x0A00] = w << sh | x; s.reg[0x0A04] = h << sh;', '0x1C viewport 0A04 y'),
    @('r3_native_rt.cpp', '        s.reg[0x0A20] = uf((float)x + wk); s.reg[0x0A24] = uf((float)y + hk);', '        s.reg[0x0A20] = uf(wk); s.reg[0x0A24] = uf((float)y + hk);', '0x1C 0A20 origin'),
    @('r3_native_rt.cpp', 's.reg[0x0A30] = uf(wk); s.reg[0x0A34] = uf(hk) ^ ld32(0x00410C18u);', 's.reg[0x0A30] = uf(wk); s.reg[0x0A34] = uf(hk);', '0x1C 0A34 sign'),
    @('r3_native_rt.cpp', 's.reg[0x0A38] = ld32(S + 0x48); s.reg[0x0A3C] = 0;', 's.reg[0x0A38] = 0x3F800000u; s.reg[0x0A3C] = 0;', '0x1C 0A38 = z'),
    @('r3_native_rt.cpp', 's.reg[0x0394] = 0; s.reg[0x0398] = ld32(S + 0x48);', 's.reg[0x0394] = 0; s.reg[0x0398] = 0x3F800000u;', '0x1C 0398 = z'),
    @('r3_native_rt.cpp', 'surface(s, view + 0x940);', 'surface(s, view + 0x944);', '0x1C surface view+0x940'),
    @('r3_native_rt.cpp', 's.reg[0x08C0] = w << 16 | x; s.reg[0x08C4] = h << 16 | y;
    s.cst(6', 's.reg[0x08C0] = w << 16 | x; s.reg[0x08C4] = h << 16;
    s.cst(6', '0x1C scissor y'),
    @('r3_native_rt.cpp', 's.cst(6, uf(wk), uf(hk), uf(wk), uf(hk));', 's.cst(6, uf(wk), uf(hk), uf(hk), uf(wk));', '0x1C c6'),
    @('r3_native_rt.cpp', '    s.cst(28, 0, 0, 0, 0);
    s.vp(ld32(0x00FE8800u));', '    s.vp(ld32(0x00FE8800u));', '0x1C c28'),
    @('r3_native_rt.cpp', '    s.formats(0, 0, 0);
    s.texture(0, ld32(view + 0x9C8));', '    s.texture(0, ld32(view + 0x9C8));', '0x1C formats(0,0,0)'),
    @('r3_native_rt.cpp', 's.fp(ld32(0x00FCABF4u));', 's.fp(ld32(0x00FCABF8u));', '0x1C FP [0x00FCABF4]'),
    @('r3_native_rt.cpp', '    s.reg[0x1FEC] = 0; s.reg[0x0310] = 0; s.reg[0x0304] = 0; s.reg[0x0A70] = 0;', '    s.reg[0x1FEC] = 0; s.reg[0x0310] = 0; s.reg[0x0A70] = 0;', '0x1C 0304 = 0'),
    @('r3_native_rt.cpp', 'const uint32_t pk[4] = {0, h << 16, h << 16 | (w & 0xFFFF), w & 0xFFFF};', 'const uint32_t pk[4] = {0, h << 16, h << 16 | w, w & 0xFFFF};', '0x1C 1980 u16 w'),
    @('r3_native_rt.cpp', 'py[4] = {fy0, fy1, fy1, fy0};', 'py[4] = {fy0, fy1, fy1, fy1};', '0x1C last vertex y'),
    @('r3_native_rt.cpp', 's.imm(0x1C10, 0); s.imm(0x1C14, 0);', 's.imm(0x1C10, 0); s.imm(0x1C14, 0x3F800000u);', '0x1C 1C14 = 0'),
    @('r3_native_rt.cpp', 'fx1 = fx0 + (float)w', 'fx1 = (float)(x + w)', '0x1C x + w in float (vaddfp)')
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

