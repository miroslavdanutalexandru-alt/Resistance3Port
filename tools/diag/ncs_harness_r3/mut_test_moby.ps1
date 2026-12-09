# Mutation test for the R3 native moby model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# State-equivalent mutants left out (the word oracle judges state): 183C written only on a change (a rewrite of the same value), omitting the a2c fp_program (fixed FPs: same 08E4; ring FPs: 08E4 already unpredicted), the 0x8000 room stop at 0x4000 (frame 608 then becomes unsupported = SKIP, never a wrong word), the 8 unit15 term of cfab8's 0x2000 FP index (unit15 forces ch and the FP becomes [0x242 + col], so that term only picks which ucode 00BAA570 patches in memory).
# Not judgeable at word level: the main / blended epilogues (0A6C / 0A70 / 183C / 1738 / vertex-array off / va_mask / c[10] restore / units 7, 15 after the last draw: the oracle judges state at draws only; dropped mutants were main 0A6C, 1738, array off, va_mask, all MISSED as expected), texture units (Ncs::texture only marks the state unpredicted in the R3 framework), and extra writes of state the guest never writes (c[7] at [0x012B1F60] = 1).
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
    @('r3_native_moby.cpp', 'const uint32_t first = ld32(mesh) + ld16(mesh + 0x10 + 4 * lod)', 'const uint32_t first = ld32(mesh) + ld16(mesh + 0x10)', 'LOD index'),
    @('r3_native_moby.cpp', 'else s.reg[0x0A70] = 1;', 'else s.reg[0x0A70] = 0;', 'main gate 0A70'),
    @('r3_native_moby.cpp', 'if (gate) { s.reg[0x0A6C] = 0x202;', 'if (gate) { s.reg[0x0A6C] = 0x203;', 'main gate 0A6C'),
    @('r3_native_moby.cpp', 's.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);', 's.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0u);', 'main c20 init'),
    @('r3_native_moby.cpp', 's.call(8);', 's.call(9);', 'main omit block 8'),
    @('r3_native_moby.cpp', 'if (flags & 2) s.formats(ld32(0x00CF588Cu)', 'if (flags & 4) s.formats(ld32(0x00CF588Cu)', 'main formats bit'),
    @('r3_native_moby.cpp', 's.reg[0x168C] = b + 0x10; s.reg[0x1690] = b + 0x14u;', 's.reg[0x168C] = b + 0x10; s.reg[0x1690] = b + 0x10u;', 'main 1690'),
    @('r3_native_moby.cpp', 'const uint32_t loc = (ld32(ld32(W) + 0x14) >> 31) & 1u;', 'const uint32_t loc = (ld32(ld32(W) + 0x14) >> 30) & 1u;', 'main location bit'),
    @('r3_native_moby.cpp', 's.packet(((r28 >> 2) & 0x3E) | ld8(mesh + 0xD));', 's.packet(((r28 >> 2) & 0x1E) | ld8(mesh + 0xD));', 'main packet mask'),
    @('r3_native_moby.cpp', 's.cst(19, k19[0], k19[1], k19[2], k19[3]);', 's.cst(19, k19[1], k19[0], k19[2], k19[3]);', 'main c19 order'),
    @('r3_native_moby.cpp', 'fpv = ld32(0x00FCAA40u + 4 * (col + 0x1C2));', 'fpv = ld32(0x00FCAA40u + 4 * (col + 0x1C3));', 'cfab8 FP column'),
    @('r3_native_moby.cpp', 'fpv = ld32(0x00FCAA40u + 4 * (col + 0x242));', 'fpv = ld32(0x00FCAA40u + 4 * (col + 0x243));', 'cfab8 unit-15 FP'),
    @('r3_native_moby.cpp', 'const bool unit7 = (p4 & 6) != 0', 'const bool unit7 = (p4 & 2) != 0', 'cfab8 unit7 bits'),
    @('r3_native_moby.cpp', 'const bool unit15 = unit7 && ld32(W + 0x24) != 0;', 'const bool unit15 = unit7 && ld32(W + 0x20) != 0;', 'cfab8 unit15 base'),
    @('r3_native_moby.cpp', 'newmat || fpv != c.fp ||', 'newmat || false ||', 'cfab8 FP change'),
    @('r3_native_moby.cpp', 'uf(fu(ld32(mat + 0x34)) * fu(ld32(W + 0x2C)))', 'uf(fu(ld32(mat + 0x34)) + fu(ld32(W + 0x2C)))', 'cfab8 c21.y fmuls'),
    @('r3_native_moby.cpp', 'ld32(W + 0x2C))), ld32(mat + 0x60), 0);', 'ld32(W + 0x2C))), ld32(mat + 0x64), 0);', 'cfab8 c21.z'),
    @('r3_native_moby.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0u, 0u);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0u, 0u);', 'cfab8 c22 order'),
    @('r3_native_moby.cpp', 'const uint32_t cull = (ld8(mat + 0x23) & 2u) == 0;', 'const uint32_t cull = (ld8(mat + 0x23) & 1u) == 0;', 'cfab8 cull bit'),
    @('r3_native_moby.cpp', 'if (!(m > fu(ld32(0x00400DD8u)))) return;', 'if (!(m > 2 * fu(ld32(0x00400DD8u)))) return;', 'c20 threshold'),
    @('r3_native_moby.cpp', 'v[j] = v[j] * fu(ld32(t + 4 * j));', 'v[j] = v[j] + fu(ld32(t + 4 * j));', 'c20 scale fmuls'),
    @('r3_native_moby.cpp', 'ld8(mesh + 0x28) : 0u;', 'ld8(mesh + 0x29) : 0u;', 'c20 table index'),
    @('r3_native_moby.cpp', 'if (!(ld8(mat + 0x23) & 0x10)) {', 'if (!(ld8(mat + 0x23) & 0x20)) {', 'c20 no-scale bit'),
    @('r3_native_moby.cpp', 'return d >= 0.0f ? a : b;', 'return d >= 0.0f ? b : a;', 'c20 fsel max'),
    @('r3_native_moby.cpp', 'for (uint32_t j = 0; j < 3; j++) abc[j] = uf(v[j]);', '', 'c20 abc update'),
    @('r3_native_moby.cpp', 's.cst(20, uf(v[0]), uf(v[1]), uf(v[2]), 0x3F800000u);', 's.cst(20, uf(v[0]), uf(v[1]), uf(v[2]), 0u);', 'c20 w'),
    @('r3_native_moby.cpp', 's.reg[0x0A70] = 0; s.reg[0x0310] = 1;', 's.reg[0x0A70] = 0; s.reg[0x0310] = 0;', 'blend 0310'),
    @('r3_native_moby.cpp', 's.reg[0x0318] = 0x03030303u;', 's.reg[0x0318] = 0x03030302u;', 'blend 0318'),
    @('r3_native_moby.cpp', 's.call(9);', 's.call(8);', 'blend block 9'),
    @('r3_native_moby.cpp', 'uf(nudge(fu(c10[3])))', 'c10[3]', 'blend c10.w nudge'),
    @('r3_native_moby.cpp', 'f5 = f1 + f1; f4 = f2; f1 = f2 - f5;', 'f5 = f1 + f1; f4 = f2; f1 = f2 - f1;', 'blend nudge loop step'),
    @('r3_native_moby.cpp', 'f2 = f4 - f5;', 'f2 = f4 - f1;', 'blend nudge loop exit'),
    @('r3_native_moby.cpp', 'const uint32_t c10[4] = {ld32(V + 8),', 'const uint32_t c10[4] = {ld32(V + 4),', 'blend c10.x'),
    @('r3_native_moby.cpp', 's.formats(ld32(0x00CF5824u + 8 * (fk + 0xC))', 's.formats(ld32(0x00CF5824u + 8 * (fk + 0xD))', 'blend formats table'),
    @('r3_native_moby.cpp', 's.packet(((rc >> 2) & 6) + fk);', 's.packet(((rc >> 2) & 0xE) + fk);', 'blend packet mask'),
    @('r3_native_moby.cpp', 'if (hi) v[3] = (float)hi * fu(ld32(0x007953B0u));', 'if (hi) v[3] = (float)(hi + 1) * fu(ld32(0x007953B0u));', 'blend alpha'),
    @('r3_native_moby.cpp', 'fu(ld32(mat + 0x2C)), fu(ld32(0x007953A8u))};', 'fu(ld32(mat + 0x2C)), fu(ld32(0x007953ACu))};', 'blend alpha default'),
    @('r3_native_moby.cpp', 'vm = vge0(t6) ? vm : d[2];', 'vm = vge0(t6) ? vm : d[1];', 'blend max d2'),
    @('r3_native_moby.cpp', 'const float t5 = sm - d[3];', 'const float t5 = sm - d[2];', 'blend max t5'),
    @('r3_native_moby.cpp', 'vm = vge0(t5) ? vm : d[3];', 'vm = vge0(t5) ? vm : vm;', 'blend max d3'),
    @('r3_native_moby.cpp', 'if (!(vm > fu(ld32(0x007953ACu)))) return;', 'if (!(vm > fu(ld32(0x007953B0u)))) return;', 'blend threshold'),
    @('r3_native_moby.cpp', 'for (uint32_t j = 0; j < 4; j++) prev[j] = v[j];', 'for (uint32_t j = 0; j < 3; j++) prev[j] = v[j];', 'blend prev alpha'),
    @('r3_native_moby.cpp', 's.cst(20, uf(v[0]), uf(v[1]), uf(v[2]), uf(v[3]));', 's.cst(20, uf(v[0]), uf(v[1]), uf(v[2]), 0x3F800000u);', 'blend c20.w'),
    @('r3_native_moby.cpp', 'moby::cfab8(L, fc, W, mat, matid, rc & 0xFF, 1, 0)', 'moby::cfab8(L, fc, W, mat, matid, rc & 0xFF, 0, 0)', 'blend cfab8 p5'),
    @('r3_native_moby.cpp', 'const uint32_t bl = (ld32(ld32(W) + 0x14) >> 31) & 1u;', 'const uint32_t bl = (ld32(ld32(W) + 0x14) >> 30) & 1u;', 'blend location bit'),
    @('r3_native_moby.cpp', 's.reg[0x1688] = b + 0xCu;', 's.reg[0x1688] = b + 0x8u;', 'blend 1688'),
    @('r3_native_moby.cpp', 'for (uint32_t j = 0; j < 3; ++j) v[j] = v[j] * fu(ld32(t + 4 * j));', 'for (uint32_t j = 0; j < 2; ++j) v[j] = v[j] * fu(ld32(t + 4 * j));', 'blend scale z'),
    @('r3_native_moby.cpp', 'fpv = ld32(0x00FCAA40u + 4 * (0x1B2u + 8 * unit15', 'fpv = ld32(0x00FCAA40u + 4 * (0x1B3u + 8 * unit15', 'cfab8 0x2000 base'),
    @('r3_native_moby.cpp', '+ 4 * p5pos + 2 * ((p4 & 0x10)', '+ 0 * p5pos + 2 * ((p4 & 0x10)', 'cfab8 0x2000 p5'),
    @('r3_native_moby.cpp', '2 * ((p4 & 0x10) != 0) + unit7));', '2 * ((p4 & 0x20) != 0) + unit7));', 'cfab8 0x2000 p4 bit'),
    @('r3_native_moby.cpp', '2 * ((p4 & 0x10) != 0) + unit7));', '2 * ((p4 & 0x10) != 0)));', 'cfab8 0x2000 unit7'),
    @('r3_native_moby.cpp', 'if (ld16(W + 4) & 0x2000)', 'if (ld16(W + 4) & 0x4000)', 'cfab8 0x2000 bit')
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

