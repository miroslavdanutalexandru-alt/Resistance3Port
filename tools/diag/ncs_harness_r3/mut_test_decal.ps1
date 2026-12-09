# Mutation test for the R3 native 0x5C decal dispatcher model (r3_native_decal.cpp): one-token edits of a copy of the model
# source (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# Not judgeable at word level: epilogue-only state after the last draw (0328 / 0A70 / 0310 / 1738 / c[7] restore); the first
# 1750 = 2 of 007101E8's zero-format path (a later 1750 = 2 in the same path: an equivalent mutant at state level); 0070E890's
# texture value caches (a repeated texture write leaves the same state). Dropped after the 60-mutation sweep:
# undetectable by the oracle (not equivalent): an extra 1750 = 2 before 007101E8's objects (the guest never writes 1750
# before that draw, so the oracle has no baseline for it); equivalent at state level: 007124D8's alpha fsel >= vs > (k0 = 0.0: only -0 differs, and alpha is only compared with th) and clamp >= vs >
# (f1 == k1 returns 1.0 either way); fp_full / vp_force cache bypass (a re-emitted identical program leaves the same state).
# usage: mut_test_decal.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_decal.cpp', 's.reg[0x1740 + 4 * (uint32_t)ld8(e)] = (uint32_t)ld8(e + 3) << 8', 's.reg[0x1740 + 4 * (uint32_t)ld8(e)] = (uint32_t)ld8(e + 3) << 4', 'format entry e[3] shift'),
    @('r3_native_decal.cpp', '<< 4 | ld8(e + 1);', '<< 4 | ld8(e + 2);', 'format entry e[1]'),
    @('r3_native_decal.cpp', 'uint32_t list = ld32(S + 0x24), count = ld16(S + 0x18);', 'uint32_t list = ld32(S + 0x24), count = ld16(S + 0x1A);', 'object count'),
    @('r3_native_decal.cpp', 'if (sub != 3 && ld32(a + 0x120)) { list = ld32(a + 0x120); count = 1; }', 'if (sub != 3 && ld32(a + 0x120)) { list = ld32(a + 0x120); count = 2; }', 'override count'),
    @('r3_native_decal.cpp', 'uint64_t mask = (uint64_t)ld32(a + 0x118) << 32 | ld32(a + 0x11C);', 'uint64_t mask = (uint64_t)ld32(a + 0x11C) << 32 | ld32(a + 0x118);', 'mask word order'),
    @('r3_native_decal.cpp', 'const uint32_t obj = objs + 0x40 * j;', 'const uint32_t obj = objs + 0x30 * j;', 'object stride'),
    @('r3_native_decal.cpp', 'if (ld8(obj + 0x27) & 3) continue;', 'if (ld8(obj + 0x27) & 1) continue;', 'object skip bits'),
    @('r3_native_decal.cpp', 'const uint32_t loc = ld32(inst + 0x14) >> 31;', 'const uint32_t loc = ld32(inst + 0x10) >> 31;', 'location word'),
    @('r3_native_decal.cpp', 's.reg[0x1684] = v + 8;', 's.reg[0x1684] = v + 4;', '1684 offset'),
    @('r3_native_decal.cpp', 's.reg[0x1688] = v + 0xC;', 's.reg[0x1688] = v + 8;', '1688 offset'),
    @('r3_native_decal.cpp', 'if (sub == 0) s.reg[0x1690] = v + 0x14;', 'if (sub == 0) s.reg[0x1690] = v + 0x10;', 'sub0 1690'),
    @('r3_native_decal.cpp', 'const uint32_t fb = ld8(obj + 0xD);', 'const uint32_t fb = ld8(obj + 0xE);', 'format byte'),
    @('r3_native_decal.cpp', 'fmt(t); fmt(t + 4); fmt(t + 8); fmt(t + 0x10);', 'fmt(t); fmt(t + 4); fmt(t + 8); fmt(t + 0xC);', 'sub0 4th entry'),
    @('r3_native_decal.cpp', 'vp = ld32(0x00FE8400u + 0x314);', 'vp = ld32(0x00FE8400u + 0x318);', 'sub0 VP nonzero'),
    @('r3_native_decal.cpp', 'vp = ld32(0x00FE8400u + 0x310);', 'vp = ld32(0x00FE8400u + 0x30C);', 'sub0 VP zero'),
    @('r3_native_decal.cpp', 'fmt(t); fmt(t + 4);
                            s.reg[0x1748] = 2;', 'fmt(t); fmt(t + 4);', 'sub1/2 zero 1748'),
    @('r3_native_decal.cpp', '(sub == 5 ? 0x9Eu : 0x9Au)', '(sub == 5 ? 0x9Eu : 0x9Bu)', 'sub1/2 VP index'),
    @('r3_native_decal.cpp', 'if (!L.ceb20(obj, inst, 0, vpswap, -1)) return false;', 'if (!L.ceb20(obj, inst, 0, false, -1)) return false;', 'vpswap'),
    @('r3_native_decal.cpp', 'const bool vpswap = (ld16(b + 4) & 0x8000) != 0;', 'const bool vpswap = (ld16(b + 4) & 0x4000) != 0;', 'vpswap bit'),
    @('r3_native_decal.cpp', 's.reg[0x0330] = eq; s.reg[0x0334] = ref;', 's.reg[0x0330] = eq; s.reg[0x0334] = 0;', 'blend ref'),
    @('r3_native_decal.cpp', 's.reg[0x033C] = 0x1E00; s.reg[0x0340] = 0x1E00; s.reg[0x0344] = dst;', 's.reg[0x033C] = 0x1E00; s.reg[0x0340] = 0x1E00; s.reg[0x0344] = 0x1E00;', 'blend dst'),
    @('r3_native_decal.cpp', 's.cst(7, ld32(V), ld32(V + 4), ld32(V + 8), last ? ld32(V + 0xC) : 0u);', 's.cst(7, ld32(V), ld32(V + 4), ld32(V + 8), ld32(V + 0xC));', 'c7 w'),
    @('r3_native_decal.cpp', 'blend_state(s, 0x207, 0, 0x1E01);', 'blend_state(s, 0x207, 0xFD, 0x1E01);', 'sub0 blend ref'),
    @('r3_native_decal.cpp', 's.reg[0x0A70] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;', 's.reg[0x0A70] = 1; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;', 'sub0 0A70'),
    @('r3_native_decal.cpp', 'blend_state(s, 0x207, 0xFD, 0x1E01);', 'blend_state(s, 0x205, 0xFD, 0x1E01);', 'sub1 blend eq'),
    @('r3_native_decal.cpp', 's.reg[0x0A70] = 1; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;', 's.reg[0x0A70] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;', 'sub1 0A70'),
    @('r3_native_decal.cpp', 'blend_state(s, 0x205, 0xFD, 0x1E00);', 'blend_state(s, 0x205, 0xFD, 0x1E01);', 'sub2 blend dst'),
    @('r3_native_decal.cpp', 's.reg[0x0A6C] = 0x204;', 's.reg[0x0A6C] = 0x203;', 'sub2 0A6C'),
    @('r3_native_decal.cpp', 's.reg[0x0314] = 0x03020302u;', 's.reg[0x0314] = 0x03030302u;', '0314'),
    @('r3_native_decal.cpp', 'if (!(al < th || al == th)) {', 'if (!(al < th)) {', 'alpha threshold eq'),
    @('r3_native_decal.cpp', 'if (!W) return fu(ld32(0x007101D0u));', 'if (!W) return fu(ld32(0x007101D4u));', 'alpha W=0'),
    @('r3_native_decal.cpp', 'if (opd != prev) { prev = opd; flags = 0x102; }', 'if (opd != prev) { prev = opd; flags = 0x2; }', 'flag 0x100'),
    @('r3_native_decal.cpp', 'if (i + 1 >= n || ld32(rec + stride + 0xC) != prev) flags |= 0x200;', 'if (i + 1 >= n) flags |= 0x200;', 'flag 0x200 next OPD'),
    @('r3_native_decal.cpp', 'const uint32_t W = ld32(ld32(a + 0x160 + 4 * (uint32_t)ld16(b + 0x3A)) + 4);', 'const uint32_t W = ld32(ld32(a + 0x160 + 4 * (uint32_t)ld16(b + 0x38)) + 4);', 'W index'),
    @('r3_native_decal.cpp', 'fp_full(fp);
        const float al', 'fp_prog(fp);
        const float al', 'sub2 header every call'),
    @('r3_native_decal.cpp', 'if (typed) s.reg[0x168C] = v + 0x10;', 'if (typed) s.reg[0x168C] = v + 0xC;', 'typed 168C'),
    @('r3_native_decal.cpp', 'if (typed) fmt(t + 0xC);', '', 'typed 4th entry'),
    @('r3_native_decal.cpp', 'if (typed) s.reg[0x174C] = 2;', '', 'typed zero 174C'),
    @('r3_native_decal.cpp', '(sub == 5 ? 0x9Eu', '(sub == 5 ? 0x9Fu', 'E890 VP index'),
    @('r3_native_decal.cpp', 'if (sub != 3 && ld32(a + 0x120))', 'if (ld32(a + 0x120))', 'D7B0 no override'),
    @('r3_native_decal.cpp', 'if (sub == 3) s.reg[0x0A6C] = 0x207;', 'if (sub == 3) s.reg[0x0A6C] = 0x203;', 'D7B0 0A6C'),
    @('r3_native_decal.cpp', 'fp_full(ld32(sub == 3 ? 0x00FCB77Cu : 0x00FCAA74u));', 'fp_full(ld32(sub == 3 ? 0x00FCB780u : 0x00FCAA74u));', 'D7B0 FP'),
    @('r3_native_decal.cpp', 'fp_full(ld32(sub == 3 ? 0x00FCB77Cu : 0x00FCAA74u));', 'fp_full(ld32(sub == 3 ? 0x00FCB77Cu : 0x00FCB780u));', 'E038 FP'),
    @('r3_native_decal.cpp', 's.reg[0x0324] = 0; s.reg[0x0370] = 0;', 's.reg[0x0324] = 0; s.reg[0x0370] = 0xFFF0u;', 'typed 0370'),
    @('r3_native_decal.cpp', 's.reg[0x0A70] = 1; s.reg[0x0A74] = 1;
            if (sub == 3) s.reg[0x0A6C] = 0x207;', 's.reg[0x0A70] = 0; s.reg[0x0A74] = 1;
            if (sub == 3) s.reg[0x0A6C] = 0x207;', 'typed 0A70'),
    @('r3_native_decal.cpp', 'fp_full(ld32(0x00FCB780u));', 'fp_full(ld32(0x00FCB77Cu));', 'E890 FP'),
    @('r3_native_decal.cpp', 's.reg[0x0314] = 0x80038003u;', 's.reg[0x0314] = 0x80038004u;', 'E890 0314'),
    @('r3_native_decal.cpp', 's.reg[0x031C] = 0x4F0F0F0Fu;', 's.reg[0x031C] = 0x4F0F0F0Eu;', 'E890 031C'),
    @('r3_native_decal.cpp', 's.reg[0x0A70] = 0; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;
            g0', 's.reg[0x0A70] = 1; s.reg[0x0A74] = 1; s.reg[0x0310] = 1;
            g0', 'E890 0A70'),
    @('r3_native_decal.cpp', 's.reg[0x1A00 + 0x20 * u + 4 * w]', 's.reg[0x1A00 + 0x10 * u + 4 * w]', 'tex unit stride'),
    @('r3_native_decal.cpp', 's.reg[0x1840 + 4 * u] = ld32(d + 0x1C);', 's.reg[0x1840 + 4 * u] = ld32(d + 0x18);', 'tex 1840 word'),
    @('r3_native_decal.cpp', 'ld32(0x012B6500u) + 0x80u * ld16(obj + 8);', 'ld32(0x012B6500u) + 0x80u * ld16(obj + 0xA);', 'material index'),
    @('r3_native_decal.cpp', 't1 = ld32(mat + 4);', 't1 = ld32(mat + 8);', 'unit 1 texture'),
    @('r3_native_decal.cpp', 'return d.run(pairs, n, 0x20);', 'return d.run(pairs, n);', 'pairs stride'),
    @('r3_native_decal.cpp', 'ld32(rec + stride + 0xC) != prev', 'ld32(rec + 0x10 + 0xC) != prev', 'pairs next OPD'),
    @('r3_native_decal.cpp', 'if (t1 && t1 != g1) { tex_inline(1, t1); g1 = t1; }', 'if (t1 && t1 != g0) { tex_inline(1, t1); g1 = t1; }', 'unit 1 cache'),
    @('r3_native_decal.cpp', 's.reg[0x1750] = 2; s.reg[0x1754] = 2;
        if (!objects(5', 's.reg[0x1754] = 2;
        if (!objects(5', 'E890 1750')
)
# a mutant that turns a judged run into an unsupported (SKIPPED) one is caught too: compare the SKIPPED count with the
# unmutated model's
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { 'pwsh' } else { 'powershell' }
function Skipped([string]$o) { if ($o -match 'SKIPPED runs: (\d+)') { [int]$Matches[1] } else { 0 } }
$base = Skipped (& $ps -NoProfile -File "$here\run_harness.ps1" -NoExtract 2>&1 | Out-String)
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
    $out = & $ps -NoProfile -File "$here\run_harness.ps1" -NoExtract -Src $mutdir 2>&1 | Out-String
    $rc = $LASTEXITCODE
    $total++
    $ok = $rc -ne 0 -or (Skipped $out) -ne $base
    if ($ok) { $caught++ }
    $line = ($out -split "`n" | Where-Object { $_ -match '^Result:|MISMATCH|FAIL' } | Select-Object -First 1)
    $rows += ('{0,2} {1,-7} {2} :: {3}' -f $k, ($(if ($ok) { 'caught' } else { 'MISSED' })), $m[3], "$line".Trim())
    Write-Host $rows[-1]
}
Write-Host "mutations caught: $caught/$total"
if ($caught -ne $total) { exit 1 }
exit 0

