# Mutation test for the R3 native guppy model (r3_native_guppy.cpp, frames 800-899): each mutation is a one-token edit
# of a copy of the model source (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL for every one.
# Left out as not judgeable at word level: texture units / the flags word [0x012CAB00] (Ncs::texture only marks the
# state unpredicted; the prologue forgets the context's units, so a release of a unit this group never bound writes
# nothing), the epilogue / 00727AC0 state (written after the run's last draw; the next group's first record rewrites
# c[10] / 0314 / 0318 and 1740-177C), the light colour sp+A0..A8 (it only reaches FP ucode patches; sp+AC picks the VP).
# Also left out: the epsilon loop's first-half doubling (f8 = f1 + f1; without it the loop tries the same steps k1, 2k1,
# 4k1, ... once more each, so the first step that moves w, and c[10].w, are the same: an equivalent mutant), dropping
# the r21-only release of unit 15 (it only loses the 1BEC = 0 prediction: the unit stays unpredicted, never wrong).
# usage: mut_test_guppy.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"
$muts = @(
    @('r3_native_guppy.cpp', 's.reg[0x0314] = 0x03020302u;', 's.reg[0x0314] = 0x03020303u;', '0314 mode 2'),
    @('r3_native_guppy.cpp', 's.reg[0x0318] = 0x00010001u;', 's.reg[0x0318] = 0x00010000u;', '0318 mode 2'),
    @('r3_native_guppy.cpp', 's.reg[0x0318] = 0x03030303u;', 's.reg[0x0318] = 0x03030302u;', '0318 other modes'),
    @('r3_native_guppy.cpp', 'if (mode == 2) {', 'if (mode == 1) {', 'mode 2 test'),
    @('r3_native_guppy.cpp', 'if (f2 != f3) { x = f2; return true; }', 'if (f2 != f3) { x = f3; return true; }', 'epsilon: first step'),
    @('r3_native_guppy.cpp', 'if (f1 != f3) { x = f7 - f8; return true; }', 'if (f1 != f3) { x = f7; return true; }', 'epsilon: loop result'),
    @('r3_native_guppy.cpp', '{ld32(m + 8), ld32(m + 0x18)', '{ld32(m + 4), ld32(m + 0x18)', 'sp+90 source'),
    @('r3_native_guppy.cpp', 'ld32(0x00CF5824u + 8 * (d + 0xC))', 'ld32(0x00CF5824u + 8 * (d + 0xD))', 'formats table index'),
    @('r3_native_guppy.cpp', 'if (d != pfmt) {', 'if (d != pfmt && d) {', 'formats change test'),
    @('r3_native_guppy.cpp', 's.reg[0x1684] = b + 8;', 's.reg[0x1684] = b + 4;', '1684 offset'),
    @('r3_native_guppy.cpp', 'ld32(ld32(W) + 0x14) >> 31', 'ld32(ld32(W) + 0x18) >> 31', 'location word'),
    @('r3_native_guppy.cpp', 'light ? 0xB4 + d', 'light ? 0xB5 + d', 'lit VP index'),
    @('r3_native_guppy.cpp', '0xAE + d + ((r26 >> 2) & 6)))', '0xAE + d + ((r26 >> 1) & 6)))', 'unlit VP index'),
    @('r3_native_guppy.cpp', 'a0[3] = sc(x >> (K[3] & 31));', 'a0[3] = sc(x & mk);', 'light alpha byte'),
    @('r3_native_guppy.cpp', 'a0[j] = ld32(sp + 0xA0 + 4 * j);', 'a0[j] = 0;', 'stale sp+A0..AC'),
    @('r3_native_guppy.cpp', 'const bool light = !(fu(a0[3]) <= k2);', 'const bool light = false;', 'lighting'),
    @('r3_native_guppy.cpp', '(ld16(W + 4) & 0x200) ? ld8(mesh + 0x28) : 0u', '(ld16(W + 4) & 0x200) ? ld8(mesh + 0x28) : 1u', 'tint index'),
    @('r3_native_guppy.cpp', 'if (!(ld8(mat + 0x23) & 0x10)) {', 'if (!(ld8(mat + 0x23) & 0x20)) {', 'tint skip bit'),
    @('r3_native_guppy.cpp', 'r *= fu(ld32(t)); g *= fu(ld32(t + 4));', 'r *= fu(ld32(t)); g *= fu(ld32(t + 8));', 'tint g'),
    @('r3_native_guppy.cpp', 'const float a = r22 ? (float)r22 * k6 : k0;', 'const float a = r22 ? (float)r22 * k5 : k0;', 'alpha scale'),
    @('r3_native_guppy.cpp', 'r22 = r26 >> 8;', 'r22 = r26 >> 9;', 'alpha field'),
    @('r3_native_guppy.cpp', 'if (mx > k1) {', 'if (mx > k2) {', 'c20 threshold'),
    @('r3_native_guppy.cpp', 'mx = ((double)mx - (double)da >= 0) ? mx : da;', '', 'c20 alpha delta'),
    @('r3_native_guppy.cpp', 's.cst(20, 0x3F800000u, 0x3F800000u', 's.cst(20, 0x3F000000u, 0x3F800000u', 'c20 prologue'),
    @('r3_native_guppy.cpp', 'uf(fu(ld32(mat + 0x34)) * fu(ld32(W + 0x2C)))', 'ld32(mat + 0x34)', 'c21.y scale'),
    @('r3_native_guppy.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'c22 order'),
    @('r3_native_guppy.cpp', '(ld8(mat + 0x23) & 2) == 0', '(ld8(mat + 0x23) & 1) == 0', '183C bit'),
    @('r3_native_guppy.cpp', 'b0 = ~0u; b4 = ~0u; c0 = 0;', 'b0 = ~0u; b4 = 1; c0 = 0;', '183C tracker reset'),
    @('r3_native_guppy.cpp', 'ld32(FPT + 4 * (0x1E2 + lowb))', 'ld32(FPT + 4 * (0x1E3 + lowb))', 'FP base 0x1E2'),
    @('r3_native_guppy.cpp', '8 * r19 + 4 + 2 *', '8 * r19 + 3 + 2 *', 'FP set 0x1B6'),
    @('r3_native_guppy.cpp', '((lowb & 0x10) != 0) + r21));', '((lowb & 0x8) != 0) + r21));', 'FP set lowb bit'),
    @('r3_native_guppy.cpp', 'fp = ld32(FPT + 4 * (0x262 + lowb));', 'fp = ld32(FPT + 4 * (0x263 + lowb));', 'FP r19 0x262'),
    @('r3_native_guppy.cpp', 'fp = ld32(FPT + 4 * 0x2C2);', 'fp = ld32(FPT + 4 * 0x2C3);', 'FP light 0x2C2'),
    @('r3_native_guppy.cpp', 'const bool r21 = (lowb & 6) && ld32(W + 0x20);', 'const bool r21 = (lowb & 2) && ld32(W + 0x20);', 'r21 lowb mask'),
    @('r3_native_guppy.cpp', 'const bool r19 = r21 && ld32(W + 0x24);', 'const bool r19 = r21;', 'r19 base'),
    @('r3_native_guppy.cpp', 'bool changed = matchg || fp != c0 ||', 'bool changed = true ||', 'unchanged path'),
    @('r3_native_guppy.cpp', 's.reg[0x1A0C + 0x20 * u] = 0;', 's.reg[0x1A08 + 0x20 * u] = 0;', 'release register'),
    @('r3_native_guppy.cpp', '} else if (flags & 2) { release(15);', '} else if (flags & 2) { release(7);', 'unit 15 release (r21 only)'),
    @('r3_native_guppy.cpp', 's.reg[0x0A70] = 0;', 's.reg[0x0A70] = 1;', 'prologue 0A70'),
    @('r3_native_guppy.cpp', 's.reg[0x0310] = 1;', 's.reg[0x0310] = 0;', 'prologue 0310'),
    @('r3_native_guppy.cpp', '(ld16(W + 4) & 0x8000) != 0, (int32_t)ld32(W + 0x18)', '(ld16(W + 4) & 0x4000) != 0, (int32_t)ld32(W + 0x18)', 'viewport swap bit'),
    @('r3_native_guppy.cpp', 'const uint32_t lod = w4 & 0xF,', 'const uint32_t lod = w4 & 0x3,', 'LOD bits'),
    @('r3_native_guppy.cpp', 'ld32(opd) != GUP_CODE', 'false', 'foreign OPD'),
    @('r3_native_guppy.cpp', 'if (hi < 0x8000) break;', 'if (hi < 0x4000) break;', 'room stop')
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

