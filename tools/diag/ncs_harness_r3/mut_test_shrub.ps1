# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_shrub.cpp', 's.cst_ea(18, inst + 0x70);', 's.cst_ea(18, inst + 0x60);', 'c18 source inst+0x70'),
    @('r3_native_shrub.cpp', 'c19_leaf(ctx, inst + 0x60, v19);', 'c19_leaf(ctx, inst + 0x70, v19);', 'c19 source inst+0x60'),
    @('r3_native_shrub.cpp', 'ld32(inst + 0x44) & 0x7FFFFFFFu', 'ld32(inst + 0x44) & 0x3FFFFFFFu', '1738 mask'),
    @('r3_native_shrub.cpp', 's.reg[0x181C] = ib & 0x1FFFFFFFu;', 's.reg[0x181C] = ib & 0x0FFFFFFFu;', '181C offset mask'),
    @('r3_native_shrub.cpp', 'ib >> 31 | 0x10u', 'ib >> 31 | 0x20u', '1820 format'),
    @('r3_native_shrub.cpp', '((report << 4) + 0x1000u)', '((report << 4) + 0x1010u)', 'GET_REPORT value'),
    @('r3_native_shrub.cpp', 'if (report) s.clr(1);', 'if (report) s.clr(0);', 'CLEAR_REPORT value'),
    @('r3_native_shrub.cpp', '((flags | c8) + 0x82) * 4));', '((flags | c8) + 0x83) * 4));', 'VP table index 0x82'),
    @('r3_native_shrub.cpp', 'ld32(0x00F23AFCu + 4 * (flags | c8))', 'ld32(0x00F23AFCu + 4 * (flags))', 'VA mask table index'),
    @('r3_native_shrub.cpp', 'fpbase = a2c ? 0x2E7u : 0x2D7u', 'fpbase = a2c ? 0x2D7u : 0x2D7u', 'A2C FP base 0x2E7'),
    @('r3_native_shrub.cpp', 'const bool a2c = ((ld32(recs + 8) >> 8) & 0xFF) != 0;', 'const bool a2c = false;', 'A2C variant byte'),
    @('r3_native_shrub.cpp', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0011u;', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0001u;', 'A2C AA_CONTROL'),
    @('r3_native_shrub.cpp', 's.cst(21, ld32(mat + 0x30), ld32(mat + 0x34), 0, 0);', 's.cst(21, ld32(mat + 0x30), ld32(mat + 0x30), 0, 0);', 'c21 contents'),
    @('r3_native_shrub.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'c22 order'),
    @('r3_native_shrub.cpp', '(0x7Fu - (ld8(mat + 0x38) & 0x7F)) << 24', '(0x7Fu - (ld8(mat + 0x38) & 0x3F)) << 24', '031C alpha ref mask'),
    @('r3_native_shrub.cpp', 's.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0;', 's.reg[0x183C] = (ld8(mat + 0x23) & 1) == 0;', '183C cull bit'),
    @('r3_native_shrub.cpp', 'if (!(flags & 4)) {', 'if (!(flags & 6)) {', 'flags&4 independent of flags&2'),
    @('r3_native_shrub.cpp', 's.reg[0x1690] = 0x80000014u;', 's.reg[0x1690] = 0x80000018u;', 'prologue 1690 value'),
    @('r3_native_shrub.cpp', 's.cst_ea(25 + j, rows + 0x10 * j);', 's.cst_ea(25 + j, rows + 0x10 * (2 - j));', 'c25..27 row order'),
    @('r3_native_shrub.cpp', 's.reg[0x1E98] = 0x01001000u;', 's.reg[0x1E98] = 0x01000000u;', 'prologue 1E98'),
    @('r3_native_shrub.cpp', 's.reg[0x0A00] = w << sh | x;', 's.reg[0x0A00] = w << sh | y;', 'viewport horizontal origin'),
    @('r3_native_shrub.cpp', 's.reg[0x0A20] = uf((float)x + sw);', 's.reg[0x0A20] = uf((float)x);', 'viewport offset x'),
    @('r3_native_shrub.cpp', 'uf(sy) ^ ld32(0x0078D8E4u)', 'uf(sy)', 'viewport y scale flip'),
    @('r3_native_shrub.cpp', 's.reg[0x0398] = 0x3F800000u;', 's.reg[0x0398] = 0x3F000000u;', 'CLIP_MAX'),
    @('r3_native_shrub.cpp', 's.reg[0x0A38] = uf(fu(one) - fu(mz));', 's.reg[0x0A38] = one;', 'viewport z scale'),
    @('r3_native_shrub.cpp', 'idx < rep_n ? rep_base + idx : 0', 'rep_base + idx', 'report index range check'),
    @('r3_native_shrub.cpp', 's.reg[0x168C] = 0x80000010u; s.reg[0x1690] = 0x80000014u;', 's.reg[0x168C] = 0x80000010u;', 'omit prologue 1690'),
    @('r3_native_shrub.cpp', 'for (uint32_t j = 0; j < 3; j++) s.cst_ea(25 + j', 'for (uint32_t j = 0; j < 2; j++) s.cst_ea(25 + j', 'omit c27'),
    @('r3_native_shrub.cpp', 's.reg[0x0A70] = 1; s.reg[0x0A74] = 1;', 's.reg[0x0A70] = 1;', 'omit 0A74'),
    @('r3_native_shrub.cpp', 's.reg[0x0A3C] = 0;', '', 'omit viewport 0A3C'),
    @('r3_native_shrub2.cpp', '(float)a * fu(ld32(k + 8))', '(float)a * fu(ld32(k + 4))', '0x3E alpha scale [k+8]'),
    @('r3_native_shrub2.cpp', 'if (!(a | prev)) return;', 'if (!a) return;', '0x3E alpha: reset to 1 after a nonzero byte'),
    @('r3_native_shrub2.cpp', ': fu(ld32(k));', ': 0.5f;', '0x3E alpha of a 0 byte [k]'),
    @('r3_native_shrub2.cpp', 'e = e + e;', 'e = e * 4.0f;', '0x3E c10 eps doubling'),
    @('r3_native_shrub2.cpp', 'ld32(cfg + 8), ld32(cfg + 0x18), ld32(cfg + 0x28)', 'ld32(cfg + 8), ld32(cfg + 0x28), ld32(cfg + 0x18)', '0x3E c10 component order'),
    @('r3_native_shrub2.cpp', 's.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), 3);', 's.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), 0xFFFFFFFFu);', '0x3E format mask 3'),
    @('r3_native_shrub2.cpp', 's.reg[0x0318] = 0x03030303u; s.reg[0x183C] = 1;', 's.reg[0x0318] = 0x03030303u;', '0x3E omit 183C'),
    @('r3_native_shrub2.cpp', 's.reg[0x0318] = 0x03030303u;', 's.reg[0x0318] = 0x03030302u;', '0x3E blend 0318'),
    @('r3_native_shrub2.cpp', 'ld32(0x00FE8584u)', 'ld32(0x00FE8580u)', '0x3E VP slot 0x61'),
    @('r3_native_shrub2.cpp', 's.reg[0x1684] = 0x80000008u;', '', '0x3E omit 1684'),
    @('r3_native_shrub2.cpp', 's.cst(20, ONE, ONE, ONE, ONE);', '', '0x3E omit prologue c20'),
    @('r3_native_shrub2.cpp', 'ld32(inst + 0x44) & 0x7FFFFFFFu', 'ld32(inst + 0x44)', '0x3E 1738 bit 31 mask'),
    @('r3_native_shrub2.cpp', 's.cst_ea(18, inst + 0x70);', 's.cst_ea(18, inst + 0x60);', '0x3E c18 source'),
    @('r3_native_shrub2.cpp', 's.reg[0x0A70] = 0; s.reg[0x0310] = 1;', 's.reg[0x0A70] = 1; s.reg[0x0310] = 1;', '0x3E 0A70 = 0'),
    @('r3_native_shrub_main.cpp', '(r7 ? 0x20u : 0u)', '(r7 ? 0x00u : 0u)', 'r7 FP index + 0x20'),
    # (dropping 'if (r7) s.fp_program(fp);' is equivalent for the oracle: it re-emits 08E4 with the same value, and the ring-copy case is UNPREDICTED),
    @('r3_native_shrub2.cpp', 'shrub_material(s, mc, kind, mat, 0, inst, w8 & 0xFF, true);', 'shrub_material(s, mc, kind, mat, 0, inst, w8 & 0xFF, false);', '0x38/0x39 r7 = 1'),
    @('r3_native_shrub2.cpp', '(ld16(rec + 2) >> 12) & 2', '(ld16(rec + 2) >> 12) & 4', '0x38 flag bit 2'),
    @('r3_native_shrub2.cpp', 's.call(4);', 's.call(5);', '0x38 block 4'),
    @('r3_native_shrub2.cpp', 'ld32(0x00CF5878u), ~0u)', 'ld32(0x00CF5878u), 0x1Fu)', '0x38 format mask ~0'),
    @('r3_native_shrub2.cpp', 'kind = f ? SHM_16F0 : SHM_1D40;', 'kind = f ? SHM_1D40 : SHM_16F0;', '0x38 helper 16F0 / 1D40'),
    @('r3_native_shrub2.cpp', 's.call(6);', 's.call(5);', '0x39 block 6'),
    @('r3_native_shrub2.cpp', 'ld32(0x00CF5870u), 0x1F);', 'ld32(0x00CF5870u), 0x0F);', '0x39 format mask 0x1F'),
    @('r3_native_shrub2.cpp', 'ShrubMatKind kind = SHM_2370;', 'ShrubMatKind kind = SHM_1D40;', '0x39 helper 2370'),
    @('r3_native_shrub2.cpp', 's.packet((w8 >> 2) & 0x3F);', 's.packet((w8 >> 3) & 0x3F);', '0x38/0x39 packet index'),
    @('r3_native_shrub2.cpp', 's.reg[0x1690] = 0x80000014u;', 's.reg[0x1690] = 0x80000018u;', '0x38/0x39 1690')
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

