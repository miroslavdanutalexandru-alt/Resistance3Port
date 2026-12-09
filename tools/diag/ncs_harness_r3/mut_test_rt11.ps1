# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test_rt11.ps1 [-Only <n>]
param([int]$Only = -1, [int]$TruncBase = 3)   # TruncBase: TRUNC runs reported by the unmutated harness
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_rt.cpp', 'if (ld32(0x012B1F60u) != 0) return true;', 'if (false) return true;', '0x11 gate', 'trunc'),
    @('r3_native_rt.cpp', 's.reg[0x1D70] = 0;
    s.fp(ld32(0x00FCAA40u + 0x1F8));', 's.fp(ld32(0x00FCAA40u + 0x1F8));', '0x11 1D70 = 0'),
    @('r3_native_rt.cpp', 's.fp(ld32(0x00FCAA40u + 0x1F8));', 's.fp(ld32(0x00FCAA40u + 0x70));', '0x11 FP +0x1F8'),
    @('r3_native_rt.cpp', 'surface(s, 0x012B27FCu);', 'surface(s, 0x012B2800u);', '0x11 surface base'),
    @('r3_native_rt.cpp', '    s.formats(0, 0, 0);
    s.vp(ld32(0x00FE8400u + 0x20));', '    s.vp(ld32(0x00FE8400u + 0x20));', '0x11 formats(0, 0, 0)'),
    @('r3_native_rt.cpp', 's.vp(ld32(0x00FE8400u + 0x20));', 's.vp(ld32(0x00FE8400u + 0x24));', '0x11 VP'),
    @('r3_native_rt.cpp', 'sh = ld32(K + 0x10) & 31;', 'sh = ld32(K + 0x10) & 15;', '0x11 viewport shift'),
    @('r3_native_rt.cpp', 'const float k = fu(ld32(K + 8)), fx', 'const float k = fu(ld32(K + 4)), fx', '0x11 k'),
    @('r3_native_rt.cpp', 's.reg[0x0A20] = uf(fx + wk);', 's.reg[0x0A20] = uf(wk);', '0x11 viewport centre x'),
    @('r3_native_rt.cpp', 's.reg[0x0A34] = uf(hk) ^ ld32(K + 0x14);', 's.reg[0x0A34] = uf(hk);', '0x11 viewport sign'),
    @('r3_native_rt.cpp', 's.reg[0x0394] = 0; s.reg[0x0398] = 0x3F800000u;', 's.reg[0x0394] = 0; s.reg[0x0398] = 0;', '0x11 viewport z'),
    @('r3_native_rt.cpp', 's.cst(6, uf(wk), uf(hk), uf(wk), uf(hk));
    s.reg[0x08C0] = vx;', 's.cst(6, uf(hk), uf(wk), uf(hk), uf(wk));
    s.reg[0x08C0] = vx;', '0x11 c6'),
    @('r3_native_rt.cpp', 's.reg[0x08C0] = vx; s.reg[0x08C4] = vy;', 's.reg[0x08C0] = w << 16; s.reg[0x08C4] = vy;', '0x11 scissor x'),
    @('r3_native_rt.cpp', 's.reg[0x0A74] = 0; s.reg[0x0A70] = 0; s.reg[0x0310] = 0;', 's.reg[0x0A74] = 0; s.reg[0x0A70] = 0;', '0x11 0310 = 0'),
    @('r3_native_rt.cpp', 's.reg[0x0324] = 0x01010101u; s.reg[0x0370] = 0xFFF0u;', 's.reg[0x0324] = 0x01010100u; s.reg[0x0370] = 0xFFF0u;', '0x11 0324'),
    @('r3_native_rt.cpp', 's.reg[0x0324] = 0x01010101u; s.reg[0x0370] = 0xFFF0u;', 's.reg[0x0324] = 0x01010101u; s.reg[0x0370] = 0xFFFFu;', '0x11 0370'),
    @('r3_native_rt.cpp', 'rt12_unit_ea(s, 1, 0x012B2954u); s.tex[1] = 0;', 'if (s.tex[1] != 0x012B2954u) rt12_unit_ea(s, 1, 0x012B2954u); s.tex[1] = 0;', '0x11 unit 1 always written'),
    @('r3_native_rt.cpp', 'rt12_unit_ea(s, 1, 0x012B2954u);', 'rt12_unit_ea(s, 1, 0x012B2934u);', '0x11 unit 1 descriptor'),
    @('r3_native_rt.cpp', '    s.reg[0x1714] = 0;
    {
        const bool aa', '    {
        const bool aa', '0x11 1714 = 0'),
    @('r3_native_rt.cpp', 'const bool aa = ((ld32(0x012B25BCu) >> 12) & 0xF) != 0;', 'const bool aa = ((ld32(0x012B25BCu) >> 12) & 0x7) != 0;', '0x11 MSAA bits'),
    @('r3_native_rt.cpp', 'const bool aa = ((ld32(0x012B25BCu)', 'const bool aa = ((ld32(0x012B2808u)', '0x11 MSAA source'),
    @('r3_native_rt.cpp', 'c24 = aa ? fu(ld32(K + 0xC))', 'c24 = aa ? fu(ld32(K + 8))', '0x11 c24'),
    @('r3_native_rt.cpp', 'c23 = aa ? k : 0.0f', 'c23 = aa ? 0.0f : 0.0f', '0x11 c23'),
    @('r3_native_rt.cpp', 'xs = aa ? x << 1 : x', 'xs = x', '0x11 x << 1'),
    @('r3_native_rt.cpp', 'ws = aa ? w << 1 : w', 'ws = w', '0x11 w << 1'),
    @('r3_native_rt.cpp', 'X1 = X0 + (float)ws', 'X1 = (float)(ws + xs) + c24', '0x11 X(x1) in float'),
    @('r3_native_rt.cpp', 'X1b = (float)(ws + xs) + c23', 'X1b = X0b + (float)ws', '0x11 X2(x1) u32 add'),
    @('r3_native_rt.cpp', 'Y1 = (float)(h + y);', 'Y1 = fy + fh;', '0x11 Y(y1) u32 add'),
    @('r3_native_rt.cpp', 'Y[4] = {Y0, Y1, Y1, Y0};', 'Y[4] = {Y0, Y1, Y0, Y1};', '0x11 vertex order'),
    @('r3_native_rt.cpp', 'U[4] = {0, 0, fw, fw}', 'U[4] = {0, 0, (float)ws, (float)ws}', '0x11 u unscaled'),
    @('r3_native_rt.cpp', 'V[4] = {0, fh, fh, 0}', 'V[4] = {0, fh, fh, fh}', '0x11 last vertex v'),
    @('r3_native_rt.cpp', 's.imm(0x1518, uf(X2[v]));', 's.imm(0x1518, uf(X[v]));', '0x11 X2'),
    @('r3_native_rt.cpp', 's.imm(0x1508, 0);', 's.imm(0x1508, 0x3F800000u);', '0x11 1508'),
    @('r3_native_rt.cpp', 's.imm(0x1510, uf(X[v])); s.imm(0x1514, uf(Y[v])); s.imm(0x1518, uf(X2[v]));
            s.imm(0x1500, uf(U[v])); s.imm(0x1504, uf(V[v])); s.imm(0x1508, 0);', 's.imm(0x1500, uf(U[v])); s.imm(0x1504, uf(V[v])); s.imm(0x1508, 0);
            s.imm(0x1510, uf(X[v])); s.imm(0x1514, uf(Y[v])); s.imm(0x1518, uf(X2[v]));', '0x11 attribute order'),
    @('r3_native_rt.cpp', '    s.draw_arrays(8, nullptr, 0);
    s.reg[0x0A74] = 1; s.reg[0x0A70] = 1;
    surface(s, 0x012B26ACu);', '    s.draw_arrays(7, nullptr, 0);
    s.reg[0x0A74] = 1; s.reg[0x0A70] = 1;
    surface(s, 0x012B26ACu);', '0x11 QUADS'),
    @('r3_native_rt.cpp', 'const uint32_t obj = ld32(recs + 4);', 'const uint32_t obj = ld32(recs + 8);', '0x11 obj = [rec+4]')
)
$caught = 0; $total = 0; $rows = @()
for ($k = 0; $k -lt $muts.Count; $k++) {
    if ($Only -ge 0 -and $k -ne $Only) { continue }
    $m = $muts[$k]
    New-Item -ItemType Directory -Force $mutdir | Out-Null
    Get-ChildItem "$root\project" -Filter 'r3_native*' | Copy-Item -Destination $mutdir -Force
    $f = "$mutdir\$($m[0])"
    $src = [IO.File]::ReadAllText($f).Replace("`r`n", "`n")
    $pat = $m[1].Replace("`r`n", "`n"); $rep = $m[2].Replace("`r`n", "`n")
    $idx = $src.IndexOf($pat)
    if ($idx -lt 0) { Write-Host "mutation $k pattern not found: $($m[1])"; exit 2 }
    $src = $src.Substring(0, $idx) + $rep + $src.Substring($idx + $pat.Length)
    [IO.File]::WriteAllText($f, $src)
    $out = & powershell -NoProfile -File "$here\run_harness.ps1" -NoExtract -Src $mutdir 2>&1 | Out-String
    $rc = $LASTEXITCODE
    $total++
    $ok = $rc -ne 0 -and $out -match '\| FAIL |run\(s\) differ'
    # 'trunc': the mutant only adds draws where the guest made none; the oracle reports that as TRUNC (a callback may
    # stop early), so it counts as caught when the TRUNC-run count moves off the unmutated harness's
    if (-not $ok -and $m.Count -gt 4 -and $m[4] -eq 'trunc') { $ok = $out -match 'Result: all runs match' -and -not ($out -match "TRUNC runs: $TruncBase\.") }
    if ($ok) { $caught++ }
    $line = ($out -split "`n" | Where-Object { $_ -match '^Result:|MISMATCH|FAIL' } | Select-Object -First 1)
    $rows += ('{0,2} {1,-7} {2} :: {3}' -f $k, ($(if ($ok) { 'caught' } else { 'MISSED' })), $m[3], "$line".Trim())
    Write-Host $rows[-1]
}
Write-Host "mutations caught: $caught/$total"
if ($caught -ne $total) { exit 1 }
exit 0

