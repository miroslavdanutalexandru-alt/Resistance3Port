# Mutation test for the R3 native moby model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# State-equivalent mutants left out (the word oracle judges state): 183C written only on a change (a rewrite of the same value), omitting the a2c fp_program (fixed FPs: same 08E4; ring FPs: 08E4 already unpredicted), the 0x8000 room stop at 0x4000 (frame 608 then becomes unsupported = SKIP, never a wrong word).
# Not judgeable at word level: texture units (Ncs::texture only marks the state unpredicted in the R3 framework), and extra writes of state the guest never writes (c[7] at [0x012B1F60] = 1).
# usage: mut_test_moby.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_moby.cpp', 's.reg[0x031C] = (0x80u + (ld8(mat + 0x38) & 0x7F)) << 24;', 's.reg[0x031C] = (0x7Fu + (ld8(mat + 0x38) & 0x7F)) << 24;', '031C base 0x80'),
    @('r3_native_moby.cpp', 'ld8(mat + 0x38) & 0x7F)', 'ld8(mat + 0x38) & 0x3F)', '031C mask'),
    @('r3_native_moby.cpp', 'ld32(mat + 0x34), ld32(mat + 0x60), 0);', 'ld32(mat + 0x34), ld32(mat + 0x64), 0);', 'c21.z mat+0x60'),
    @('r3_native_moby.cpp', 's.vp(ld32(0x00FE8400u + 4 * (vfi + 0xC8)));', 's.vp(ld32(0x00FE8400u + 4 * (vfi + 0xC9)));', 'VP index 0xC8'),
    @('r3_native_moby.cpp', 'ld32(0x00CF5880u), ld32(0x00F23F90u + 4 * vfi)', 'ld32(0x00CF5880u), ld32(0x00F23F90u + 4 * (flags & 0xF))', 'mask table index'),
    @('r3_native_moby.cpp', 'fpbase = a2c ? 0x2E7u : 0x2D7u', 'fpbase = a2c ? 0x2D7u : 0x2D7u', 'A2C FP base'),
    @('r3_native_moby.cpp', 'ld32(0x00FCAA40u + 4 * (fpbase + (flags & 0xE)))', 'ld32(0x00FCAA40u + 4 * (fpbase + (flags & 0xF)))', 'FP index flags&0xE'),
    @('r3_native_moby.cpp', 'ld32(m + 0x10 + 4 * j), ld32(m + 0x20 + 4 * j)', 'ld32(m + 0x20 + 4 * j), ld32(m + 0x10 + 4 * j)', 'transpose order'),
    @('r3_native_moby.cpp', 'transposed_rows(s, 25, ld32(cfg + 0x10) + 0xC0, 3);', 'transposed_rows(s, 25, ld32(cfg + 0x10) + 0xC0, 2);', 'omit c27'),
    @('r3_native_moby.cpp', 'w.push_back((ld32(inst + 0x14) + ld32(mesh + 4)) & 0x7FFFFFFFu);', 'w.push_back((ld32(inst + 0x14) + ld32(mesh + 4)) & 0x3FFFFFFFu);', '1738 mask'),
    @('r3_native_moby.cpp', 'w.push_back(ib & 0x1FFFFFFFu);', 'w.push_back(ib & 0x0FFFFFFFu);', '181C mask'),
    @('r3_native_moby.cpp', 'ib >> 31 | 0x10u', 'ib >> 31 | 0x20u', '1820 format'),
    @('r3_native_moby.cpp', 'w.push_back(0x20u + 3 * i);', 'w.push_back(0x20u + 4 * i);', 'bone const stride'),
    @('r3_native_moby.cpp', 'bones + 0x30 * (uint32_t)ld16(list + 2 * i)', 'bones + 0x40 * (uint32_t)ld16(list + 2 * i)', 'bone matrix stride'),
    @('r3_native_moby.cpp', 'w = {0x00141EFCu, 0x12u, ld32(inst), ld32(inst + 4)', 'w = {0x00141EFCu, 0x12u, ld32(inst + 4), ld32(inst)', 'c18 order'),
    @('r3_native_moby.cpp', 's.reg[0x0A00] = w << sh | x;', 's.reg[0x0A00] = w << sh | y;', 'viewport origin x'),
    @('r3_native_moby.cpp', 's.reg[0x0A20] = uf((float)x + sw);', 's.reg[0x0A20] = uf((float)x);', 'viewport offset x'),
    @('r3_native_moby.cpp', 'uf(sy) ^ ld32(0x00410C18u)', 'uf(sy)', '0A34 flip'),
    @('r3_native_moby.cpp', 'viewport(s, ld32(cfg + 0x10), 0x3F800000u);', 'viewport(s, ld32(cfg + 0x10), 0x3F000000u);', '0A38 restore'),
    @('r3_native_moby.cpp', 'if (ld32(0x012B1F60u) > 1)', 'if (ld32(0x012B1F60u) > 2)', 'c7 threshold (2 must write c[7]; the 1 side is an extra write the oracle cannot judge)'),
    @('r3_native_moby.cpp', 'transposed_rows(s, 8, V + 0x180, 4);', 'transposed_rows(s, 8, V + 0x1C0, 4);', 'c8..11 source'),
    @('r3_native_moby.cpp', 's.reg[0x1684] = b + 8;', 's.reg[0x1684] = b + 4;', '1684 offset'),
    @('r3_native_moby.cpp', '(ld8(mat + 0x23) & 2) == 0', '(ld8(mat + 0x23) & 1) == 0', '183C bit'),
    @('r3_native_moby.cpp', 'if (!(flags & 4)) {', 'if (!(flags & 6)) {', 'flags&4 branch'),
    @('r3_native_moby.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'c22 order'),
    @('r3_native_moby.cpp', 'if (ld8(mesh + 0xD) == 0)', 'if (ld8(mesh + 0xD) != 0)', 'formats by mesh+0xD'),
    @('r3_native_moby.cpp', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0011u;', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0001u;', 'A2C AA_CONTROL'),
    @('r3_native_moby.cpp', 's.reg[0x0310] = 1; s.reg[0x0314] = 0x80030001u;', 's.reg[0x0310] = 1; s.reg[0x0314] = 0x80030000u;', 'prologue 0314'),
    @('r3_native_moby.cpp', 'slot = cache + ((ld8(mesh + 0xE) << 2) & 0x3FC);', 'slot = cache + ((ld8(mesh + 0xE) << 3) & 0x3FC);', 'cache slot index'),
    @('r3_native_moby.cpp', 'if (cache) slots[slot] = val;', '', 'omit slot store'),
    @('r3_native_moby.cpp', 'const uint32_t first = ld32(mesh) + ld16(mesh + 0x10 + 4 * lod)', 'const uint32_t first = ld32(mesh) + ld16(mesh + 0x10)', 'LOD index')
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

