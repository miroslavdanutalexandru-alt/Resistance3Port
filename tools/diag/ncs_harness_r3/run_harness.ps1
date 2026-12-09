# Offline NCS harness for R3 (NATIVE_RE 14): extract the lifted tie pre-pass, sky and fixed-geometry callbacks, build ncs_harness.exe, run it on the
# game image + synthetic data, check with word_oracle_r3.py. Nothing here boots the game or touches the build tree;
# outputs go to tools\diag\ncs_harness_r3\gen\ and out\.
# usage: run_harness.ps1 [-Elf <EBOOT.elf>] [-NoExtract] [-Src <model source dir>] [-Pixels [-PixelsNegative]]
#   -Pixels: pixel_replay.cpp renders the guest stream and the native records (R3_NATIVE_EMIT) per frame and diffs them
#            (out\pixels.txt, per-draw record mutations included); -PixelsNegative: the first native draw visible alone
#            corrupted per frame, every such frame must show a diff (NATIVE_RE 14.15, the R3 port of R2's -Pixels)
#   the oracle runs with --strict-inherited (frames start from a reset image: a token for a register the guest range never
#   wrote fails); -NoStrictInherited gives the old 'inherited, not judged' rule
param(
    [string]$Elf = "",
    [switch]$NoExtract,
    [string]$Src = "",  # folder with the r3_native*.cpp / .h model sources (default project\; mut_test.ps1 passes mutated copies)
    [switch]$Pixels,
    [switch]$PixelsNegative,
    [switch]$NoStrictInherited
)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$root = (Resolve-Path "$here\..\..\..").Path
$gen = Join-Path $here 'gen'
$out = Join-Path $here 'out'
New-Item -ItemType Directory -Force $gen, $out | Out-Null
Get-ChildItem $out -File | Remove-Item -Force
if (-not $Elf) {
    $Elf = @("$root\game\EBOOT.elf", "D:\Games\Resistance3Port\game\EBOOT.elf") | Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $Elf) { throw 'EBOOT.elf not found (pass -Elf)' }
