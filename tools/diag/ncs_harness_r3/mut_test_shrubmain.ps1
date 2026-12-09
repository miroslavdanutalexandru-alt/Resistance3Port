# Mutation test for the R3 shrub main model (r3_native_shrub_main.cpp, buckets 0x21 / 0x22 / 0x25 / 0x26, frames 400-411):
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test_shrubmain.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$muts = @(
    @('r3_native_shrub_main.cpp', 's.call(4); s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), ~0u);', 's.call(5); s.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), ~0u);', '0x21 flags&2 block 4'),
    @('r3_native_shrub_main.cpp', 's.formats(ld32(0x00CF587Cu), ld32(0x00CF5878u), ~0u);', 's.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), ~0u);', '0x21 second format table'),
    @('r3_native_shrub_main.cpp', 'ld32(0x00CF5878u), ~0u)', 'ld32(0x00CF5878u), 0x7u)', '0x21 format mask ~0'),
    @('r3_native_shrub_main.cpp', 'if (flags != prev) {', 'if (true) {', '0x21 block only on flag change'),
    @('r3_native_shrub_main.cpp', 's.packet((r17 >> 2) & 0x3F);', 's.packet((r17 >> 3) & 0x3F);', '0x21 packet index'),
    @('r3_native_shrub_main.cpp', '(flags & 2) ? SHM_16F0 : SHM_1D40, mat, mat2, inst, r17 & 0xFF);', '(flags & 4) ? SHM_16F0 : SHM_1D40, mat, mat2, inst, r17 & 0xFF);', '0x21 helper by flags&2'),
    @('r3_native_shrub_main.cpp', 'shrub_material(s, mc, SHM_2370, mat, mat2, inst, r12 & 0xFF);', 'shrub_material(s, mc, SHM_1D40, mat, mat2, inst, r12 & 0xFF);', '0x22 helper 2370'),
    @('r3_native_shrub_main.cpp', 's.packet(((r12 >> 2) & 0x3F) + (mat2 ? 8 : 0));', 's.packet(((r12 >> 2) & 0x3F));', '0x22 packet +8 with mat2'),
    @('r3_native_shrub_main.cpp', 's.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), 0x1F);', 's.formats(ld32(0x00CF5874u), ld32(0x00CF5870u), 0x0F);', '0x22 format mask 0x1F'),
    @('r3_native_shrub_main.cpp', '    s.call(6);', '    s.call(5);', '0x22 block 6'),
    @('r3_native_shrub_main.cpp', 'const uint32_t base = kind == SHM_16F0 ? 0xB2u', 'const uint32_t base = kind == SHM_16F0 ? 0xB3u', 'FP base 0xB2'),
    @('r3_native_shrub_main.cpp', 'kind == SHM_1D40 ? 0x132u : 0x1C2u', 'kind == SHM_1D40 ? 0x132u : 0x1C3u', 'FP base 0x1C2'),
    @('r3_native_shrub_main.cpp', '(((mat2 ? 0x40u : 0u) | sel) + base)', '(((mat2 ? 0x20u : 0u) | sel) + base)', 'FP mat2 select 0x40'),
    @('r3_native_shrub_main.cpp', 's.cst(4, x, y, x, fmul_bits(x, k2));', 's.cst(4, x, y, y, fmul_bits(x, k2));', 'c4 z = x'),
    @('r3_native_shrub_main.cpp', 'fmul_bits(uf((float)ld16(inst + 0x6A)), k1)', 'fmul_bits(uf((float)ld16(inst + 0x68)), k1)', 'c4 y source 0x6A'),
    @('r3_native_shrub_main.cpp', 's.cst(4, x, y, x, fmul_bits(x, k2));', 's.cst(4, x, y, x, x);', 'c4 w scale'),
    @('r3_native_shrub_main.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'c22 order'),
    @('r3_native_shrub_main.cpp', 's.reg[0x183C] = (ld8(inst + 0x56) & 2) == 0;', 's.reg[0x183C] = (ld8(inst + 0x56) & 1) == 0;', '183C cull bit'),
    @('r3_native_shrub_main.cpp', 'fmul_bits(ld32(mat + 0x34), ld32(inst + 0x6C)), 0, 0);', 'ld32(mat + 0x34), 0, 0);', 'c21.y scale'),
    @('r3_native_shrub_main.cpp', 'if (kind == SHM_1D40) s.fp(fp);', 'if (kind == SHM_16F0) s.fp(fp);', '1D40 early FP re-point'),
    @('r3_native_shrub_main.cpp', 'if (m2 != c.mat2 || fdiff) {', 'if (m2 != c.mat2) {', 'mat2 change on FP change'),
    @('r3_native_shrub_main.cpp', 'if (changed) s.fp(fp);', 'if (mdiff) s.fp(fp);', 'FP re-point on any change'),
    @('r3_native_shrub_main.cpp', 's.reg[0x1738] = ld32(inst + 0x44) & 0x7FFFFFFFu;', 's.reg[0x1738] = ld32(inst + 0x44);', '0x21 1738 mask (first match: main21)'),
    @('r3_native_shrub_main.cpp', 's.cst_ea(18, inst + 0x70);', 's.cst_ea(18, inst + 0x60);', 'c18 source (first match: main21)'),
    @('r3_native_shrub_main.cpp', 'c19(ctx, inst + 0x60, v19);', 'c19(ctx, inst + 0x70, v19);', 'c19 source (first match: main21)'),
    @('r3_native_shrub_main.cpp', '(r ? 0x02000000u : 0x01000000u) | ((r << 4) + 0x1000u)', '(r ? 0x02000000u : 0x01000000u) | ((r << 4) + 0x1010u)', '1E98 report offset'),
    @('r3_native_shrub_main.cpp', 'return idx < ld32(0x012C93E8u) ? ld32(0x012C93ECu) + idx : 0;', 'return ld32(0x012C93ECu) + idx;', 'report range check'),
    @('r3_native_shrub_main.cpp', 's.reg[0x1820] = ib >> 31 | 0x10u;', 's.reg[0x1820] = ib >> 31 | 0x20u;', '1820 format'),
    @('r3_native_shrub_main.cpp', 's.reg[0x181C] = ib & 0x1FFFFFFFu;', 's.reg[0x181C] = ib & 0x0FFFFFFFu;', '181C mask'),
    @('r3_native_shrub_main.cpp', 'if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }', 'if (gate) { s.reg[0x0A6C] = 0x203; s.reg[0x0A70] = 0; }', 'gate 0A6C'),
    @('r3_native_shrub_main.cpp', 'else s.reg[0x0A70] = 1;', 'else s.reg[0x0A70] = 0;', 'gate closed 0A70'),
    @('r3_native_shrub_main.cpp', 's.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u);', 's.cst(20, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0);', 'c20'),
    @('r3_native_shrub_main.cpp', 's.reg[0x168C] = 0x80000010u; s.reg[0x1690] = 0x80000014u;', 's.reg[0x168C] = 0x80000010u;', 'prologue 1690'),
    @('r3_native_shrub_main.cpp', 'if (r < 0x8000) return false;', 'if (r < 0x6000) return false;', 'room threshold'),
    @('r3_native_shrub_main.cpp', 'if (flags & 8) { s.unsupported = true; return false; }', 'if (flags & 8) { }', 'flags&8 unsupported'),
    @('r3_native_shrub_main.cpp', 'bool shrub_far_25(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) { far_viewport(s);', 'bool shrub_far_25(ppu_context* ctx, uint32_t /*bucket*/, uint32_t recs, uint32_t n, Ncs& s) {', '0x25 far viewport'),
    @('r3_native_shrub_main.cpp', 'uf(sy) ^ ld32(0x0078D8E4u)', 'uf(sy)', 'far viewport y flip'),
    @('r3_native_shrub_main.cpp', 's.reg[0x0A38] = uf(fu(one) - fu(mz));', 's.reg[0x0A38] = one;', 'far viewport z scale')
)
# fast path: only r3_native_shrub_main.cpp is mutated, so the other objects of the last run_harness.ps1 build are reused
# (run run_harness.ps1 once first); each mutant = one compile + link + harness + oracle
$gen = "$here\gen"
$inc = "-I`"$root\recompiled`" -I`"$root\project`" -I`"$root\ps3recomp\runtime\ppu`" -I`"$root\ps3recomp\include`""
$flags = '/nologo /O1 /EHsc -std:c++20 -MD -fno-strict-aliasing -fwrapv /GS- -w -DNDEBUG -DPPU_NO_INLINE_LOADS -DPPU_NO_INLINE_STORES'
$objs = 'ncs_harness', 'r3_native', 'r3_native_tie', 'r3_native_tie_main', 'r3_native_tie_far', 'r3_native_shrub', 'lifted' | ForEach-Object { "`"$gen\$_.obj`"" }
foreach ($o in 'ncs_harness', 'r3_native', 'r3_native_shrub', 'lifted') { if (-not (Test-Path "$gen\$o.obj")) { throw "run run_harness.ps1 first ($o.obj missing)" } }
$elf = @("$root\game\EBOOT.elf", "D:\Games\Resistance3Port\game\EBOOT.elf") | Where-Object { Test-Path $_ } | Select-Object -First 1
function Run-Mut([string]$dir) {
    $bat = "$gen\mut_sm.bat"
    @"
@call "$root\tools\toolchain_env.bat" >nul
cd /d "$gen"
clang-cl $flags -I"$dir" $inc /c "$dir\r3_native_shrub_main.cpp" /Fo"$gen\mut_sm.obj" || exit /b 1
clang-cl /nologo $($objs -join ' ') "$gen\mut_sm.obj" /Fe"$gen\mut_sm.exe" || exit /b 1
"@ | Set-Content -Encoding ascii $bat
    $b = & $env:ComSpec /c "`"$bat`"" 2>&1 | Out-String
    if ($LASTEXITCODE) { return "BUILD FAILED $b" }
    $o = "$gen\mut_out"; New-Item -ItemType Directory -Force $o | Out-Null; Get-ChildItem $o -File | Remove-Item -Force
    $env:R3_NATIVE = 'shadow'; $env:R3_NATIVE_EMIT = '1'
    & "$gen\mut_sm.exe" $o $elf | Out-Null
    $hx = $LASTEXITCODE
    $r = python "$root\tools\diag\word_oracle_r3.py" $o --out "$o\report.txt" 2>&1 | Out-String
    $script:rc = $hx -bor $LASTEXITCODE
    return $r
}
$base = Run-Mut "$root\project"
if ($rc) { Write-Host "baseline fails: $base"; exit 2 }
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
    $out = Run-Mut $mutdir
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

