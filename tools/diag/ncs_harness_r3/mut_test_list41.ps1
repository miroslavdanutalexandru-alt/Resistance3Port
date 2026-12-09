# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test_list41.ps1 [-Only <n>]
param([int]$Only = -1, [int]$TruncBase = 4)   # TruncBase: TRUNC runs reported by the unmutated harness
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

# 0x41 (0072BCB4). 7 (unit cache skip) is only caught by word_oracle_r3 --strict-inherited (5cc9a7b; checked with a strict
# copy: frame 731 FAILs 184C 'fifo never wrote it', unmutated frames 730-737 strict-clean). Units 5 / 6 / 13 and tex 0 go
# through the shared Ncs::texture (00B7DDA4, unpredicted): no mutants there.
$muts = @(
    @('r3_native_misc.cpp', 's.reg[0x0304] = 1; s.reg[0x0308] = 0x202;', 's.reg[0x0304] = 0; s.reg[0x0308] = 0x202;', '0x41 0304 = 1'),
    @('r3_native_misc.cpp', 's.reg[0x0308] = 0x202; s.reg[0x030C] = 0;', 's.reg[0x0308] = 0x203; s.reg[0x030C] = 0;', '0x41 0308 = 0x202'),
    @('r3_native_misc.cpp', 's.reg[0x0308] = 0x202; s.reg[0x030C] = 0;', 's.reg[0x0308] = 0x202; s.reg[0x030C] = 0x80;', '0x41 030C = 0'),
    @('r3_native_misc.cpp', 's.reg[0x030C] = 0; s.reg[0x183C] = 0;
    formats6', 's.reg[0x030C] = 0; s.reg[0x183C] = 1;
    formats6', '0x41 183C = 0'),
    @('r3_native_misc.cpp', 'ld32(0x00CF5900u), ~0u);
    s.vp(ld32(VPTAB + 0x264));', 'ld32(0x00CF5900u), 3u);
    s.vp(ld32(VPTAB + 0x264));', '0x41 formats mask'),
    @('r3_native_misc.cpp', 's.vp(ld32(VPTAB + 0x264));', 's.vp(ld32(VPTAB + 0x260));', '0x41 VP +0x264'),
    @('r3_native_misc.cpp', 'if (!n || room() < 0x8000u) return true;
    auto unit', 'if (!n) return true;
    auto unit', '0x41 room check', 'trunc'),
    @('r3_native_misc.cpp', 'if (s.tex[u] == t) return;', 'if (s.tex[u] == t && u != 3) return;', '0x41 unit cache (unit 3 always)'),
    @('r3_native_misc.cpp', 'for (uint32_t j = 0; j < 7; j++) s.reg[0x1A00 + 0x20 * u + 4 * j]', 'for (uint32_t j = 0; j < 6; j++) s.reg[0x1A00 + 0x20 * u + 4 * j]', '0x41 unit 7 words'),
    @('r3_native_misc.cpp', 's.reg[0x1A00 + 0x20 * u + 4 * j] = ld32(t + 4 * j);', 's.reg[0x1A00 + 0x20 * u + 4 * j] = ld32(t + 4 * j + 4);', '0x41 unit word offset'),
    @('r3_native_misc.cpp', 's.reg[0x1840 + 4 * u] = ld32(t + 0x1C);', 's.reg[0x1840 + 4 * u] = ld32(t + 0x18);', '0x41 unit 1840 word'),
    @('r3_native_misc.cpp', 's.reg[0x1840 + 4 * u] = ld32(t + 0x1C);', 's.reg[0x1840 + 4 * u + 4] = ld32(t + 0x1C);', '0x41 unit 1840 register'),
    @('r3_native_misc.cpp', 'unit(2, ld32(mat + 8));', 'unit(2, ld32(mat + 0xC));', '0x41 unit 2 = mat[2]'),
    @('r3_native_misc.cpp', 'unit(3, ld32(mat + 0xC));', 'unit(3, ld32(mat + 8));', '0x41 unit 3 = mat[3]'),
    @('r3_native_misc.cpp', 'unit(2, ld32(mat + 8));
            unit(3, ld32(mat + 0xC));', 'unit(2, ld32(mat + 8));', '0x41 unit 3 dropped'),
    @('r3_native_misc.cpp', 'if (ld8(obj + 0x35) || ld32(0x012AF314u))', 'if (ld8(obj + 0x35))', '0x41 [0x012AF314] flag'),
    @('r3_native_misc.cpp', 'if (ld8(obj + 0x35) || ld32(0x012AF314u))', 'if (ld32(0x012AF314u))', '0x41 obj.b35'),
    @('r3_native_misc.cpp', 'if (ld8(obj + 0x35) || ld32(0x012AF314u))', 'if (ld8(obj + 0x34) || ld32(0x012AF314u))', '0x41 b35 offset'),
    @('r3_native_misc.cpp', '{ unit(1, ld32(mat + 4)); f = FPTAB + 0xBE8; }', '{ f = FPTAB + 0xBE8; }', '0x41 unit 1 dropped'),
    @('r3_native_misc.cpp', '{ unit(1, ld32(mat + 4)); f = FPTAB + 0xBE8; }', '{ unit(1, ld32(mat)); f = FPTAB + 0xBE8; }', '0x41 unit 1 = mat[1]'),
    @('r3_native_misc.cpp', '{ unit(1, ld32(mat + 4)); f = FPTAB + 0xBE8; }', '{ unit(1, ld32(mat + 4)); f = FPTAB + 0xBEC; }', '0x41 FP 0xBE8'),
    @('r3_native_misc.cpp', 'uint32_t f = FPTAB + 0xBEC;', 'uint32_t f = FPTAB + 0xBE8;', '0x41 FP 0xBEC'),
    @('r3_native_misc.cpp', 'for (uint32_t j = 0; j < 10; j++) s.cst_ea(83 + j, dat + 0x10 + 16 * j);', 'for (uint32_t j = 0; j < 9; j++) s.cst_ea(83 + j, dat + 0x10 + 16 * j);', '0x41 c83 count'),
    @('r3_native_misc.cpp', 'for (uint32_t j = 0; j < 10; j++) s.cst_ea(83 + j, dat + 0x10 + 16 * j);', 'for (uint32_t j = 0; j < 10; j++) s.cst_ea(83 + j, dat + 0x20 + 16 * j);', '0x41 c83 source'),
    @('r3_native_misc.cpp', 'for (uint32_t j = 0; j < 10; j++) s.cst_ea(83 + j, dat + 0x10 + 16 * j);', 'for (uint32_t j = 0; j < 10; j++) s.cst_ea(84 + j, dat + 0x10 + 16 * j);', '0x41 c83 base'),
    @('r3_native_misc.cpp', 'const uint32_t mat = list_object(ctx, s, obj, made);
            unit(2', 'const uint32_t mat = ld32(0x012B6500u) + ld16(obj + 0x30) * 0x80;
            unit(2', '0x41 object call (72B098)'),
    @('r3_native_misc.cpp', '            s.fp(ld32(f));
            prev = obj;', '            prev = obj;', '0x41 FP per object'),
    @('r3_native_misc.cpp', 's.reg[0x1714] = 0;
    const uint32_t first', 's.reg[0x1714] = 1;
    const uint32_t first', 'list 1714 = 0')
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