if (-not $NoExtract -or -not (Test-Path "$gen\lifted.cpp")) {
    python "$here\extract_lifted.py" "$root\recompiled" "$gen\lifted.cpp" 007867A0 0076DDE0 0076E4EC 0076EE18 0076F190 0076B3F8 0076B9C8 0072B870 007E4D08 00788678 0078BCCC 0078D8E8 0078E028 0078DC88 007D1BF8 007D37A4 007D4220 007D623C 007101E8 00711418 007124D8 0070D7B0 0070E038 0070E890 00789E58 0078C500 00792D40 00799248 007949F0 00797198 00799988 007995E8 007916F0 00791D40 00792370 007614B0 00796880 007953B8 00797A50 0078B400 0074ED10 0073F32C 00BAE198 00BAE1C8 0077AED0 00727C5C 007D5500 00774700 0072BCB4 00738BC0
    if ($LASTEXITCODE) { throw 'extract failed' }
}
$inc = "-I`"$root\recompiled`" -I`"$root\project`" -I`"$root\ps3recomp\runtime\ppu`" -I`"$root\ps3recomp\include`""
$flags = '/nologo /O1 /EHsc -std:c++20 -MD -fno-strict-aliasing -fwrapv /GS- -w -DNDEBUG -DPPU_NO_INLINE_LOADS -DPPU_NO_INLINE_STORES'
if (-not $Src) { $Src = "$root\project" }
$bat = Join-Path $gen 'build.bat'
$lobj = "$gen\lifted.obj"
$relift = -not (Test-Path $lobj) -or (Get-Item "$gen\lifted.cpp").LastWriteTime -gt (Get-Item $lobj).LastWriteTime
# content-keyed objects: a source is recompiled only when it, a header it may see, or the flags changed (mutants
# rebuild one or two objects instead of all of them)
# (the recompiler / runtime headers too: a relift or a ps3recomp change must not reuse objects built against stale ones)
$hdr = (@(Get-ChildItem "$Src\*.h", "$here\*.h", "$here\*.inc" -ErrorAction SilentlyContinue) + @(Get-ChildItem "$root\project\r3_native*.h") +
        @(Get-ChildItem "$root\recompiled\*.h", "$root\ps3recomp\runtime\ppu\*.h", "$root\ps3recomp\include\*.h" -ErrorAction SilentlyContinue) |
    Sort-Object FullName | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA1).Hash }) -join ''
$keys = @{}
function Cc($srcf, $obj, $extra) {
    $key = (Get-FileHash $srcf -Algorithm SHA1).Hash + $hdr + $flags + $extra
    $kf = "$obj.key"
    if ((Test-Path $obj) -and (Test-Path $kf) -and [IO.File]::ReadAllText($kf) -eq $key) { return '' }
    Remove-Item $kf -ErrorAction SilentlyContinue
    $script:keys[$kf] = $key
    "clang-cl $flags $extra $inc /c `"$srcf`" /Fo`"$obj`" || exit /b 1"
}
$lines = @(
    $(Cc "$Src\r3_native.cpp" "$gen\r3_native.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_tie.cpp" "$gen\r3_native_tie.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_sky.cpp" "$gen\r3_native_sky.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_misc.cpp" "$gen\r3_native_misc.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_moby.cpp" "$gen\r3_native_moby.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_decal.cpp" "$gen\r3_native_decal.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_tie_main.cpp" "$gen\r3_native_tie_main.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_tie_far.cpp" "$gen\r3_native_tie_far.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_shrub.cpp" "$gen\r3_native_shrub.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_shrub_main.cpp" "$gen\r3_native_shrub_main.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_shrub2.cpp" "$gen\r3_native_shrub2.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_guppy.cpp" "$gen\r3_native_guppy.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_rt.cpp" "$gen\r3_native_rt.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_occl.cpp" "$gen\r3_native_occl.obj" "-I`"$Src`"")
    $(Cc "$Src\r3_native_squery.cpp" "$gen\r3_native_squery.obj" "-I`"$Src`"")
    $(Cc "$here\ncs_harness.cpp" "$gen\ncs_harness.obj" '')
    $(Cc "$here\pixel_replay.cpp" "$gen\pixel_replay.obj" '')
) | Where-Object { $_ }
@"
@call "$root\tools\toolchain_env.bat" >nul
cd /d "$gen"
$(if ($relift) { "clang-cl $flags $inc /c `"$gen\lifted.cpp`" /Fo`"$lobj`" || exit /b 1" })
$($lines -join "`r`n")
clang-cl /nologo "$gen\ncs_harness.obj" "$gen\r3_native.obj" "$gen\r3_native_tie.obj" "$gen\r3_native_sky.obj" "$gen\r3_native_misc.obj" "$gen\r3_native_moby.obj" "$gen\r3_native_decal.obj" "$gen\r3_native_tie_main.obj" "$gen\r3_native_tie_far.obj" "$gen\r3_native_shrub.obj" "$gen\r3_native_shrub_main.obj" "$gen\r3_native_shrub2.obj" "$gen\r3_native_occl.obj" "$gen\r3_native_squery.obj" "$gen\r3_native_rt.obj" "$gen\r3_native_guppy.obj" "$gen\pixel_replay.obj" "$lobj" /Fe"$gen\ncs_harness.exe" || exit /b 1
"@ | Set-Content -Encoding ascii $bat
& $env:ComSpec /c "`"$bat`"" 2>&1 | Tee-Object "$gen\build.log" | Select-Object -Last 30
if ($LASTEXITCODE) { throw "harness build failed ($gen\build.log)" }
foreach ($kf in $keys.Keys) { [IO.File]::WriteAllText($kf, $keys[$kf]) }
$env:R3_NATIVE = 'shadow'
$env:R3_NATIVE_EMIT = '1'
Remove-Item Env:R3_NATIVE_RECORD, Env:R3_NATIVE_BUCKETS, Env:NCS_HARNESS_PIXELS -ErrorAction SilentlyContinue
if ($Pixels -or $PixelsNegative) { $env:NCS_HARNESS_PIXELS = $(if ($PixelsNegative) { '2' } else { '1' }) }
& "$gen\ncs_harness.exe" $out $Elf
$hx = $LASTEXITCODE
$strict = @(if (-not $NoStrictInherited) { '--strict-inherited' })
python "$root\tools\diag\word_oracle_r3.py" $out --out "$out\report.txt" @strict
$ox = $LASTEXITCODE
# per-frame outcomes (expect_*.txt: "<frame> <draws ncs/fifo>" or "<frame> SKIP"), so a model that stops supporting a
# case, or starts supporting an unsupported one, fails the run
$rep = Get-Content "$out\report.txt"
foreach ($ef in Get-ChildItem $here -Filter 'expect_*.txt') {
    foreach ($ln in Get-Content $ef.FullName) {
        if ($ln -match '^\s*(#|$)') { continue }
        $fr, $want = -split $ln
        $i = [Array]::IndexOf($rep, "## Frame $fr")
        $row = if ($i -ge 0) { $rep[($i + 1)..($rep.Count - 1)] | Where-Object { $_ -match '^\| \d' } | Select-Object -First 1 }
        $cells = if ($row) { $row -split '\|' | ForEach-Object { $_.Trim() } } else { @() }
        $got = if (-not $row) { 'missing' } elseif ($cells[7] -like 'SKIP*') { 'SKIP' } else { $cells[4] }
        if ($got -ne $want) { "EXPECT FAIL frame ${fr}: $got, expected $want ($($ef.Name))"; $ox = 1 }
    }
}
"harness exit $hx, word_oracle_r3 exit $ox (report: $out\report.txt)"
exit ($hx -bor $ox)
