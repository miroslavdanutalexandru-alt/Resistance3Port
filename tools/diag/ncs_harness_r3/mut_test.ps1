# Mutation test for the R3 native model: each mutation is a one-token edit of a copy of the model source
# (gen\mut\), run through run_harness.ps1 -Src; the oracle must FAIL (non-zero exit) for every one.
# usage: mut_test.ps1 [-Only <n>]
param([int]$Only = -1)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = (Resolve-Path "$here\..\..\..").Path
$mutdir = "$here\gen\mut"

$nl = "`r`n"
$muts = @(
    @('r3_native_tie.cpp', 's.cst_ea(36 + j, inst + 0x40', 's.cst_ea(32 + j, inst + 0x40', 'instance block c[36] -> c[32] (R2 slot)'),
    @('r3_native_tie.cpp', 'inst + 0x40 + 0x10 * j', 'inst + 0x30 + 0x10 * j', 'instance block source inst+0x40'),
    @('r3_native_tie.cpp', '(0x7Fu - (b & 0x7F)) << 24', '(0x7Fu - (b & 0x3F)) << 24', '031C alpha ref mask'),
    @('r3_native_tie.cpp', '0x901 - e6', '0x900 - e6', '1834 formula'),
    @('r3_native_tie.cpp', '((s4 - r1738) & 0x1FFFFFFFu)', '((s4 - r1738) & 0x0FFFFFFFu)', '1690 offset mask'),
    @('r3_native_tie.cpp', '(s4 & 0x80000000u) |', '(0u) |', '1690 location bit'),
    @('r3_native_tie.cpp', '((report << 4) + 0x1000u)', '((report << 4) + 0x1010u)', 'GET_REPORT value'),
    @('r3_native_tie.cpp', 'if (report) s.clr(1);', 'if (report) s.clr(0);', 'CLEAR_REPORT value'),
    @('r3_native_tie.cpp', 'ld16(mesh + 4) * 0x14', 'ld16(mesh + 4) * 0x10', '1738 stride'),
    @('r3_native_tie.cpp', 'fpbase = a2c ? 0x2E7u : 0x2D7u', 'fpbase = a2c ? 0x2D7u : 0x2D7u', 'A2C FP base 0x2E7'),
    @('r3_native_tie.cpp', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0011u;', 'if (msaa) s.reg[0x1D7C] = 0xFFFF0001u;', 'A2C AA_CONTROL'),
    @('r3_native_tie.cpp', 'leaf_out(ctx, func_00762F34, meshes + 0x30, 0, 1, v);', 'leaf_out(ctx, func_00762F34, meshes + 0x20, 0, 1, v);', 'c19 source (lvx aligns, so +0x20 not +0x32)'),
    @('r3_native_tie.cpp', 'for (uint32_t j = 0; j < 3; j++) s.cst(25 + j', 'for (uint32_t j = 0; j < 2; j++) s.cst(25 + j', 'c25..27 row count'),
    @('r3_native_tie.cpp', 'const uint32_t cf = (ld8(mat + 0x23) & 2) == 0;', 'const uint32_t cf = (ld8(mat + 0x23) & 1) == 0;', '183C cull flag bit'),
    @('r3_native_tie.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'c22 order'),
    @('r3_native_tie.cpp', 's.cst(21, ld32(mat + 0x30), ld32(mat + 0x34), 0, 0);', 's.cst(21, ld32(mat + 0x30), ld32(mat + 0x30), 0, 0);', 'c21 contents'),
    @('r3_native_tie.cpp', '((flags | c8) + 0x4C) * 4', '((flags | c8) + 0x4D) * 4', 'VP table index'),
    @('r3_native_tie.cpp', 's.reg[0x1E98] = 0x01001000u;', 's.reg[0x1E98] = 0x01000000u;', 'prologue 1E98'),
    @('r3_native_tie.cpp', 'if (ld32(inst + 0xB4) != 0 && s.pl_cur < s.pl_end)', 'if (false && s.pl_cur < s.pl_end)', 'deferred leaf'),
    @('r3_native_tie.cpp', 's.reg[0x181C] = ib & 0x1FFFFFFFu;', 's.reg[0x181C] = ib & 0x0FFFFFFFu;', '181C index offset mask'),
    @('r3_native_tie.cpp', 's.cst_ea(17, 0x00F23A78u);', 's.cst_ea(17, 0x00F23A88u);', 'c17 source'),
    @('r3_native_tie.cpp', 'm >>= 1, mesh += 0x40) {', 'm >>= 1, mesh += 0x20) {', 'mesh stride (first loop)'),
    @('r3_native_tie.cpp', 'leaf_out(ctx, func_007BC720, inst + 0x80,', 'leaf_out(ctx, func_007BC720, inst + 0x90,', 'c25 source'),
    @('r3_native_tie.cpp', 'const bool a2c = ld32(recs + 0xC) & 1;', 'const bool a2c = false;', 'A2C variant'),
    @('r3_native_tie.cpp', 's.reg[0x0A70] = 1; s.reg[0x0A74] = 1;', 's.reg[0x0A70] = 1;', 'prologue 0A74 omitted (draw-0 completeness)'),
    @('r3_native_tie.cpp', 's.reg[0x0310] = 1; s.reg[0x0314] = 0x80030001u;', 's.reg[0x0314] = 0x80030001u;', 'prologue 0310 omitted (draw-0 completeness; c20 is re-set by the VP, so not used)'),
    # tie main pass (r3_native_tie_main.cpp, frames 100-106)
    @('r3_native_tie_main.cpp', 's.cst_ea(36 + j, inst + 0x40 + 0x10 * j)', 's.cst_ea(32 + j, inst + 0x40 + 0x10 * j)', 'main: instance block c[36] -> c[32]'),
    @('r3_native_tie_main.cpp', 'for (uint32_t j = 0; j < 7; j++) s.cst_ea(36 + j', 'for (uint32_t j = 0; j < 6; j++) s.cst_ea(36 + j', 'main: c[36..42] count'),
    @('r3_native_tie_main.cpp', 's.cst_ea(17, inst + 0xC0);', 's.cst_ea(17, inst + 0xD0);', 'main: c17 source inst+0xC0'),
    @('r3_native_tie_main.cpp', 's.cst(19, v[0], v[1], v[2], v[3]);', 's.cst(18, v[0], v[1], v[2], v[3]);', 'main: c19 slot'),
    @('r3_native_tie_main.cpp', 's.cst(4, ld32(buf + 8),', 's.cst(4, ld32(buf + 0xC),', 'main: c4 (00783868) words'),
    @('r3_native_tie_main.cpp', '(r ? 0x02000000u : 0x01000000u)', '(r ? 0x01000000u : 0x01000000u)', 'main: 1E98 mode'),
    @('r3_native_tie_main.cpp', '((r << 4) + 0x1000u)', '((r << 4) + 0x1010u)', 'main: 1E98 report offset'),
    @('r3_native_tie_main.cpp', 'idx < ld32(0x012C8D20u)', 'idx <= ld32(0x012C8D20u)', 'main: report range'),
    @('r3_native_tie_main.cpp', 's.reg[0x1834] = 0x901 - ld16(r.inst + 0xE6);', 's.reg[0x1834] = 0x900 - ld16(r.inst + 0xE6);', 'main: 1834 formula'),
    @('r3_native_tie_main.cpp', 's.call(1); s.formats', 's.call(0); s.formats', 'main 0x23: CALL block 1 for flags & 2 == 0'),
    @('r3_native_tie_main.cpp', 's.call(key ? 3 : 2);', 's.call(key ? 2 : 3);', 'main 0x24: CALL block by mat2 key'),
    @('r3_native_tie_main.cpp', 'ld32(0x00CF586Cu), ld32(0x00CF5868u)', 'ld32(0x00CF5864u), ld32(0x00CF5860u)', 'main 0x23: formats table (flags & 2 == 0)'),
    @('r3_native_tie_main.cpp', 'ld32(0x00CF585Cu), ld32(0x00CF5858u)', 'ld32(0x00CF5864u), ld32(0x00CF5860u)', 'main 0x24: formats table (no mat2)'),
    @('r3_native_tie_main.cpp', 'k = (w0c >> 2) & 7;', 'k = (w0c >> 1) & 7;', 'main: packet index'),
    @('r3_native_tie_main.cpp', 'base = v == 0 ? 0x132u', 'base = v == 0 ? 0x133u', 'main: 00784F10 FP base'),
    @('r3_native_tie_main.cpp', ': v == 1 ? 0xB2u : 0x1C2u', ': v == 1 ? 0xB3u : 0x1C2u', 'main: 007848A8 FP base'),
    @('r3_native_tie_main.cpp', ': v == 1 ? 0xB2u : 0x1C2u', ': v == 1 ? 0xB2u : 0x1C3u', 'main: 00785528 FP base'),
    @('r3_native_tie_main.cpp', 'if (v == 2 && fp == 0)', 'if (false && fp == 0)', 'main: 00785528 FP-0 fallback'),
    @('r3_native_tie_main.cpp', 'mat2id != 0xFFFF ? 0x40u : 0u', 'mat2id != 0xFFFF ? 0x20u : 0u', 'main: FP mat2 select bit'),
    @('r3_native_tie_main.cpp', 'fmul_bits(ld32(mat + 0x34), ld32(inst + 0xF4))', 'ld32(mat + 0x34)', 'main: c21.y fade product'),
    @('r3_native_tie_main.cpp', 's.cst(22, ld32(mat + 0x78), ld32(mat + 0x3C), 0, 0);', 's.cst(22, ld32(mat + 0x3C), ld32(mat + 0x78), 0, 0);', 'main: c22 order'),
    @('r3_native_tie_main.cpp', 's.reg[0x183C] = (ld8(mat + 0x23) & 2) == 0;', 's.reg[0x183C] = (ld8(mat + 0x23) & 1) == 0;', 'main: 183C cull bit'),
    # equivalent, dropped: mat2 FP re-select on an FP change (b is already set by fp0 != fp); 1AEC = 0 unp (tex[7] != 0 means texture(7) already set unp earlier in the run, and the oracle's unp is per run)
    @('r3_native_tie_main.cpp', 'ld16(inst + 0xE4) == 0xFFFF ?', 'ld16(inst + 0xE4) != 0xFFFF ?', 'main: 007844CC index kind'),
    @('r3_native_tie_main.cpp', 'if (mode == 1) s4 = ld32(inst + 0xD8)', 'if (mode == 1) s4 = ld32(inst + 0xD0)', 'main: 1690 stream (mode 1)'),
    @('r3_native_tie_main.cpp', 's4 = ld32(inst + 0xD0) + i4;', 's4 = ld32(inst + 0xD8) + i4;', 'main: 1690 stream (007844CC)'),
    @('r3_native_tie_main.cpp', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 0);', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 1);', 'main 0x24: no 1690 without mat2'),
    @('r3_native_tie_main.cpp', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 2);', 'meshes(s, r.m0, r.mask, r.lod, r.inst, 1);', 'main 0x23: 007844CC loop'),
    @('r3_native_tie_main.cpp', '* 0x14) & 0x7FFFFFFFu;', '* 0x10) & 0x7FFFFFFFu;', 'main: 1738 stride'),
    @('r3_native_tie_main.cpp', 'if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 0; }', 'if (gate) { s.reg[0x0A6C] = 0x202; s.reg[0x0A70] = 1; }', 'main: gate 0A70'),
    @('r3_native_tie_main.cpp', 'else s.reg[0x0A70] = 1;', 'else s.reg[0x0A70] = 0;', 'main: gate closed 0A70'),
    @('r3_native_tie_main.cpp', 'if (r.flags & 8) { s.unsupported = true; return false; }', 'if (false) { s.unsupported = true; return false; }', 'main 0x23: flags & 8 (00787798) unsupported'),
    @('r3_native_ncs.h', 'const uint32_t m = ni ? m0 : m0 + 4 * j', 'const uint32_t m = m0 + 4 * j', 'CALL block: non-incrementing packets'),
    @('r3_native_ncs.h', 'const uint32_t x = cload * 4 + (m - 0x1F00) / 4;', 'const uint32_t x = cload * 4 + (m - 0x1F00) / 8;', 'CALL block: constant word index'),
    @('r3_native_ncs.h', '{ cload = v; cload_ok = true; continue; }', '{ cload = v + 1; cload_ok = true; continue; }', 'CALL block: 1EFC cursor'),
    @('r3_native_ncs.h', 'words(ld32(entry) + 4 * (uint32_t)ld16(entry + 4), 4096, true);', 'words(ld32(entry) + 2 * (uint32_t)ld16(entry + 4), 4096, true);', 'CALL block: code offset in words'),
    @('r3_native_ncs.h', 'words(ld32(vp_cur) + k * 0x20, 7, false);', 'words(ld32(vp_cur) + k * 0x1C, 7, false);', 'packet stride 0x20'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A00] = w << sh | x;', 's.reg[0x0A00] = w << (sh - 1) | x;', 'far: viewport shift [0x0078D8D8] (16 in the image)'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A04] = h << sh | y;', 's.reg[0x0A04] = h << sh | x;', 'far: viewport y origin'),
    @('r3_native_tie_far.cpp', 's.reg[0x0394] = mz;', 's.reg[0x0394] = 0;', 'far: clip min'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A20] = uf((float)x + sw);', 's.reg[0x0A20] = uf(sw);', 'far: offset origin'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A34] = uf(sy) ^ ld32(0x0078D8E4u);', 's.reg[0x0A34] = uf(sy);', 'far: y scale sign'),
    @('r3_native_tie_far.cpp', 's.reg[0x0A38] = uf(fu(one) - fu(mz));', 's.reg[0x0A38] = uf(fu(one));', 'far: z scale'),
    @('r3_native_tie_far.cpp', '    s.reg[0x0A3C] = 0;', '', 'far: 0A3C omitted (draw-0 completeness)'),
    @('r3_native_tie_far.cpp', 'return tie_main_24(ctx, bucket, recs, n, s);', 'return tie_main_23(ctx, bucket, recs, n, s);', 'far 0x28: target 0078BCCC'),
    # blended ties 0x3A / 0x3B (00789E58 / 0078C500); $nl patterns span lines. Equivalent / oracle-blind, dropped: eps tripled (any e in
    # (ulp/2, 1.5 ulp] rounds to w - 1 ulp); fnmsubs single rounding (with single inputs the double sum is exact or far from a single
    # tie); 0x3B NaN alpha writes (the fade is never NaN); 00783948 re-emit (same 08E4 value); units 13 / 6 / 4 (texture writes are
    # UNPREDICTED); 0x3B mesh loop with 1690 (a register the guest never writes in the run is inherited, not judged)
    # alpha-test ties 0x3F (0078B400). Dropped: unit 0 = material +4 (texture writes are UNPREDICTED)
    @('r3_native_tie_main.cpp', 'r == w; j++)', 'false; j++)', 'blend: c[10] eps loop'),
    @('r3_native_tie_main.cpp', 'f32(ld32(cfg + 0x1B8))', 'f32(ld32(cfg + 0x1A8))', 'blend: c[10].w source'),
    @('r3_native_tie_main.cpp', 'ld32(cfg + 0x188), ld32(cfg + 0x198)', 'ld32(cfg + 0x198), ld32(cfg + 0x188)', 'blend: c[10] xy order'),
    @('r3_native_tie_main.cpp', 'q >= 0 ? (double)q : d18', '(double)q', 'blend: fade a-path clamp at D18'),
    @('r3_native_tie_main.cpp', '(fa - dist) / (fa * k8)', '(fa - dist) / fa', 'blend: fade a-path scale K8'),
    @('r3_native_tie_main.cpp', 'fnmsubs(fb, f32(ld32(POOL3A + 0x10)), dist)', 'fnmsubs(fb, f32(ld32(POOL3A + 8)), dist)', 'blend: fade b-path K10'),
    @('r3_native_tie_main.cpp', 'x >= 0 ? (double)x : d18', '(double)x', 'blend: fade b-path low clamp'),
    @('r3_native_tie_main.cpp', 'z >= 0 ? d20 : (double)y', '(double)y', 'blend: fade b-path high clamp'),
    @('r3_native_tie_main.cpp', 'ld32(rec + 0xC) & 0x100), false', 'ld32(rec + 0xC) & 0x200), false', 'blend 0x3A: fade bit 0x100'),
    @('r3_native_tie_main.cpp', 'th = f32(ld32(POOL3A + 0xC))', 'th = f32(ld32(POOL3A + 4))', 'blend: alpha threshold'),
    @('r3_native_tie_main.cpp', '        prev = al;', '', 'blend: alpha tracker update'),
    @('r3_native_tie_main.cpp', '(blend ? 0x20u : 0u)', '(blend ? 0x10u : 0u)', 'blend: FP index bit 0x20'),
    @('r3_native_tie_main.cpp', 's.reg[0x0310] = 1;', 's.reg[0x0310] = 0;', 'blend: 0310 enable'),
    @('r3_native_tie_main.cpp', 's.reg[0x0314] = 0x302;', 's.reg[0x0314] = 0x303;', 'blend: 0314 sfactor'),
    @('r3_native_tie_main.cpp', 's.reg[0x0318] = 0x03030303u;', 's.reg[0x0318] = 0x03020302u;', 'blend: 0318 dfactor'),
    @('r3_native_tie_main.cpp', 's.reg[0x0A70] = 0; s.reg[0x0310]', 's.reg[0x0A70] = 1; s.reg[0x0310]', 'blend: 0A70'),
    @('r3_native_tie_main.cpp', "{$nl    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u;", "{$nl    s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000004u;", 'blend: 1684'),
    @('r3_native_tie_main.cpp', 'material(s, t, 1, r.inst, r.matid, 0xFFFF,', 'material(s, t, 1, r.inst, r.matid, r.mat2id,', 'blend 0x3A: mat2 forced 0xFFFF'),
    @('r3_native_tie_main.cpp', 'material(s, t, 1, r.inst, r.matid, 0xFFFF', 'material(s, t, 2, r.inst, r.matid, 0xFFFF', 'blend 0x3A: 007848A8 variant'),
    @('r3_native_tie_main.cpp', "return false; }$nl            if (r.flags & 2) { s.call(0);", "return false; }$nl            if (r.flags & 2) { s.call(1);", 'blend 0x3A: CALL 0 for flags & 2'),
    @('r3_native_tie_main.cpp', "if (r.flags & 8) { s.unsupported = true; return false; }$nl            if (r.flags & 2) { s.call(0);", "if (false) { s.unsupported = true; return false; }$nl            if (r.flags & 2) { s.call(0);", 'blend 0x3A: flags & 8 unsupported'),
    @('r3_native_tie_main.cpp', "0x901 - ld16(r.inst + 0xE6);$nl        instance(ctx, s, r.inst, r.m0);$nl        s.packet(r.k);$nl        c4(ctx, s, r.inst);$nl        alpha(", "0x900 - ld16(r.inst + 0xE6);$nl        instance(ctx, s, r.inst, r.m0);$nl        s.packet(r.k);$nl        c4(ctx, s, r.inst);$nl        alpha(", 'blend 0x3A: 1834'),
    @('r3_native_tie_main.cpp', "r.lm, true);$nl            meshes(s, r.m0, r.mask, r.lod, r.inst, 1);", "r.lm, true);$nl            meshes(s, r.m0, r.mask, r.lod, r.inst, 2);", 'blend 0x3A: inline mesh loop (1690)'),
    @('r3_native_tie_main.cpp', "ld32(0x00CF5858u), 0xFFFFFFFFu);$nl    s.call(2);", "ld32(0x00CF5868u), 0xFFFFFFFFu);$nl    s.call(2);", 'blend 0x3B: formats 0x00CF5858'),
    @('r3_native_tie_main.cpp', "0xFFFFFFFFu);$nl    s.call(2);", "0xFFFFFFFFu);$nl    s.call(1);", 'blend 0x3B: CALL 2'),
    @('r3_native_tie_main.cpp', 's.vp(ld32(0x00FE84ACu));', 's.vp(ld32(0x00FE84B0u));', 'alpha-test 0x3F: VP 0x00FE84AC'),
    @('r3_native_tie_main.cpp', 's.fp(ld32(0x00FCAD00u));', 's.fp(ld32(0x00FCAD04u));', 'alpha-test 0x3F: FP 0x00FCAD00'),
    @('r3_native_tie_main.cpp', 'ld32(0x00CF5858u), 3);', 'ld32(0x00CF5858u), 7);', 'alpha-test 0x3F: formats mask 3'),
    @('r3_native_tie_main.cpp', 's.reg[0x1834] = 0x901 - e6;', 's.reg[0x1834] = 0x900 - e6;', 'alpha-test 0x3F: 1834'),
    @('r3_native_tie_main.cpp', "& 0x100), false);$nl        meshes(s, r.m0, r.mask, r.lod, r.inst, 0);", "& 0x200), false);$nl        meshes(s, r.m0, r.mask, r.lod, r.inst, 0);", 'alpha-test 0x3F: fade bit 0x100'),
    @('r3_native_tie_main.cpp', "if (!c10(s)) { s.unsupported = true; return false; }$nl    const uint32_t pool = ld32(0x012C8D18u), mats", "if (false) { s.unsupported = true; return false; }$nl    const uint32_t pool = ld32(0x012C8D18u), mats", 'alpha-test 0x3F: c[10]'),
    @('r3_native_tie_main.cpp', "s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000008u;$nl    s.formats", "s.reg[0x1680] = 0x80000000u; s.reg[0x1684] = 0x80000004u;$nl    s.formats", 'alpha-test 0x3F: 1684')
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
    $ok = $rc -ne 0 -and $out -match '\| FAIL |run\(s\) differ'
    if ($ok) { $caught++ }
    $line = ($out -split "`n" | Where-Object { $_ -match '^Result:|MISMATCH|FAIL' } | Select-Object -First 1)
    $rows += ('{0,2} {1,-7} {2} :: {3}' -f $k, ($(if ($ok) { 'caught' } else { 'MISSED' })), $m[3], "$line".Trim())
    Write-Host $rows[-1]
}
Write-Host "mutations caught: $caught/$total"
if ($caught -ne $total) { exit 1 }
exit 0
