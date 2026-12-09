# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test_rt12.ps1 [-Only <n>]
param([int]$Only = -1, [int]$TruncBase = 3)   # TruncBase: TRUNC runs reported by the unmutated harness
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

# 21 / 22 (unit 0 / 2 cache skips) are only caught by word_oracle_r3 --strict-inherited (5cc9a7b; checked with a strict
# copy: frame 371 FAILs 1840 / 1848 'fifo never wrote it', unmutated frames 370-378 strict-clean); missed by the old rule
$muts = @(
    @('r3_native_rt.cpp', 'A[0] = (-t1 - t1) / fw;', 'A[0] = (-t1 - t1) / fh;', '0x12 A0 / w'),
    @('r3_native_rt.cpp', 'B[1] = t2;', 'B[1] = t1;', '0x12 B1 = t2'),
    @('r3_native_rt.cpp', 'const float half = fu(ld32(K + 8));', 'const float half = fu(ld32(K + 4));', '0x12 fov * 0.5'),
    @('r3_native_rt.cpp', 'return std::fmaf(r, (o + d) - o, -0.0f);', 'return std::fmaf(r, d, -0.0f);', '0x12 (o + d - o) in float'),
    @('r3_native_rt.cpp', '(g38 ? wh + 0x80 : 0) + 0x80;', '(g38 ? wh : 0) + 0x80;', '0x12 pool need blur + 0x80', 'trunc'),
    @('r3_native_rt.cpp', 'if (need > (uint32_t)(room > 0 ? room : 0)) return true;', 'if (need > (uint32_t)room) return true;', '0x12 pool room clamp', 'trunc'),
    @('r3_native_rt.cpp', 'if (need > (uint32_t)(room > 0 ? room : 0)) return true;', 'if (need >= (uint32_t)(room > 0 ? room : 0)) return true;', '0x12 pool exact fit'),
    @('r3_native_rt.cpp', 's.cst(28, 0, 0, uf(A[2] * q), uf(A[3] * q));', 's.cst(28, 0, 0, uf(A[3] * q), uf(A[2] * q));', '0x12 c28 MSAA'),
    @('r3_native_rt.cpp', 'if ((ld32(0x012B25BCu) >> 12) & 0xF) {', 'if ((ld32(0x012B25BCu) >> 12) & 0x7) {', '0x12 MSAA bits'),
    @('r3_native_rt.cpp', '    s.formats(0, 0, 0);
    /* 007703D0', '    /* 007703D0', '0x12 formats(0, 0, 0)'),
    @('r3_native_rt.cpp', '    if (x != 0) {', '    if (true) {', '0x12 strips only for x != 0'),
    @('r3_native_rt.cpp', 's.fp(ld32(0x00FCAA74u));', 's.fp(ld32(0x00FCAA78u));', '0x12 strip FP'),
    @('r3_native_rt.cpp', 's.reg[0x08C0] = x << 16; s.reg[0x08C4] = h << 16 | y;', 's.reg[0x08C0] = x << 16; s.reg[0x08C4] = h << 16;', '0x12 strip 1 scissor y'),
    @('r3_native_rt.cpp', 's.cst(6, uf(hx), uf(hh), uf(hx), uf(hh));', 's.cst(6, uf(hh), uf(hx), uf(hx), uf(hh));', '0x12 strip c6'),
    @('r3_native_rt.cpp', '{{0, nhs, 0, 1.0f}', '{{0, -hs, 0, 1.0f}', '0x12 -h as an int (+0)'),
    @('r3_native_rt.cpp', '{xs + xs, hs, 0, 1.0f}', '{xs, hs, 0, 1.0f}', '0x12 strip 2 x'),
    @('r3_native_rt.cpp', 'const float xs = (float)(int16_t)x,', 'const float xs = (float)x,', '0x12 sext16 x'),
    @('r3_native_rt.cpp', '(float)(w + x) + hx', '(float)w + hx', '0x12 strip 2 centre'),
    @('r3_native_rt.cpp', 's.reg[0x08C0] = x << 16 | (w + x);', 's.reg[0x08C0] = x << 16 | w;', '0x12 strip 2 scissor x'),
    @('r3_native_rt.cpp', 'tex2[2] = (tex2[2] | 0x1000) & ~0x00F00000u;', 'tex2[2] = tex2[2] | 0x1000;', '0x12 unit 1 [2] mask'),
    @('r3_native_rt.cpp', 'tex2[5] = (tex2[5] & 0xF0F0FFFFu) | 0x01010000u;', 'tex2[5] = (tex2[5] & 0xF0F0FFFFu) | 0x02020000u;', '0x12 unit 1 filter'),
    @('r3_native_rt.cpp', 'if (s.tex[0] != 0x012B2934u)', 'if (true)', '0x12 unit 0 cache'),
    @('r3_native_rt.cpp', 'if (s.tex[2] != 0x012C5D90u)', 'if (true)', '0x12 unit 2 cache'),
    @('r3_native_rt.cpp', '        s.reg[0x1A7C] = 0;
', '', '0x12 1A7C = 0'),
    @('r3_native_rt.cpp', 'rt12_unit(s, 3, tex1);', 'rt12_unit(s, 3, tex2);', '0x12 unit 3 = 0x012B2934'),
    @('r3_native_rt.cpp', '((ld32(G + 8) + 0x5D) << 2)', '((ld32(G + 8) + 0x5C) << 2)', '0x12 FP index'),
    @('r3_native_rt.cpp', 'vv[4] = {v0, v1, v1, v0};', 'vv[4] = {v0, v1, v1, v1};', '0x12 quad order'),
    @('r3_native_rt.cpp', 'u1 = (float)(w & 0xFFFF)', 'u1 = (float)w', '0x12 u16 w'),
    @('r3_native_rt.cpp', 'v[i][1] = vmadd(A[1], vv[i], B[1]);', 'v[i][1] = vmadd(A[1], vv[i], B[0]);', '0x12 vertex y mapping'),
    @('r3_native_rt.cpp', '? fu(0x7FC00000u) : r;', '? fu(0xFFC00000u) : r;', '0x12 VMX default NaN'),
    @('r3_native_rt.cpp', '    if (g38) {', '    if (false) {', '0x12 blur pass'),
    @('r3_native_rt.cpp', 'd[5] = (d[5] & 0xF0F0FFFFu) | 0x02020000u;', 'd[5] = (d[5] & 0xF0F0FFFFu) | 0x01010000u;', '0x12 blur unit 0 filter'),
    @('r3_native_rt.cpp', 'pitch = (w16 + 0x3F) & ~0x3Fu', 'pitch = w16', '0x12 pitch 64'),
    @('r3_native_rt.cpp', 'sa[3] = lg(h16) << 24 | lg(w16) << 16 | 0x129;', 'sa[3] = lg(w16) << 24 | lg(h16) << 16 | 0x129;', '0x12 surface log2 sizes'),
    @('r3_native_rt.cpp', 'start = (ld32(P + 8) + 0x7F) & ~0x7Fu', 'start = ld32(P + 8)', '0x12 pool 128 alignment'),
    @('r3_native_rt.cpp', 'end <= ld32(P + 4) - ld32(P + 0xC) ? ld32(P) + start : 0', 'ld32(P) + start', '0x12 pool texture room'),
    @('r3_native_rt.cpp', 'off = addr - ld32(0x012D6F50u);', 'off = addr;', '0x12 io offset'),
    @('r3_native_rt.cpp', 'w << 16 | h, pitch | 0x100000}', 'h << 16 | w, pitch | 0x100000}', '0x12 texture size'),
    @('r3_native_rt.cpp', 'sa[1] = ((w + 15) << 16) & 0xFFF00000u;', 'sa[1] = (w << 16) & 0xFFF00000u;', '0x12 surface +4'),
    @('r3_native_rt.cpp', 'sa[0x14] = h16;', 'sa[0x14] = h;', '0x12 surface +0x50'),
    @('r3_native_rt.cpp', 's.fp(ld32(RT12_FPS + 0x19C));', 's.fp(ld32(RT12_FPS + 0x1A0));', '0x12 blur FP 1'),
    @('r3_native_rt.cpp', '{0, 0, x1, y1}, {0, 0, x1, fy}}', '{0, 0, x1, y1}, {0, 0, x1, y1}}', '0x12 blur quad 1 last vertex'),
    @('r3_native_rt.cpp', '        s.reg[0x1FD8] = 1;
', '', '0x12 1FD8 = 1'),
    @('r3_native_rt.cpp', 'rt12_unit(s, 0, texA);', 'rt12_unit(s, 1, texA);', '0x12 pool texture unit 0'),
    @('r3_native_rt.cpp', 'surface(s, ld32(G + 0x174));', 'surface(s, ld32(G + 0x170));', '0x12 surface [G+0x174]'),
    @('r3_native_rt.cpp', 's.reg[0x08C0] = w << 16 | x; s.reg[0x08C4] = h << 16 | y;
        s.cst(6, uf(kw), uf(kh), uf(kw), uf(kh));
        s.fp(ld32(RT12_FPS + 0x1A0));', 's.reg[0x08C0] = w << 16; s.reg[0x08C4] = h << 16 | y;
        s.cst(6, uf(kw), uf(kh), uf(kw), uf(kh));
        s.fp(ld32(RT12_FPS + 0x1A0));', '0x12 blur scissor x'),
    @('r3_native_rt.cpp', 'rt12_viewport(s, x, y, w, h, fx + kw, fy + kh, kw, kh, z);
        s.reg[0x08C0]', 'rt12_viewport(s, x, y, w, h, kw, fy + kh, kw, kh, z);
        s.reg[0x08C0]', '0x12 blur viewport centre'),
    @('r3_native_rt.cpp', '{0, 0, fw, fh}, {0, 0, fw, 0}}', '{0, 0, fw, fh}, {0, 0, fw, fh}}', '0x12 blur quad 2 last vertex'),
    @('r3_native_rt.cpp', 's.reg[0x0A34] = uf(kh) ^ 0x80000000u;', 's.reg[0x0A34] = uf(kh);', '0x12 viewport sign'),
    @('r3_native_rt.cpp', 's.reg[0x0398] = z;', 's.reg[0x0398] = 0x3F800000u;', '0x12 viewport z')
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

