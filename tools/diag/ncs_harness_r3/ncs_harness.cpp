/* Offline NCS harness for R3 (NATIVE_RE ?14; the R3 port of R2's tools\diag\ncs_harness, ?9.13): runs the tie
 * pre-pass callback's LIFTED guest code (gen\lifted.cpp, extracted by extract_lifted.py) on synthetic guest memory
 * laid over the game's own EBOOT.elf image (its constants: the AA / fade floats at 0x00786778.., the c[17] vector, the
 * 007BC720 select mask), and r3_native.cpp's token model on the same memory, then writes what word_oracle_r3.py reads:
 * fifodiff_f<k>.bin (the words the guest wrote to its FIFO) and ncs_f<k>.txt (the tokens). No game boot, no RSX. One
 * scenario per "frame" k. Run with R3_NATIVE=shadow (run_harness.ps1 does).
 * R3 code addresses its globals absolutely (0x012B24E8 gcm context, 0x012C8D18 instance pool, ...): the scenarios
 * write those slots; the synthetic objects live at 0x20000000+, above the image. */
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "ppu_recomp.h"
#include "r3_native_rec.h"
#include "r3_native_ncs.h"   /* r3nv::decal_pairs / r3nv_run_with (decal pair frames) */

/* ------------------------------------------------------------------ guest memory: 4 GB reserved, committed on touch */
extern "C" {
uint8_t* vm_base = nullptr;
PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*) = nullptr;
int g_r3fd_on = 1;
int ppu_fp_fmadds_interp = 0, ppu_fp_fmas_exact = 1, ppu_fp_farith_exact = 1;   /* the runtime's defaults */
unsigned char* g_spu_coh_bitmap_p = nullptr;
volatile int g_spu_coh_armed = 0;
void r3_spin_relax(void) {}   /* a lifted delay loop (007E9C30) extracted with the particles callees */
/* game-side hooks of functions the occlusion closure reaches (menu / HUD / anim / spin); never run by the frames */
void r3_spin_relax_w18(void) {}
uint32_t r3_hud_msg_patch(ppu_context*, uint32_t*) { return 0; }
void r3_hud_msg_restore(uint32_t, const uint32_t*) {}
uint32_t r3_menu_rows_append(ppu_context*) { return 0; }
void r3_menu_rows_after(ppu_context*, uint32_t) {}
void r3_anim_blend_guard_ex(ppu_context*, uint32_t, uint32_t, uint32_t) {}
}
static const size_t VM_SIZE = 0x100000000ull;

static LONG CALLBACK commit_on_touch(EXCEPTION_POINTERS* ep)
{
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t a = (uintptr_t)ep->ExceptionRecord->ExceptionInformation[1];
    if (a < (uintptr_t)vm_base || a >= (uintptr_t)vm_base + VM_SIZE) return EXCEPTION_CONTINUE_SEARCH;
    if (!VirtualAlloc((void*)(a & ~(uintptr_t)0xFFFF), 0x10000, MEM_COMMIT, PAGE_READWRITE)) return EXCEPTION_CONTINUE_SEARCH;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void vm_reset() { VirtualFree(vm_base, VM_SIZE, MEM_DECOMMIT); }

extern "C" {
uint8_t vm_read8(uint64_t a) { return vm_base[(uint32_t)a]; }
uint16_t vm_read16(uint64_t a) { uint16_t v; memcpy(&v, vm_base + (uint32_t)a, 2); return _byteswap_ushort(v); }
uint32_t vm_read32(uint64_t a) { uint32_t v; memcpy(&v, vm_base + (uint32_t)a, 4); return _byteswap_ulong(v); }
uint64_t vm_read64(uint64_t a) { uint64_t v; memcpy(&v, vm_base + (uint32_t)a, 8); return _byteswap_uint64(v); }
void vm_write8(uint64_t a, uint8_t v) { vm_base[(uint32_t)a] = v; }
void vm_write16(uint64_t a, uint16_t v) { v = _byteswap_ushort(v); memcpy(vm_base + (uint32_t)a, &v, 2); }
void vm_write32(uint64_t a, uint32_t v) { v = _byteswap_ulong(v); memcpy(vm_base + (uint32_t)a, &v, 4); }
void vm_write64(uint64_t a, uint64_t v) { v = _byteswap_uint64(v); memcpy(vm_base + (uint32_t)a, &v, 8); }
int ppu_stwcx32(uint64_t a, uint32_t e, uint32_t v) { if (vm_read32(a) != e) return 0; vm_write32(a, v); return 1; }
int ppu_stdcx64(uint64_t a, uint64_t e, uint64_t v) { if (vm_read64(a) != e) return 0; vm_write64(a, v); return 1; }
uint64_t ppu_timebase_now(void) { return 0; }
int ppu_vmx_explog_hw = 1;   /* PS3_PPU_ACCURATE_VEXPLOG's default (ppu_loader.cpp) */

static int g_bad = 0;
static bool (*g_icall)(ppu_context*) = nullptr;   /* a family's dispatcher of known ctr targets (true: handled) */
/* 007D623C's per-record callbacks (bctrl through the record's OPD; declared by the lifted header) */
void ps3_indirect_call(ppu_context* c) {
    if (g_icall && g_icall(c)) return;
    switch ((uint32_t)c->ctr) {
    case 0x007101E8u: func_007101E8(c); return;
    case 0x00711418u: func_00711418(c); return;
    case 0x007124D8u: func_007124D8(c); return;
    case 0x0070D7B0u: func_0070D7B0(c); return;
    case 0x0070E038u: func_0070E038(c); return;
    case 0x0070E890u: func_0070E890(c); return;
    }
    fprintf(stderr, "harness: indirect call to %08llX (ctr)\n", (unsigned long long)c->ctr); g_bad++;
}
void ps3_indirect_call_to(ppu_context*, uint32_t t) { fprintf(stderr, "harness: indirect call to %08X\n", t); g_bad++; }
void ps3_hle_call(unsigned nid, ppu_context*) { fprintf(stderr, "harness: HLE call %08X\n", nid); g_bad++; }
void lv2_syscall(ppu_context* c) { fprintf(stderr, "harness: syscall %llu\n", (unsigned long long)c->gpr[11]); g_bad++; }

/* hooks of the port build: off (the guest's own code runs) */
int r3_hot_memcpy(ppu_context*) { return 0; }
int r3_hot_memset(ppu_context*) { return 0; }
int r3_hot_strcmp(ppu_context*) { return 0; }
int r3_hot_strcpy(ppu_context*) { return 0; }
int r3_hot_memcmp(ppu_context*) { return 0; }
void r3fd_cb(ppu_context*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}
void r3fd_cb_end(ppu_context*, uint32_t, uint32_t) {}

/* r3_native.cpp's view of the FIFO-diff capture */
static uint32_t g_frame = 0;
static char g_dir[512];
uint32_t r3fd_cur_seq(uint32_t* frame) { *frame = g_frame; return 1; }
const char* r3fd_dir(void) { return g_dir; }
static uint32_t g_nrec = 0;
}
/* -Pixels (NCS_HARNESS_PIXELS=1, =2 negative control): pixel_replay.cpp */
void px_run_begin();
void px_push(const r3nv_ndraw* d, uint32_t n);
bool px_frame(uint32_t k, uint32_t put0, uint32_t put1, const std::string& late, const char* outdir, bool corrupt);
bool px_summary(const char* outdir, bool corrupt);
static int g_px = 0, g_pxbad = 0;
/* every run function: px_begin() before r3nv_run, px_end() with the late FIFO copy */
static void px_begin() { if (g_px) px_run_begin(); }
static void px_end(uint32_t k, uint32_t put0, uint32_t put1, const std::string& late)
{
    if (g_px && !px_frame(k, put0, put1, late, g_dir, g_px == 2)) g_pxbad++;
}
extern "C" {
void r3nv_push_run(uint32_t, const struct r3nv_ndraw* d, uint32_t n) { g_nrec += n; if (g_px) px_push(d, n); }
void r3nv_run(ppu_context* ctx, uint32_t begin, uint32_t bucket, uint32_t opd);
}
void func_007867A0(ppu_context* ctx);
void func_0076DDE0(ppu_context* ctx);
void func_0076E4EC(ppu_context* ctx);
void func_0076EE18(ppu_context* ctx);
void func_0076F190(ppu_context* ctx);
void func_0076B3F8(ppu_context* ctx);
void func_0076B9C8(ppu_context* ctx);
void func_0072B870(ppu_context* ctx);
void func_0072BCB4(ppu_context* ctx);
void func_007E4D08(ppu_context* ctx);
void func_00788678(ppu_context* ctx);
void func_0078BCCC(ppu_context* ctx);
void func_0078D8E8(ppu_context* ctx);
void func_0078E028(ppu_context* ctx);
void func_0078DC88(ppu_context* ctx);
void func_00789E58(ppu_context* ctx);
void func_0078B400(ppu_context* ctx);
void func_0078C500(ppu_context* ctx);
void func_0074ED10(ppu_context* ctx);
void func_0073F32C(ppu_context* ctx);

/* ------------------------------------------------------------------ the game image (PT_LOAD segments of EBOOT.elf) */
static std::vector<uint8_t> g_elf;
static void load_elf()
{
    const uint8_t* e = g_elf.data();
    auto be16 = [&](size_t o) { return (uint32_t)e[o] << 8 | e[o + 1]; };
    auto be32 = [&](size_t o) { return (uint32_t)e[o] << 24 | (uint32_t)e[o + 1] << 16 | (uint32_t)e[o + 2] << 8 | e[o + 3]; };
    auto be64 = [&](size_t o) { return (uint64_t)be32(o) << 32 | be32(o + 4); };
    const uint64_t phoff = be64(0x20);
    const uint32_t phes = be16(0x36), phn = be16(0x38);
    for (uint32_t i = 0; i < phn; i++) {
        const size_t p = (size_t)phoff + (size_t)i * phes;
        if (be32(p) != 1) continue;
        const uint64_t off = be64(p + 8), va = be64(p + 0x10), fsz = be64(p + 0x20);
        if (va >= 0x100000000ull || !fsz || off + fsz > g_elf.size()) continue;
        memcpy(vm_base + va, e + off, (size_t)fsz);
    }
}

/* ------------------------------------------------------------------ synthetic guest data */
static void W8(uint32_t a, uint32_t v) { vm_write8(a, (uint8_t)v); }
static void W16(uint32_t a, uint32_t v) { vm_write16(a, (uint16_t)v); }
static void W32(uint32_t a, uint32_t v) { vm_write32(a, v); }
static uint32_t R32(uint32_t a) { return vm_read32(a); }
static uint32_t hdr(uint32_t m, uint32_t n) { return n << 18 | m; }
static uint32_t fbits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

enum : uint32_t {
    OPD = 0x00EF7BC0,   /* the pre-pass OPD (the image's own: {007867A0, TOC}) */
    GCTX = 0x20000000, CFG = 0x20001000, CFG2 = 0x20001100, CFG3 = 0x20001200, VATAB = 0x20002000,
    MATS = 0x20010000, MTAB = 0x20018000, TEXD = 0x20020000, LMTEX = 0x20030000,
    FPOBJ = 0x20100000, VPOBJ = 0x20200000, MESH = 0x20300000, POOL = 0x20400000, ROT = 0x20480000,
    RECS = 0x20500000, PLBUF = 0x20600000, REPS = 0x20700000,
    FIFO = 0x21000000, FIFO_END = 0x21800000, RINGBUF = 0x22000000, STACK = 0x2F000000,
};

/* texture descriptor tex k (what 00B7DDA4 copies): 8 words */
static uint32_t texd(uint32_t k)
{
    const uint32_t t = TEXD + k * 0x40;
    for (uint32_t w = 0; w < 8; w++) W32(t + 4 * w, 0x01010101u * (w + 1) ^ (k << 12) ^ 0x80000000u);
    return t;
}

/* FP object (00B79884): +2 ucode length, +4/+6 TEX_COORD_CONTROL bits, +8 1D60, +0xC 08E4, +0x10 ucode offset,
   +0x14 patch slots (+0x18 + 4 * slot: offset of {count, rows}) */
static uint32_t fpobj(uint32_t k, uint32_t nslots, bool fixed_zero = false)
{
    const uint32_t fp = FPOBJ + k * 0x400;
    W16(fp + 0x00, 0); W16(fp + 0x02, 0x100);
    W16(fp + 0x04, 0x0155 + k); W16(fp + 0x06, 0x02A3 ^ k);
    W32(fp + 0x08, 0x00010000u + k);
    W32(fp + 0x0C, fixed_zero ? 0 : (0x00200000u + k * 0x400) | 1);
    W32(fp + 0x10, 0x100);
    W32(fp + 0x14, nslots);
    uint32_t list = fp + 0x60;
    for (uint32_t s = 0; s < 16; s++) {
        W32(fp + 0x18 + 4 * s, list - fp);
        W16(list, 1); W16(list + 2, (s + k) % 16);
        list += 4;
    }
    for (uint32_t w = 0; w < 0x40; w++) W32(fp + 0x100 + 4 * w, 0x10000001u * (w + 1) ^ (k << 8));
    return fp;
}

/* VP object (00B79CCC): ni instructions, slot, 1FF0 / 1FF4 / 1EF8, nc constants */
static uint32_t vpobj(uint32_t k, uint32_t ni, uint32_t nc, const uint32_t* ids)
{
    const uint32_t vp = VPOBJ + k * 0x800;
    W16(vp, ni); W16(vp + 2, 0x40 + k * 0x20);
    W32(vp + 4, 0x0000FF0Fu ^ k); W32(vp + 8, 0x00003FE1u ^ k); W32(vp + 0xC, k & 1);
    W16(vp + 0x12, 0x400); W16(vp + 0x16, nc);
    for (uint32_t j = 0; j < nc; j++) W32(vp + 0x18 + 4 * j, ids[j]);
    const uint32_t vals = vp + ((nc * 4 + 0x27) & ~0xFu);
    for (uint32_t j = 0; j < nc * 4; j++) W32(vals + 4 * j, fbits(0.5f + j + k));
    for (uint32_t w = 0; w < ni * 4; w++) W32(vp + 0x400 + 4 * w, 0x40001C6Cu + w * 0x01010101u + k);
    return vp;
}

struct Opt { bool gate = true, a2c_msaa = false, deferral = false, ring_fp = true; uint32_t rep_n = 6; };

static void common(const Opt& o)
{
    /* gcm context: begin / end / current; vertex arrays 0-1 on, unit 7 bound */
    W32(0x012B24E8, GCTX);
    W32(GCTX + 0, FIFO); W32(GCTX + 4, FIFO_END); W32(GCTX + 8, FIFO); W32(GCTX + 0xC, 0);
    W16(GCTX + 0x18, 0x0003);
    for (uint32_t u = 0; u < 15; u++) W32(GCTX + 0x1C + 4 * u, u == 7 ? texd(60) : 0);
    W32(GCTX + 0x5C, 0); W32(GCTX + 0x60, 0);
    W32(0x012D70A4, FIFO_END);
    /* the FP ring {base, size, cursor} and io base (0: io offset == EA) */
    W32(0x012D6F94, RINGBUF); W32(0x012D6F98, 0x100000); W32(0x012D6F9C, 0); W32(0x012D6F50, 0); W32(0x012D6F54, 0);
    /* config: +0x1C gate, [[+0x10]+0x3C]+0xC bits 12-15 MSAA */
    W32(0x00F1F070, CFG); W8(CFG + 0x1C, o.gate ? 1 : 0);
    W32(CFG + 0x10, CFG2); W32(CFG2 + 0x3C, CFG3); W32(CFG3 + 0xC, o.a2c_msaa ? 0x4000u : 0);
    W32(0x012C8D18, POOL); W32(0x012C8D20, o.rep_n); W32(0x012C8D24, REPS);
    W32(0x012B6500, MATS); W32(0x012B65E0, LMTEX);
    W32(0x012B2E98, PLBUF); W32(0x012B2E9C, o.deferral ? PLBUF + 16 : PLBUF);
    for (uint32_t w = 0; w < 8; w++) { W32(0x012B22C0 + 4 * w, 0x22220000u + w); W32(0x012B2220 + 4 * w, 0x33330000u + w); }
    for (uint32_t i = 0; i < 0x80; i++) for (uint32_t w = 0; w < 8; w++) W32(LMTEX + 0x20 * i + 4 * w, 0x44000000u + i * 0x100 + w);
    /* c[19]'s scale (00762F34 multiplies by 1 / it) */
    W32(0x012B64D0, fbits(32.0f)); W32(0x012B64D4, fbits(64.0f)); W32(0x012B64D8, fbits(128.0f)); W32(0x012B64DC, fbits(1.0f));
    /* c[17] */
    for (uint32_t w = 0; w < 4; w++) W32(0x00F23A78 + 4 * w, fbits(0.25f + w));
    /* vertex formats: table [0x00CF5864] of n [0x00CF5860] entries {index, type, size, stride}; masks by flags | 8 */
    W32(0x00CF5864, VATAB); W32(0x00CF5860, 6);
    for (uint32_t j = 0; j < 6; j++) { W8(VATAB + 4 * j, j == 5 ? 40 : j * 2); W8(VATAB + 4 * j + 1, 2 + j); W8(VATAB + 4 * j + 2, 3); W8(VATAB + 4 * j + 3, 0x10 + 4 * j); }
    for (uint32_t i = 0; i < 16; i++) W32(0x00F23A9C + 4 * i, (i & 1 ? 0x0005u : 0x0001u) | (i & 2 ? 0x0100u : 0) | (i & 8 ? 0x0010u : 0x0004u) | (i == 5 ? 1u << 8 : 0));
    /* FP table 0x00FCAA40 [0x2D7 + flags] / [0x2E7 + flags], VP table 0x00FE8400 [0x4C + (flags | c8)] */
    for (uint32_t i = 0; i < 0x20; i++) {
        const uint32_t k = i % 6;
        W32(0x00FCAA40 + 4 * (0x2D7 + i), fpobj(k, !o.ring_fp ? 0 : k == 3 ? 0 : 12 + k % 3, k == 5));
    }
    static const uint32_t ids_a[3] = {5, 20, 44}, ids_b[2] = {48, 49};
    for (uint32_t i = 0; i < 0x10; i++) W32(0x00FE8400 + 4 * (0x4C + i), vpobj(i % 5, 4 + i % 3, (i & 1) ? 3 : 2, (i & 1) ? ids_a : ids_b));
    /* materials (0x80): +0 / 4 / 8 / 0xC textures, +0x22 kind (0x13: 00764608), +0x23 bit 1 cull, +0x30 / 0x34 c21,
       +0x38 031C byte, +0x3C / +0x78 c22 */
    for (uint32_t m = 0; m < 10; m++) {
        const uint32_t a = MATS + m * 0x80;
        for (uint32_t u = 0; u < 4; u++) W32(a + 4 * u, texd(m * 4 + u));
        W8(a + 0x22, m == 9 ? 0x13 : 1); W8(a + 0x23, m & 2);
        W32(a + 0x30, fbits(m + 0.5f)); W32(a + 0x34, fbits(m - 0.75f));
        W8(a + 0x38, 0x10 * (m / 2) + 0x85); W32(a + 0x3C, fbits(2.0f + m)); W32(a + 0x78, fbits(3.0f + m));
    }
}

/* mesh k: 4 consecutive 0x40 entries (the mask walks them); mt = the material-table slot (+0xC) */
static uint32_t mesh(uint32_t k, uint32_t mt, uint32_t lm, uint32_t cnt0, uint32_t key30)
{
    const uint32_t m = MESH + k * 0x400;
    for (uint32_t j = 0; j < 4; j++) {
        const uint32_t e = m + 0x40 * j;
        W32(e, 0x00100000u + k * 0x10000 + j * 0x2000);
        W16(e + 4, 0x30 + k * 4 + j); W16(e + 6, 0x10 + j);
        W16(e + 0xA, lm); W8(e + 0xC, mt);
        for (uint32_t l = 0; l < 4; l++) { W16(e + 0x10 + 4 * l, 0x20 * l + j * 2); W16(e + 0x12 + 4 * l, (j == 0 ? cnt0 : 0x30) + 3 * l); }
        W16(e + 0x28, 40 + k * 10); W16(e + 0x2A, k & 1 ? 0 : 200);
        W16(e + 0x30, key30); W16(e + 0x32, (uint16_t)-1200 + k); W16(e + 0x34, 300 * (k + 1)); W16(e + 0x36, 0x7FFF);
    }
    return m;
}

/* instance k: +0x40 c36-39, +0x80 3 rows, +0xB0 3x3, +0xB4 patch slot, +0xD4 / D8 / DC buffers, +0xE6, +0xEC fade
   distance, +0xF0 material table (u16 pairs, mat / mat2) */
static uint32_t inst(uint32_t k, bool deferred, uint32_t e6, uint32_t m1, uint32_t m2)
{
    const uint32_t a = POOL + k * 0x100;
    for (uint32_t w = 0; w < 28; w++) W32(a + 0x40 + 4 * w, fbits(0.01f * w + k));
    const uint32_t rot = ROT + k * 0x40;
    for (uint32_t w = 0; w < 12; w++) W32(rot + 4 * w, fbits((w % 5 == 0 ? 1.0f : 0.125f) * (1 + k) - 0.0625f * w));
    W32(a + 0xB0, rot);
    W32(a + 0xB4, deferred ? 0x00ABC000u + k * 0x100 : 0);
    W32(a + 0xD4, 0x00500000u + k * 0x40); W32(a + 0xD8, (k & 1 ? 0x80000000u : 0u) | (0x10600000u + k * 0x80));
    W32(a + 0xDC, (k & 1 ? 0x80000000u : 0u) | (0x10300000u + k * 0x1000));
    W16(a + 0xE6, e6);
    W32(a + 0xEC, fbits(30.0f + 25.0f * k));
    const uint32_t t = MTAB + k * 0x40;
    W32(a + 0xF0, t);
    for (uint32_t s = 0; s < 4; s++) { W16(t + 4 * s, (m1 + s) % 10); W16(t + 4 * s + 2, (m2 + s) % 9); }
    return a;
}

struct Rec { uint32_t f, mesh, lod, inst, rep, mask, a2c; };

static void recs(const std::vector<Rec>& v)
{
    for (size_t i = 0; i < v.size(); i++) {
        const uint32_t r = RECS + (uint32_t)i * 0x10;
        W16(r, 2); W16(r + 2, v[i].f << 12 | 0x123);
        W32(r + 4, v[i].mesh | v[i].lod);
        W32(r + 8, v[i].inst << 16 | v[i].rep);
        W32(r + 0xC, v[i].mask << 16 | v[i].a2c);
    }
}

/* ------------------------------------------------------------------ output for word_oracle_r3.py */
static std::string g_bin;
static void put32(std::string& s, uint32_t v) { s.append((const char*)&v, 4); }
static void rec_out(uint32_t t, const std::vector<uint32_t>& head, const std::string& tail)
{
    put32(g_bin, t); put32(g_bin, (uint32_t)(head.size() * 4 + tail.size()));
    for (uint32_t h : head) put32(g_bin, h);
    g_bin += tail;
}

/* REC_FOLLOW for every top-level CALL of a FIFO copy: the target's words up to and including its RETURN (packet walk) */
static void follow_recs(const std::string& data, uint32_t put0, uint32_t fl, uint32_t bucket)
{
    const uint32_t n = (uint32_t)data.size() / 4, io = R32(0x012D6F54);
    for (uint32_t i = 0; i < n;) {
        uint32_t h;
        memcpy(&h, &data[4 * i], 4);
        h = _byteswap_ulong(h);
        if ((h & 3) == 2) {
            const uint32_t tea = (h & ~3u) + io;
            std::string t;
            for (uint32_t j = 0; j < 0x4000;) {
                const uint32_t w = R32(tea + 4 * j), cnt = (w & 3) || (w & 0xFFFF0003u) == 0x00020000u ? 0 : (w >> 18) & 0x7FF;
                for (uint32_t q = 0; q <= cnt; q++) put32(t, _byteswap_ulong(R32(tea + 4 * (j + q))));
                j += 1 + cnt;
                if ((w & 0xFFFF0003u) == 0x00020000u || (w & 3)) break;
            }
            rec_out(7, {put0 + 4 * i, h & ~3u, tea, fl, bucket, 1}, t);
            i++;
            continue;
        }
        i += (h & 3) || (h & 0xFFFF0003u) == 0x00020000u || (h & 0xE0000003u) == 0x20000000u ? 1 : 1 + ((h >> 18) & 0x7FF);
    }
}

static bool run(uint32_t k, uint32_t bucket, uint32_t n, uint32_t opd = OPD, void (*fn)(ppu_context*) = func_007867A0)
{
    g_frame = k;
    ppu_context ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.gpr[1] = STACK; ctx.gpr[2] = R32(opd + 4); ctx.gpr[3] = RECS; ctx.gpr[4] = n; ctx.gpr[13] = 0x2E000000;
    px_begin();
    r3nv_run(&ctx, 1, bucket, opd);
    const uint32_t put0 = R32(GCTX + 8);
    ppu_context g = ctx;
    fn(&g);
    while (g_trampoline_fn) { auto f = g_trampoline_fn; g_trampoline_fn = nullptr; f(&g); }
    const uint32_t put1 = R32(GCTX + 8);
    if (put1 < put0 || put1 > FIFO_END) { fprintf(stderr, "harness: frame %u: bad put %08X\n", k, put1); return false; }
    std::string data((const char*)vm_base + put0, put1 - put0), late = data;
    /* deferred draws: the guest leaves {EA, slot} in the patch list and (count + 255) / 256 + 8 zero words that the
       SPU job fills after the callback; stand in for it in the late copy (181C / 1820, BEGIN, the index words, END) */
    uint32_t ndef = 0;
    for (uint32_t e = PLBUF; e < R32(0x012B2E98); e += 8, ndef++) {
        const uint32_t ea = R32(e);
        uint32_t nw = 0;
        while (ea + 4 * nw < put1 && R32(ea + 4 * nw) == 0) nw++;
        if (ea < put0 || nw < 9) { fprintf(stderr, "harness: odd patch-list entry %08X (%u zero words)\n", ea, nw); return false; }
        const uint32_t nidx = nw - 8;
        std::vector<uint32_t> w = {hdr(0x181C, 2), 0x00377000u + ndef * 0x100, 0x11, hdr(0x1808, 1), 5, 0x40000000u | hdr(0x1824, nidx)};
        for (uint32_t i = 0; i < nidx; i++) w.push_back((nidx - 1 == i ? 0x0B000000u : 0xFF000000u) | (ndef * 0x1000 + i * 0x100));
        w.push_back(hdr(0x1808, 1)); w.push_back(0);
        for (uint32_t i = 0; i < nw; i++) { const uint32_t be = _byteswap_ulong(w[i]); memcpy(&late[ea - put0 + 4 * i], &be, 4); }
    }
    px_end(k, put0, put1, late);
    g_bin.clear();
    const uint32_t hd[5] = {0x44463252u, 1, k, 0, 0};
    g_bin.append((const char*)hd, 20);
    rec_out(1, {1, bucket, opd, R32(opd), RECS, n, put0, 1}, "");
    for (uint32_t fl = 1; fl <= 2; fl++) {
        rec_out(4, {put0, put1, fl, bucket, 1, 0}, fl == 1 ? data : late);
        follow_recs(fl == 1 ? data : late, put0, fl, bucket);
    }
    char path[600];
    snprintf(path, sizeof path, "%s\\fifodiff_f%06u.bin", g_dir, k);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fwrite(g_bin.data(), 1, g_bin.size(), f);
    fclose(f);
    printf("frame %u: bucket 0x%02X records %u -> %u FIFO words, %u deferred\n", k, bucket, n, (put1 - put0) / 4, ndef);
    return true;
}

#include "ncs_harness_shrub.inc"
#include "ncs_harness_shrubmain.inc"
#include "ncs_harness_shrub3.inc"
#include "ncs_harness_moby.inc"
#include "ncs_harness_decal.inc"
#include "ncs_harness_guppy.inc"
#include "ncs_harness_rt.inc"
#include <limits>
#include "ncs_harness_occl.inc"
#include "ncs_harness_squery.inc"

int main(int argc, char** argv)
{
    if (argc < 3) { fprintf(stderr, "usage: ncs_harness <out dir> <EBOOT.elf>\n"); return 2; }
    snprintf(g_dir, sizeof g_dir, "%s", argv[1]);
    if (const char* p = getenv("NCS_HARNESS_PIXELS")) g_px = atoi(p);
    {
        FILE* f = fopen(argv[2], "rb");
        if (!f) { fprintf(stderr, "cannot open %s\n", argv[2]); return 2; }
        fseek(f, 0, SEEK_END); g_elf.resize((size_t)ftell(f)); fseek(f, 0, SEEK_SET);
        fread(g_elf.data(), 1, g_elf.size(), f); fclose(f);
    }
    vm_base = (uint8_t*)VirtualAlloc(nullptr, VM_SIZE, MEM_RESERVE, PAGE_NOACCESS);
    if (!vm_base) { fprintf(stderr, "reserve failed\n"); return 1; }
    AddVectoredExceptionHandler(1, commit_on_touch);
    bool ok = true;
    uint32_t k = 0;
    auto fresh = [&](const Opt& o) { vm_reset(); load_elf(); common(o); };

    /* 0: plain pre-pass: flags 0 / 2 / 4 / 6, material changes (031C / 183C trackers), c[19] key change, e6 changes,
       mask walks, a >256-index mesh, LOD with 0 indices (no draw), reports in and out of range */
    {
        Opt o; fresh(o);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7), C = mesh(2, 2, 0xFFFF, 600, 9), Z = mesh(3, 3, 0xFFFF, 0, 9);
        inst(0, false, 0, 0, 4); inst(1, false, 3, 1, 5); inst(2, false, 3, 2, 6); inst(3, false, 0, 6, 7);
        recs({{0, A, 0, 0, 0, 0, 0}, {0, A, 1, 1, 1, 1, 0}, {2, B, 0, 2, 7, 0, 0}, {4, C, 2, 3, 2, 2, 0},
              {6, C, 0, 0, 3, 0, 0}, {0, Z, 0, 1, 9, 0, 0}, {4, B, 3, 2, 4, 5, 0}, {0, A, 1, 3, 5, 0, 0}});
        ok &= run(k++, 0x02, 8);
    }
    /* 1: flags & 1 (second material: units 9 / 0xC (lightmap or the default) / 0xB, 1690) and flags & 8 (unit 0) */
    {
        Opt o; fresh(o);
        const uint32_t A = mesh(0, 0, 3, 0x24, 7), B = mesh(1, 1, 0xFFFF, 0x140, 8);
        inst(0, false, 0, 0, 4); inst(1, false, 2, 3, 5); inst(2, false, 5, 1, 2);
        recs({{1, A, 0, 0, 0, 1, 0}, {1, B, 1, 1, 1, 0, 0}, {3, A, 0, 2, 2, 2, 0}, {5, B, 0, 0, 3, 3, 0},
              {8, A, 2, 1, 0, 0, 0}, {9, B, 0, 2, 4, 1, 0}, {0xD, A, 1, 0, 2, 0, 0}, {0xB, B, 2, 1, 1, 0, 0}});
        ok &= run(k++, 0x04, 8);
    }
    /* 2: alpha-to-coverage without MSAA (unit 5, FP base 0x2E7, VP / formats by flags | 8, the per-record fade patch) */
    {
        Opt o; fresh(o);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x30, 8);
        inst(0, false, 0, 0, 4); inst(1, false, 1, 3, 5); inst(2, false, 1, 1, 2);
        recs({{0, A, 0, 0, 0, 1, 1}, {0, B, 1, 1, 1, 0, 1}, {2, A, 0, 2, 2, 0, 1}, {1, B, 0, 0, 3, 1, 1}, {4, A, 1, 1, 0, 0, 1}});
        ok &= run(k++, 0x0D, 5);
    }
    /* 3: alpha-to-coverage with MSAA (AA_CONTROL 0xFFFF0011) and fixed FPs (08E4 predicted) */
    {
        Opt o; o.a2c_msaa = true; o.ring_fp = false; fresh(o);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x30, 8);
        inst(0, false, 0, 0, 4); inst(1, false, 1, 3, 5);
        recs({{0, A, 0, 0, 0, 1, 1}, {0, B, 1, 1, 1, 0, 1}, {6, A, 0, 0, 2, 2, 1}, {1, B, 0, 1, 3, 0, 1}});
        ok &= run(k++, 0x02, 4);
    }
    /* 4: deferral (two slots in the list, then direct again), fixed FPs */
    {
        Opt o; o.deferral = true; o.ring_fp = false; fresh(o);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x130, 8);
        inst(0, true, 0, 0, 4); inst(1, false, 1, 3, 5); inst(2, true, 2, 1, 2);
        recs({{0, A, 0, 0, 0, 0, 0}, {0, B, 1, 1, 1, 0, 0}, {1, B, 0, 2, 2, 1, 0}, {0, A, 1, 0, 3, 0, 0}, {0, B, 0, 1, 4, 0, 0}});
        ok &= run(k++, 0x04, 5);
    }
    /* 5: gate closed (config +0x1C = 0): nothing written */
    {
        Opt o; o.gate = false; fresh(o);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7);
        inst(0, false, 0, 0, 4);
        recs({{0, A, 0, 0, 0, 0, 0}});
        ok &= run(k++, 0x02, 1);
    }
    /* 6: an 0x13 material at a flag change (00764608 path): the run is unsupported (not judged) */
    {
        Opt o; fresh(o);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 0xFFFF, 0x30, 8);
        inst(0, false, 0, 0, 4); inst(1, false, 0, 8, 4);
        recs({{0, A, 0, 0, 0, 0, 0}, {2, B, 0, 1, 1, 0, 0}});
        ok &= run(k++, 0x02, 2);
    }
    /* ---- sky, buckets 0x32-0x37 (r3_native_sky.cpp), frames 500-599 */
    k = 500;
    struct SkyItem { uint32_t first, cnt; bool tex0; uint64_t key; uint32_t t8, t9; };
    enum : uint32_t { SKYDAT = 0x20800000, ITEMS = 0x20810000, SKYM = 0x20820000, KEYS = 0x20830000, KFPS = 0x20831000 };
    /* sky = 0x012C5C60 (dat, +4 dome vertices, +0x10 f1, +0x28 / +0x40 layers, +0x90 c42, +0xA0.. FP patch rows);
       FP table [0x14C..0x15C], VP table [0x68..0x70], formats [0x00CF5848..54], the item FP lookup 0x012B6500 +0x20 / 60 / 64 */
    auto sky_setup = [&](uint32_t dome_slots, uint32_t cloud_slots, uint32_t item_slots, uint32_t add_slots) {
        const uint32_t sky = 0x012C5C60;
        W32(sky, SKYDAT); W32(sky + 4, 0x00410000);
        W32(sky + 0x10, 0x3FF40000); W32(sky + 0x14, 0);   /* 1.25 */
        for (uint32_t j = 0; j < 6; j++) { const double d = 0.5 + 0.25 * j; uint64_t u; memcpy(&u, &d, 8); W32(sky + 0x28 + 8 * j, (uint32_t)(u >> 32)); W32(sky + 0x2C + 8 * j, (uint32_t)u); }
        for (uint32_t w = 0; w < 0x80 / 4 + 0x20; w++) W32(sky + 0x90 + 4 * w, fbits(0.0625f * w - 1.0f));
        for (uint32_t w = 0; w < 0x40; w++) W32(SKYDAT + 0x60 + 4 * w, fbits(0.2f + 0.1f * w));
        W32(SKYDAT + 0xE8, texd(40)); W32(SKYDAT + 0xEC, texd(41)); W32(SKYDAT + 0xF0, texd(42));
        W32(SKYDAT + 0xF8, 0x00420000); W32(SKYDAT + 0xFC, 0x80430000);
        W32(0x00FCAA40 + 0x14C, fpobj(8, dome_slots)); W32(0x00FCAA40 + 0x150, fpobj(9, cloud_slots));
        W32(0x00FCAA40 + 0x154, fpobj(10, cloud_slots ? 0 : 7)); W32(0x00FCAA40 + 0x158, fpobj(11, item_slots));
        W32(0x00FCAA40 + 0x15C, fpobj(12, add_slots));
        static const uint32_t ids_s[2] = {50, 51}, ids_t[1] = {60};
        W32(0x00FE8400 + 0x68, vpobj(5, 5, 2, ids_s)); W32(0x00FE8400 + 0x6C, vpobj(6, 6, 1, ids_t)); W32(0x00FE8400 + 0x70, vpobj(7, 4, 0, ids_t));
        /* vertex formats {index, type, size, stride}: the dome table, the item table */
        const uint32_t tA = VATAB + 0x100, tB = VATAB + 0x140;
        W32(0x00CF584C, tA); W32(0x00CF5848, 4); W32(0x00CF5854, tB); W32(0x00CF5850, 4);
        static const uint8_t ia[4] = {0, 1, 2, 8}, ib[4] = {0, 2, 3, 9};   /* dome mask 3: index 2 / 8 off */
        for (uint32_t j = 0; j < 4; j++) {
            W8(tA + 4 * j, ia[j]); W8(tA + 4 * j + 1, 2 + j); W8(tA + 4 * j + 2, 3 + (j & 1)); W8(tA + 4 * j + 3, 0x20);
            W8(tB + 4 * j, ib[j]); W8(tB + 4 * j + 1, 5 - j); W8(tB + 4 * j + 2, 2); W8(tB + 4 * j + 3, 0x18);
        }
        /* item FP lookup: keys 0x1111.. / 0x2222.. / 0x3333.., FPs fixed / patched (0x15 slots: 0x13 and 0x14) / fixed */
        W32(0x012B6560, KEYS); W32(0x012B6564, 3); W32(0x012B6520, KFPS);
        for (uint32_t j = 0; j < 3; j++) {
            W32(KEYS + 8 * j, 0x11111111u * (j + 1)); W32(KEYS + 8 * j + 4, 0xA0000000u + j);
            W32(KFPS + 16 * j, fpobj(13 + j, j == 1 ? 0x15 : 0));
        }
    };
    auto sky_mat = [&](uint32_t i, bool blend) {
        const uint32_t m = SKYM + 0x100 * i;
        for (uint32_t w = 0; w < 16; w++) W32(m + 4 * w, fbits(0.03125f * (w + 1) + i));
        W32(m + 0x40, blend ? 1 : 0);
        return m;
    };
    auto sky_recs = [&](const std::vector<SkyItem>& v) {
        for (size_t i = 0; i < v.size(); i++) {
            const uint32_t it = ITEMS + (uint32_t)i * 0x40, r = RECS + (uint32_t)i * 0x10;
            W32(it, v[i].first); W16(it + 4, v[i].cnt); W32(it + 8, v[i].tex0 ? texd(44 + (uint32_t)i % 3) : 0);
            W32(it + 0x20, v[i].t8); W32(it + 0x24, v[i].t9);
            W32(it + 0x28, (uint32_t)(v[i].key >> 32)); W32(it + 0x2C, (uint32_t)v[i].key);
            W16(r, 2); W16(r + 2, 0x123); W32(r + 4, it); W32(r + 8, sky_mat((uint32_t)i, false));
        }
    };
    const uint64_t K1 = 0x11111111A0000000ull, K2 = 0x22222222A0000001ull, K3 = 0x33333333A0000002ull, KX = 0x44444444ull;
    /* 500: dome, fixed FP (08E4 predicted); 501: dome, FP with slots 6.. patched (08E4 UNPREDICTED), unit 5 bound */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); sky_setup(v ? 8 : 0, 0, 0, 0);
        W32(RECS + 8, sky_mat(0, false));
        ok &= run(k++, 0x32, 1, 0x00EF7B68, func_0076DDE0);
    }
    /* 502: clouds with blend ([m+0x40] != 0), fixed FP, unit 5 already cached (no write); 503: clouds without blend,
       the +0x154 FP patched */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); sky_setup(0, v ? 0 : 0, 0, 0);
        if (v) W32(0x00FCAA40 + 0x154, fpobj(10, 9));
        else W32(GCTX + 0x1C + 4 * 5, R32(SKYDAT + 0xEC));
        W32(RECS + 8, sky_mat(0, v == 0));
        ok &= run(k++, 0x35, 1, 0x00EF7B70, func_0076E4EC);
    }
    const std::vector<SkyItem> mix = {
        {0x1000, 0x30, true, 0, 0, 0},                 /* no item FP */
        {0x2000, 0x150, true, K1, texd(50), texd(51)}, /* item FP (fixed) + units 8 / 9; >256 indices */
        {0x3000, 0x24, false, 0, 0, 0},                /* sky FP rebound; tex 0 = 0 */
        {0x4000, 0x60, true, K2, texd(50), 0},         /* patched item FP (0x13 / 0x14), unit 8 again (disabled since) */
        {0x5000, 0, true, K3, 0, texd(52)},            /* 0 indices, unit 9 only */
        {0x6000, 0x100, true, KX, texd(53), 0},        /* key not in the table: no item FP (t8 ignored) */
        {0x7000, 0x101, true, K1, 0, 0},               /* item FP, no units */
    };
    /* 504 / 505: items 0x33 / 0x36 (fixed sky FP), 506 / 507: items 0x34 / 0x37 (slot 5 patched, then fixed) */
    for (uint32_t v = 0; v < 4; v++) {
        Opt o; fresh(o); sky_setup(0, 0, v == 1 ? 3 : 0, v == 2 ? 6 : 0);
        sky_recs(mix);
        const bool add = v >= 2;
        ok &= run(k++, add ? (v == 2 ? 0x34 : 0x37) : (v == 0 ? 0x33 : 0x36), (uint32_t)mix.size(),
                  add ? 0x00EF7B80 : 0x00EF7B78, add ? func_0076F190 : func_0076EE18);
    }
    /* 508: item FP with units 0 / 8 / 9 already cached (no texture writes, nothing UNPREDICTED), then a record without
       one on the same unit-0 texture: its draw judges the unit 8 / 9 disables (1B0C / 1B2C = 0) */
    {
        Opt o; fresh(o); sky_setup(0, 0, 0, 0);
        const std::vector<SkyItem> v = {{0x1000, 0x40, true, K1, texd(54), texd(55)}, {0x1100, 0x40, true, 0, 0, 0}};
        sky_recs(v);
        W32(ITEMS + 0x40 + 8, R32(ITEMS + 8));
        W32(GCTX + 0x1C, R32(ITEMS + 8)); W32(GCTX + 0x1C + 4 * 8, texd(54)); W32(GCTX + 0x1C + 4 * 9, texd(55));
        ok &= run(k++, 0x33, 2, 0x00EF7B78, func_0076EE18);
    }
    /* ---- fixed geometry, buckets 0xB / 0x40 (r3_native_misc.cpp), frames 700-799 */
    k = 700;
    enum : uint32_t { PRIMS = 0x20900000, ILIST = 0x20910000, MTX = 0x20920000, LIGHT = 0x20930000 };
    struct FRec { uint32_t r, ni, inst0; };
    struct FPrim { uint32_t cnt, mat, f1; };
    /* X = 0x012C5880 (+0 prims, +0x9C report limit, +0xA0 report base), c52..83 at 0x012C5930, formats [0x00CF58D4 / D0],
       FP table +0xBF4 / +0xB58, VP table [0x92..0x95]; the room chain [0x012D7090 + 4 * [0x012B1FD8]] = the gcm context */
    auto fx_setup = [&](uint32_t lim, uint32_t base, const std::vector<FPrim>& prims) {
        W32(0x012C5880, PRIMS); W32(0x012C5880 + 0x9C, lim); W32(0x012C5880 + 0xA0, base);
        for (uint32_t w = 0; w < 128; w++) W32(0x012C5930 + 4 * w, fbits(0.015625f * w - 0.5f));
        const uint32_t t = VATAB + 0x200;
        W32(0x00CF58D4, t); W32(0x00CF58D0, 4);
        static const uint8_t ix[4] = {0, 1, 3, 6};   /* mask 3 keeps 0 / 1 (3 / 6 only for 0x40) */
        for (uint32_t j = 0; j < 4; j++) { W8(t + 4 * j, ix[j]); W8(t + 4 * j + 1, 2 + j); W8(t + 4 * j + 2, 3); W8(t + 4 * j + 3, 0x1C + 4 * j); }
        W32(0x00FCAA40 + 0xBF4, fpobj(20, 0)); W32(0x00FCAA40 + 0xB58, fpobj(21, 0));
        static const uint32_t ids_f[2] = {60, 61}, ids_g[1] = {62};
        for (uint32_t i = 0; i < 4; i++) W32(0x00FE8400 + 4 * (0x92 + i), vpobj(8 + i, 3 + i, i & 1 ? 1 : 2, i & 1 ? ids_g : ids_f));
        W32(0x012D7090, GCTX); W32(0x012B1FD8, 0);
        for (size_t i = 0; i < prims.size(); i++) {
            const uint32_t p = PRIMS + 0x80 * (uint32_t)i;
            W32(p, 0x00440000u + (uint32_t)i * 0x1000); W32(p + 4, (i & 1 ? 0x80000000u : 0u) | (0x00450000u + (uint32_t)i * 0x800));
            W32(p + 8, prims[i].cnt); W16(p + 0xE, prims[i].mat); W32(p + 0x10, prims[i].f1);
        }
        for (uint32_t m = 0; m < 64; m++) for (uint32_t w = 0; w < 16; w++) W32(MTX + 0x40 * m + 4 * w, fbits(0.25f * w + m - 3.0f));
    };
    auto fx_recs = [&](const std::vector<FRec>& v) {
        for (size_t i = 0; i < v.size(); i++) {
            const uint32_t r = RECS + 0x10 * (uint32_t)i, l = ILIST + 0x400 * (uint32_t)i;
            W16(r, 0x0B); W16(r + 2, v[i].r); W32(r + 4, l); W32(r + 8, v[i].ni);
            W32(r + 0xC, i == 0 ? MTX + 0x40 * 60 : 0x0BADF00Du);
            for (uint32_t j = 0; j < v[i].ni && j < 0x80; j++) {
                W32(l + 8 * j, MTX + 0x40 * ((v[i].inst0 + j) % 60));
                W32(l + 8 * j + 4, fbits(0.5f * j + (float)i));
            }
        }
    };
    const uint32_t SNAN = 0x7F800123u;
    const std::vector<FPrim> fprims = {{0x24, 0, fbits(1.5f)}, {0x100, 2, fbits(-2.0f)}, {0x250, 3, SNAN}, {0x200, 1, fbits(0.0f)}, {0x31, 2, 0x80000000u}};
    /* records: r = (VP bit 8, other 0xF00 bits) | prim; a VP switch, a same-bit change (VP call, cached), reports
       across the limit, >256 / 256-multiple index counts, an SNaN f1 and w, cull on / off */
    const std::vector<FRec> fmix = {{0x000, 2, 0}, {0x101, 3, 2}, {0x302, 2, 5}, {0x303, 1, 7}, {0x204, 2, 8}, {0x000, 1, 10}};
    /* 700: 0xB, reports for k < 5 (base 0x40), unit 0 never cached; 701: 0x40 with the gate on (0A6C / 0A70 = 0),
       units 6 / 13 cached, c51 from the light-state pointer path */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); fx_setup(5, 0x40, fprims); fx_recs(fmix);
        W32(ILIST + 0x400 + 4, SNAN);
        if (v) {
            W32(GCTX + 0x1C + 4 * 6, 0x012B2914); W32(GCTX + 0x1C + 4 * 13, 0x012B2200);
            W32(0x012C8A68, texd(56));
            W32(0x01353F80 + 0x1FE08, LIGHT);
            for (uint32_t w = 0; w < 12; w++) W32(LIGHT + 0x10 + 4 * w, w < 4 ? fbits(0.75f + w) : 0x40608020u + w * 0x01020304u);
        }
        ok &= run(k++, v ? 0x40 : 0x0B, (uint32_t)fmix.size(), v ? 0x00EF7B58 : 0x00EF7B50, v ? func_0076B9C8 : func_0076B3F8);
    }
    /* 702: 0xB with unit 0 cached on the first material, report base 0 (k = 0 -> idx 0: no report), limit past the
       end; 703: 0x40 with the gate off (0A70 = 1), the default c51 (no light state), base 0 (1E98 off for k = 0) */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; o.gate = v == 0; fresh(o); fx_setup(100, 0, fprims); fx_recs(fmix);
        W32(GCTX + 0x1C, R32(MATS));
        ok &= run(k++, v ? 0x40 : 0x0B, (uint32_t)fmix.size(), v ? 0x00EF7B58 : 0x00EF7B50, v ? func_0076B9C8 : func_0076B3F8);
    }
    /* 704 / 705: the FIFO room runs out mid-run (the room check before an instance / record): TRUNC */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); fx_setup(8, 0x80, fprims);
        const std::vector<FRec> big = {{0x000, 40, 0}, {0x101, 40, 3}};
        fx_recs(big);
        W32(0x012D70A4, FIFO + 0x8000 + 0x900);
        ok &= run(k++, v ? 0x40 : 0x0B, 2, v ? 0x00EF7B58 : 0x00EF7B50, v ? func_0076B9C8 : func_0076B3F8);
    }
    /* 706: room short at the start (no draws); 707: n = 0 (prologue only) */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); fx_setup(5, 0x40, fprims); fx_recs(fmix);
        if (!v) W32(0x012D70A4, FIFO + 0x7F00);
        ok &= run(k++, 0x0B, v ? 0 : (uint32_t)fmix.size(), 0x00EF7B50, func_0076B3F8);
    }
    /* 708: a record with n_i = 0 (the guest walks on until the room check fails): unsupported, not judged */
    {
        Opt o; fresh(o); fx_setup(5, 0x40, fprims);
        fx_recs({{0x000, 1, 0}, {0x001, 0, 1}});
        W32(0x012D70A4, FIFO + 0x8000 + 0x400);
        ok &= run(k++, 0x0B, 2, 0x00EF7B50, func_0076B3F8);
    }
    /* ---- list family, bucket 0xA (0072B870, r3_native_misc.cpp list_quads), frames 710-715 */
    k = 710;
    enum : uint32_t { OBJS = 0x20940000, DATS = 0x20950000, ROWS = 0x20960000 };
    struct LRec { uint32_t obj, first, cnt; };
    /* objects k (0x100): +0..0x2C c80..82, +0x30 material, +0x38 / +0x3C row block / its frame, +0x50 / +0x54 vertex
       offsets; materials +0x24 (1FF8) / +0x25 (row-block scale; 0x7F / 0x80 = the static block); frame 77 */
    auto lq_setup = [&](const std::vector<uint32_t>& omat) {
        W32(0x012B1FD4, 77);
        W32(0x012C9630, fbits(1.0f)); W32(0x012C9634, fbits(2.0f)); W32(0x012C9638, fbits(2.0f));
        const double T = 12.375; uint64_t tb; memcpy(&tb, &T, 8);
        W32(0x012AF280 + 0x78, (uint32_t)(tb >> 32)); W32(0x012AF280 + 0x7C, (uint32_t)tb);
        static const uint32_t ids_l[2] = {63, 64};
        W32(0x00FE8400 + 0x260, vpobj(12, 5, 2, ids_l)); W32(0x00FCAA40 + 0xBE4, fpobj(22, 0));
        const uint32_t t = VATAB + 0x300;
        W32(0x00CF5904, t); W32(0x00CF5900, 3);
        /* 007E6C38 entries {index, size, type, stride, b4, divider}: 0 / 2 / 3, index 2 with a divider bit */
        static const uint8_t ix[3] = {0, 2, 3};
        for (uint32_t j = 0; j < 3; j++) {
            const uint32_t e = t + 6 * j;
            W8(e, ix[j]); W8(e + 1, 2 + j); W8(e + 2, 2); W8(e + 3, 0x0C + 4 * j); W8(e + 4, j == 1 ? 0x11 : 0); W8(e + 5, j == 1);
        }
        static const uint8_t b25[6] = {0x40, 0x7F, 0x80, 0x10, 0xFF, 0x01};
        for (uint32_t m = 0; m < 6; m++) { W8(MATS + 0x80 * m + 0x24, 0x30 + m); W8(MATS + 0x80 * m + 0x25, b25[m]); }
        W32(0x012D7090, GCTX); W32(0x012B1FD8, 0);
        for (uint32_t o = 0; o < omat.size(); o++) {
            const uint32_t a = OBJS + 0x100 * o;
            for (uint32_t w = 0; w < 12; w++) W32(a + 4 * w, fbits(0.125f * w - o));
            W16(a + 0x30, omat[o]); W32(a + 0x38, 0); W32(a + 0x3C, 76);
            W32(a + 0x50, 0x00460000u + o * 0x1000); W32(a + 0x54, (o & 1 ? 0x80000000u : 0u) | (0x00470000u + o));
        }
    };
    auto lq_recs = [&](const std::vector<LRec>& v) {
        for (size_t i = 0; i < v.size(); i++) {
            const uint32_t r = RECS + 0x10 * (uint32_t)i, d = DATS + 0x100 * (uint32_t)i;
            W16(r, 0x0A); W32(r + 4, v[i].obj ? OBJS + 0x100 * (v[i].obj - 1) : 0); W32(r + 8, d); W32(r + 0xC, 0x0BADF00Du);
            W32(d, v[i].first); W32(d + 4, v[i].first + v[i].cnt);
            for (uint32_t w = 0; w < 20; w++) W32(d + 0x60 + 4 * w, fbits(0.5f * w + i));
        }
    };
    /* objects 1..6 on materials 0 (made now), 1 (0x7F static), 2 (0x80 static), 3 (made now), 4 (scale 0xFF), 0 (made
       earlier this frame: +0x3C = 77, rows at ROWS); obj 1 again after others (rows made earlier in this run) */
    const std::vector<uint32_t> lmats = {0, 1, 2, 3, 4, 0};
    const std::vector<LRec> lmix = {{1, 0, 0x24}, {1, 0x10, 0x100}, {2, 0x123, 0x250}, {6, 0x40, 0x31}, {1, 0x7FFFF0, 1},
                                    {3, 0, 0x200}, {4, 0x5, 0x1FF}, {5, 0x300, 0x101}, {1, 0x20, 0x4}};
    auto lq_cached = [&]() {
        W32(OBJS + 0x500 + 0x3C, 77); W32(OBJS + 0x500 + 0x38, ROWS);
        for (uint32_t w = 0; w < 192; w++) W32(ROWS + 4 * w, fbits(0.03125f * w - 2.0f));
    };
    /* 710: the mix; 711: the gate closed (nothing written) */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; o.gate = v == 0; fresh(o); lq_setup(lmats); lq_recs(lmix); lq_cached();
        ok &= run(k++, 0x0A, (uint32_t)lmix.size(), 0x00EF7A20, func_0072B870);
    }
    /* 712: units 0 / 1 already on the first object's material, a zero object pointer first (prev = 0: no material call),
       then the cached object */
    {
        Opt o; fresh(o); lq_setup(lmats);
        lq_recs({{0, 0x10, 0x30}, {6, 0, 0x24}, {1, 0x8, 0x8}});
        lq_cached();
        W32(GCTX + 0x1C, R32(MATS)); W32(GCTX + 0x20, R32(MATS + 4));
        ok &= run(k++, 0x0A, 3, 0x00EF7A20, func_0072B870);
    }
    /* 713: the room runs out mid-run (the row blocks carve 0x300 each off the limit): TRUNC */
    {
        Opt o; fresh(o); lq_setup({0, 3, 5, 0, 3, 5, 0, 3});
        std::vector<LRec> big;
        for (uint32_t i = 0; i < 40; i++) big.push_back({1 + i % 8, 0x100 * i, 0x180});
        lq_recs(big);
        W32(0x012D70A4, FIFO + 0x8000 + 0x1400);
        ok &= run(k++, 0x0A, (uint32_t)big.size(), 0x00EF7A20, func_0072B870);
    }
    /* 714: a zero vertex count (an empty DRAW_ARRAYS packet): unsupported; 715: n = 0 (prologue only) */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); lq_setup(lmats);
        lq_recs({{1, 0, 0x10}, {2, 0x40, 0}});
        ok &= run(k++, 0x0A, v ? 0 : 2, 0x00EF7A20, func_0072B870);
    }

    /* ---- list family, bucket 0x41 (0072BCB4, OPD 0x00EF7A28, r3_native_misc.cpp list_quads2), frames 730-735: the 0xA
       objects / rows, plus units 1-3 (inline, word-judged), the FP pair [0x00FCAA40 + 0xBE8] / [+0xBEC] chosen by obj.b35
       or [0x012AF314], c83..92 from dat+0x10 */
    k = 730;
    auto l41_setup = [&](const std::vector<uint32_t>& omat, uint32_t fpslots, uint32_t g314) {
        lq_setup(omat);
        static const uint32_t ids_m[2] = {66, 67};
        W32(0x00FE8400 + 0x264, vpobj(13, 6, 2, ids_m));
        W32(0x00FCAA40 + 0xBE8, fpobj(23, fpslots)); W32(0x00FCAA40 + 0xBEC, fpobj(24, fpslots ? 3 : 0));
        W32(0x012AF314, g314);
        for (uint32_t w = 0; w < 4; w++) W32(0x012B3230 + 4 * w, 0x32300000u + w);
        for (uint32_t o = 0; o < omat.size(); o++) W8(OBJS + 0x100 * o + 0x35, o == 1 || o == 4 ? 1 + o : 0);
    };
    auto l41_recs = [&](const std::vector<LRec>& v) {
        lq_recs(v);
        for (size_t i = 0; i < v.size(); i++)
            for (uint32_t w = 0; w < 40; w++) W32(DATS + 0x100 * (uint32_t)i + 0x10 + 4 * w, fbits(0.25f * w - 3.0f * i));
    };
    /* 730: the 0xA mix (objects 2 / 5 with b35: FP 0xBE8 + unit 1, the rest FP 0xBEC), units 1-3 uncached, plain FPs;
       731: [0x012AF314] set (FP 0xBE8 + unit 1 for every object), the gate closed (unit 6 0x012B2220), ring FPs (slot 6
       patched in the prologue, slots 1..4 per object: 08E4 unpredicted), the VP and the first object's units 1-3 cached */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; o.gate = v == 0; fresh(o); l41_setup(lmats, v ? 7 : 0, v ? 0x100 : 0); l41_recs(lmix); lq_cached();
        if (v) {
            W32(GCTX + 0x60, R32(0x00FE8400 + 0x264));
            for (uint32_t u = 1; u < 4; u++) W32(GCTX + 0x1C + 4 * u, R32(MATS + 4 * u));
        }
        ok &= run(k++, 0x41, (uint32_t)lmix.size(), 0x00EF7A28, func_0072BCB4);
    }
    /* 732: a zero object pointer first (prev = 0: no object call), then objects on materials 0 / 3 with unit 2 cached
       on material 0 (skipped) and unit 3 on material 3 (written: each unit only when its own cache differs) */
    {
        Opt o; fresh(o); l41_setup(lmats, 0, 0);
        l41_recs({{0, 0x10, 0x30}, {1, 0, 0x24}, {4, 0x8, 0x108}, {4, 0x200, 0x100}, {1, 0x8, 0x8}});
        W32(GCTX + 0x24, R32(MATS + 8)); W32(GCTX + 0x28, R32(MATS + 3 * 0x80 + 0xC));
        ok &= run(k++, 0x41, 5, 0x00EF7A28, func_0072BCB4);
    }
    /* 733: the room runs out mid-run: TRUNC */
    {
        Opt o; fresh(o); l41_setup({0, 3, 5, 0, 3, 5, 0, 3}, 0, 0);
        std::vector<LRec> big;
        for (uint32_t i = 0; i < 40; i++) big.push_back({1 + i % 8, 0x100 * i, 0x180});
        l41_recs(big);
        W32(0x012D70A4, FIFO + 0x8000 + 0x1400);
        ok &= run(k++, 0x41, (uint32_t)big.size(), 0x00EF7A28, func_0072BCB4);
    }
    /* 734: a zero vertex count: unsupported; 735: n = 0 (prologue only) */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); l41_setup(lmats, 0, 0);
        l41_recs({{1, 0, 0x10}, {2, 0x40, 0}});
        ok &= run(k++, 0x41, v ? 0 : 2, 0x00EF7A28, func_0072BCB4);
    }
    /* 736: no unpredicted word in the run (every 00B7DDA4 unit cached: 0 on one texture shared by all materials, 6 / 5 /
       13 on the prologue's; plain FPs), so the inline units 1-3 are cover-judged (a missing unit word FAILs) */
    {
        Opt o; o.ring_fp = false; fresh(o); l41_setup(lmats, 0, 0); l41_recs(lmix); lq_cached();
        for (uint32_t m = 0; m < 10; m++) W32(MATS + m * 0x80, texd(77));
        W32(GCTX + 0x1C, texd(77)); W32(GCTX + 0x1C + 4 * 6, 0x012B2914); W32(GCTX + 0x1C + 4 * 5, 0x012B2200);
        W32(GCTX + 0x1C + 4 * 13, 0x012B2200);
        ok &= run(k++, 0x41, (uint32_t)lmix.size(), 0x00EF7A28, func_0072BCB4);
    }
    /* 737: room short at the start (0x41 has no gate): prologue only, no draws */
    {
        Opt o; fresh(o); l41_setup(lmats, 0, 0); l41_recs(lmix);
        W32(0x012D70A4, FIFO + 0x7F00);
        ok &= run(k++, 0x41, (uint32_t)lmix.size(), 0x00EF7A28, func_0072BCB4);
    }

    /* particles 0x58 (007E4D08): objects {+0x30 c32, +0x4C / +0x50 vertex buffers, +0x54 texture, +0x5C blend, +0x80 quads,
       +0x88 frustum far}; light sets 0 (16 entries: the 10-passed cap, flag-1 and culled lights), 1 (3), 2 (none) */
    const uint32_t POBJ = 0x20980000, LIGHTS = 0x20990000, LLIST = 0x209A0000;
    struct PRec { uint32_t obj, set; };
    auto pt_setup = [&]() {
        W32(0x012D6F54, 0x00100000);
        W32(0x012D7090, GCTX); W32(0x012B1FD8, 0);
        const uint32_t V = CFG2;
        W32(V, fbits(2.0f));
        static const float m0[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        static const float mv[16] = {0.8f, 0.0f, -0.6f, 0, 0, 1, 0, 0, 0.6f, 0.0f, 0.8f, 0, 3, -2, 5, 1};
        for (uint32_t w = 0; w < 16; w++) { W32(V + 0xC0 + 4 * w, fbits(mv[w])); W32(V + 0x220 + 4 * w, fbits(m0[w])); W32(V + 0x280 + 4 * w, fbits(m0[w])); }
        W32(V + 0x120, fbits(0)); W32(V + 0x124, fbits(0)); W32(V + 0x128, fbits(0)); W32(V + 0x12C, fbits(1));
        W32(V + 0x130, fbits(0)); W32(V + 0x134, fbits(0)); W32(V + 0x138, fbits(1)); W32(V + 0x13C, fbits(0));
        static const uint32_t ids_p[2] = {70, 71};
        W32(0x00FE8400 + 0x380, vpobj(13, 6, 2, ids_p)); W32(0x00FCAA40 + 0xCD0, fpobj(23, 0));
        const uint32_t t = VATAB + 0x400;
        W32(0x00CF58C4, t); W32(0x00CF58C0, 2);
        W8(t, 0); W8(t + 1, 2); W8(t + 2, 3); W8(t + 3, 0x18); W8(t + 4, 4); W8(t + 5, 4); W8(t + 6, 1); W8(t + 7, 4);
        W32(0x012C9580, LIGHTS);
        for (uint32_t i = 0; i < 20; i++) {
            const uint32_t L = LIGHTS + 0x50 * i;
            const float r = 1.0f + 0.5f * i, x = (i % 4) * 3.0f - 4.0f, y = (i % 3) - 1.0f, z = i == 6 || i == 9 ? -400.0f : 2.0f + i;
            for (uint32_t m = 0; m < 3; m++) for (uint32_t w = 0; w < 3; w++) W32(L + 0x10 * m + 4 * w, fbits(m == w ? 1.0f + 0.125f * i : 0.0625f * (m + w)));
            for (uint32_t m = 0; m < 3; m++) W32(L + 0x10 * m + 0xC, fbits(r + m));
            W32(L + 0x30, fbits(x)); W32(L + 0x34, fbits(y)); W32(L + 0x38, fbits(z)); W32(L + 0x3C, fbits(1));
            W32(L + 0x40, i == 3 || i == 11 ? 1u : 0x10u);
        }
        static const uint32_t nls[3] = {16, 3, 0};
        for (uint32_t st = 0; st < 3; st++) {
            W32(0x012C9654 + 4 * st, LLIST + 0x100 * st); W32(0x012C9664 + 4 * st, nls[st]);
            for (uint32_t j = 0; j < nls[st]; j++) { W32(LLIST + 0x100 * st + 8 * j, 0xABCD0000u + j); W32(LLIST + 0x100 * st + 8 * j + 4, st == 1 ? 13 - j : j + 1); }
        }
        for (uint32_t o = 0; o < 4; o++) {
            const uint32_t a = POBJ + 0x100 * o;
            for (uint32_t w = 0; w < 4; w++) W32(a + 0x30 + 4 * w, fbits(0.25f * w + o));
            W32(a + 0x4C, 0x00480000u + 0x1000 * o); W32(a + 0x50, 0x00490000u + 0x1000 * o);
            W32(a + 0x54, o == 2 ? 0 : texd(70 + o)); W32(a + 0x5C, o & 1);
            static const uint32_t qs[4] = {100, 64, 7, 0};
            W32(a + 0x80, qs[o]); W32(a + 0x88, fbits(o == 1 ? -30.0f : 50.0f + o));
        }
    };
    auto pt_recs = [&](const std::vector<PRec>& v) {
        for (size_t i = 0; i < v.size(); i++) {
            const uint32_t r = RECS + 0x10 * (uint32_t)i;
            W16(r, 0x58); W32(r + 4, POBJ + 0x100 * v[i].obj); W32(r + 8, v[i].set); W32(r + 0xC, 0x0BADF00Du);
        }
    };
    k = 720;
    /* 720: the mix (blend on / off, an empty texture skips its record, no lights + no quads, obj 0 again: cached tex) */
    {
        Opt o; fresh(o); pt_setup();
        const std::vector<PRec> pm = {{0, 0}, {1, 1}, {2, 0}, {3, 2}, {0, 1}};
        pt_recs(pm);
        ok &= run(k++, 0x58, (uint32_t)pm.size(), 0x00EF7D60, func_007E4D08);
    }
    /* 721: n = 0; 722: a long quad count (many 256-vertex words) with set 0 */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; fresh(o); pt_setup();
        W32(POBJ + 0x80, 0x523);
        pt_recs({{0, 0}, {1, 0}});
        ok &= run(k++, 0x58, v ? 2 : 0, 0x00EF7D60, func_007E4D08);
    }
    /* 723: FIFO room short of the per-record bound: the guest skips a record and goes on; the model says unsupported */
    {
        Opt o; fresh(o); pt_setup();
        W32(0x012D70A4, FIFO + 0x8C00);
        pt_recs({{0, 0}, {1, 1}, {0, 2}});
        ok &= run(k++, 0x58, 3, 0x00EF7D60, func_007E4D08);
    }
    /* ---- tie main pass, buckets 0x23 (00788678, OPD 0x00EF7BC8) / 0x24 (0078BCCC, OPD 0x00EF7BE8), frames 100-199 */
    k = 100;
    enum : uint32_t { BLK = 0x20900000, MTEX = 0x20A00000 };
    /* the prebuilt blocks 0x012D81C0 + 8 * i: 8 packets of 0x20 (7 words each), the code at +0x100 up to RETURN:
       VP (1E9C / 0B80 bursts / 1EA0 / 1FF0 / 1FF4 / 1EF8), constants by 1EFC, plain state */
    auto blocks = [&]() {
        for (uint32_t i = 0; i < 4; i++) {
            const uint32_t b = BLK + i * 0x1000;
            W32(0x012D81C0 + 8 * i, b); W16(0x012D81C4 + 8 * i, 0x40);
            for (uint32_t q = 0; q < 8; q++) {
                const uint32_t p = b + q * 0x20;
                if (q & 1) {
                    const uint32_t w[7] = {hdr(0x0A78, 1), 0x100 + q + i * 0x10, hdr(0x0310, 2), q & 2 ? 1u : 0u, 0x80030000u | q, hdr(0x1D7C, 1), 0xFFFF0000u | (q << 4) | i};
                    for (uint32_t j = 0; j < 7; j++) W32(p + 4 * j, w[j]);
                } else {
                    const uint32_t w[7] = {hdr(0x1EFC, 5), 11 + (q >> 1), fbits(0.5f * q + i), fbits(1.5f), fbits(-2.0f * q), fbits(0.125f * i), hdr(0x0100, 0)};
                    for (uint32_t j = 0; j < 7; j++) W32(p + 4 * j, w[j]);
                }
            }
            uint32_t a = b + 0x100;
            auto put = [&](uint32_t v) { W32(a, v); a += 4; };
            const uint32_t ni = 5 + i;
            put(hdr(0x1E9C, 1)); put(0x10 + i * 0x20);
            for (uint32_t w = 0; w < ni * 4;) {
                const uint32_t m = ni * 4 - w < 16 ? ni * 4 - w : 16;
                put(hdr(0x0B80, m));
                for (uint32_t j = 0; j < m; j++, w++) put(0x40001C6Cu + w * 0x01010101u + i * 0x111);
            }
            put(hdr(0x1EA0, 1)); put(0x10 + i * 0x20);
            put(hdr(0x1FF0, 2)); put(0x0000FF0Fu ^ i); put(0x00003FE1u ^ i);
            put(hdr(0x1EF8, 1)); put(i & 1);
            put(hdr(0x1EFC, 9)); put(44 + i);
            for (uint32_t j = 0; j < 8; j++) put(fbits(0.25f * j - i));
            put(0x40000000u | hdr(0x1D78, 2)); put(1); put(0x10 + i);   /* non-incrementing: 1D78 = the last */
            put(hdr(0x0A7C, 1)); put(0x20 + i);
            put(0x00020000u);   /* RETURN */
        }
    };
    /* material +0x40 = the unit-7 slot; the FP tables [0xB2 / 0x132 / 0x1C2 + (mat2 ? 0x40 : 0 | sel)] (fixed FPs
       unless ring); formats 0x00CF585C / 0x00CF586C; units 4 / 5 / 6 / 13 sources; the room chain 0x012D7090 */
    auto main_setup = [&](bool ring) {
        blocks();
        for (uint32_t m = 0; m < 10; m++) W32(MATS + m * 0x80 + 0x40, m % 4);
        for (uint32_t m = 0; m < 10; m++) for (uint32_t w = 0; w < 4; w++) W32(MATS + m * 0x80 + 0x50 + 4 * w, fbits(0.5f * w + m));
        for (uint32_t b = 0; b < 3; b++) {
            const uint32_t base = b == 0 ? 0xB2 : b == 1 ? 0x132 : 0x1C2;
            for (uint32_t i = 0; i < 0x80; i++) {   /* 0x60..0x7F: the blended passes' | 0x20 with mat2 */
                const uint32_t kk = 6 + (i * 7 + b * 3) % 11;
                W32(0x00FCAA40 + 4 * (base + i), fpobj(kk, ring && (kk & 1) ? 12 : 0, false));
            }
        }
        const uint32_t tC = VATAB + 0x200, tD = VATAB + 0x240;
        W32(0x00CF586C, tC); W32(0x00CF5868, 5); W32(0x00CF585C, tD); W32(0x00CF5858, 3);
        for (uint32_t j = 0; j < 5; j++) { W8(tC + 4 * j, j * 3); W8(tC + 4 * j + 1, 2); W8(tC + 4 * j + 2, 4 - j % 2); W8(tC + 4 * j + 3, 0x14 + 4 * j); }
        for (uint32_t j = 0; j < 3; j++) { W8(tD + 4 * j, j + 1); W8(tD + 4 * j + 1, 3 + j); W8(tD + 4 * j + 2, 2); W8(tD + 4 * j + 3, 0x0C); }
        W32(0x012B65A8, MTEX);
        for (uint32_t w = 0; w < 0x400; w++) W32(MTEX + 4 * w, 0x55000000u + w);
        W32(0x012C8A68, texd(61)); W32(0x012C5E34, texd(62));
        for (uint32_t w = 0; w < 8; w++) W32(0x012B2914 + 4 * w, 0x66660000u + w);
        W32(0x012D7090, GCTX); W32(0x012B1FD8, 0);
        W32(0x012C8D24, 0x40);   /* report slot base: the 1E98 mode bits stay apart from the offset */
        for (uint32_t w = 0; w < 4; w++) W32(0x012C5F28 + 4 * w, 0x3F80BEEFu + w);
    };
    /* the main-pass instance fields: +0xC0 c17, +0xD0 stream, +0xE0 unit-7 base, +0xE4 index-buffer kind / unit 4
       slot, +0xF4 fade, +0xF8..0xFC the packed colour (c[4]); mat2 0xFFFF for the material-table slots in nomat2 */
    auto inst_main = [&](uint32_t kk, bool deferred, uint32_t e6, uint32_t m1, uint32_t m2, uint32_t e4, uint32_t nomat2) {
        const uint32_t a = inst(kk, deferred, e6, m1, m2);
        for (uint32_t w = 0; w < 4; w++) W32(a + 0xC0 + 4 * w, fbits(7.0f - w * 0.5f + kk));
        W32(a + 0xD0, (kk & 1 ? 0x80000000u : 0u) | (0x10700000u + kk * 0x100));
        W32(a + 0xE0, TEXD + 0x2000 + kk * 0x100);
        W16(a + 0xE4, e4);
        W32(a + 0xF4, fbits(0.75f + 0.125f * kk));
        W16(a + 0xF8, 0x1234 + kk * 0x1111); W16(a + 0xFA, 0x8001 - kk); W16(a + 0xFC, 0x00FF << (kk % 4));
        for (uint32_t s = 0; s < 4; s++) if (nomat2 >> s & 1) W16(R32(a + 0xF0) + 4 * s + 2, 0xFFFF);
        return a;
    };
    /* record bits: sel = bits & 0x1F (FP select; & 6 unit 7), packet = (bits >> 2) & 7 */
    /* 100: 0x23: flags 0 / 2 alternating (CALL 1 / 0, formats), material / mat2 / FP changes, mat2 0xFFFF, sel & 6 on
       and off (unit 7 / 1AEC), packets cached and not, lightmap / default unit 0xC, e4 0xFFFF or not, masks, reports
       in and out of range, a 0-index LOD (no draw), fixed FPs */
    {
        Opt o; fresh(o); main_setup(false);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7), C = mesh(2, 2, 5, 300, 9), Z = mesh(3, 3, 0xFFFF, 0, 9);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0x2); inst_main(1, false, 3, 1, 5, 3, 0); inst_main(2, false, 3, 2, 6, 0xFFFF, 0x5); inst_main(3, false, 0, 6, 7, 1, 0);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {0, A, 1, 1, 1, 1, 0x06}, {2, B, 0, 2, 7, 0, 0x0D}, {2, C, 2, 3, 2, 2, 0x11},
              {0, C, 0, 0, 3, 0, 0x10}, {0, Z, 0, 1, 9, 0, 0x04}, {2, B, 3, 2, 4, 5, 0x1E}, {0, A, 1, 3, 5, 0, 0x1E},
              {0, B, 0, 3, 6, 1, 0x00}, {2, A, 2, 0, 1, 0, 0x08}});
        ok &= run(k++, 0x23, 10, 0x00EF7BC8, func_00788678);
    }
    /* 101: 0x23 with ring FPs and deferral (two slots in the list) */
    {
        Opt o; o.deferral = true; fresh(o); main_setup(true);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x130, 8);
        inst_main(0, true, 0, 0, 4, 0xFFFF, 0); inst_main(1, false, 1, 3, 5, 2, 0x3); inst_main(2, true, 2, 1, 2, 0xFFFF, 0);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {0, B, 1, 1, 1, 0, 0x07}, {2, B, 0, 2, 2, 1, 0x0B}, {2, A, 1, 0, 3, 0, 0x02}, {0, B, 0, 1, 4, 0, 0x19}});
        ok &= run(k++, 0x23, 5, 0x00EF7BC8, func_00788678);
    }
    /* 102: 0x23, a flags & 8 record (00787798): the run is unsupported (not judged) */
    {
        Opt o; fresh(o); main_setup(false);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0); inst_main(1, false, 0, 2, 4, 0xFFFF, 0);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {8, A, 0, 1, 1, 0, 0x02}});
        ok &= run(k++, 0x23, 2, 0x00EF7BC8, func_00788678);
    }
    /* 103: 0x24: the key (mat2 present) switching CALL 2 / 3 and c[20], formats per branch, the 00785528 FP-0
       fallback (sel & ~0x10), sel & 6, packets, lightmaps, masks, reports, fixed FPs */
    {
        Opt o; fresh(o); main_setup(false);
        for (uint32_t i = 0; i < 0x60; i += 8) W32(0x00FCAA40 + 4 * (0x1C2 + (i | 0x10)), 0);   /* sel 0x10..: FP 0 */
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7), C = mesh(2, 2, 6, 300, 9);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0x1); inst_main(1, false, 3, 1, 5, 3, 0x6); inst_main(2, false, 4, 2, 6, 0xFFFF, 0x0); inst_main(3, false, 0, 5, 7, 1, 0xF);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {0, A, 1, 1, 1, 1, 0x16}, {0, B, 0, 2, 7, 0, 0x18}, {0, C, 2, 3, 2, 2, 0x11},
              {0, B, 0, 0, 3, 0, 0x10}, {0, A, 0, 1, 9, 3, 0x04}, {0, C, 3, 2, 4, 5, 0x1E}, {0, B, 1, 3, 5, 0, 0x00}});
        ok &= run(k++, 0x24, 8, 0x00EF7BE8, func_0078BCCC);
    }
    /* 104: 0x24 with ring FPs and deferral */
    {
        Opt o; o.deferral = true; fresh(o); main_setup(true);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x130, 8);
        inst_main(0, true, 0, 0, 4, 0xFFFF, 0x1); inst_main(1, false, 1, 3, 5, 2, 0); inst_main(2, true, 2, 1, 2, 0xFFFF, 0x2);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {0, B, 1, 1, 1, 0, 0x07}, {0, B, 0, 2, 2, 1, 0x0B}, {0, A, 1, 0, 3, 0, 0x06}});
        ok &= run(k++, 0x24, 4, 0x00EF7BE8, func_0078BCCC);
    }
    /* 105 / 106: gate closed (config +0x1C = 0: 0A70 = 1 only, unit 6 the default) */
    for (uint32_t v = 0; v < 2; v++) {
        Opt o; o.gate = false; fresh(o); main_setup(false);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0x2); inst_main(1, false, 0, 3, 4, 0xFFFF, 0);
        recs({{0, A, 0, 0, 0, 0, 0x06}, {0, A, 0, 1, 1, 1, 0x02}});
        ok &= v ? run(k++, 0x24, 2, 0x00EF7BE8, func_0078BCCC) : run(k++, 0x23, 2, 0x00EF7BC8, func_00788678);
    }
    /* 107-109: the far-range wrappers (bucket 6 0078D8E8 -> 007867A0, 0x27 0078E028 -> 00788678, 0x28 0078DC88 ->
       0078BCCC): viewport / clip / scale from cfg2 +0x20..0x34 / +0x48 (k = [0x0078D8E0] = 0.5 in the image: the products are exact) */
    auto far_cfg = [&](uint32_t v) {
        W32(CFG2 + 0x20, 3 + v); W32(CFG2 + 0x24, 5 + 2 * v); W32(CFG2 + 0x30, 957 - v); W32(CFG2 + 0x34, 701 + 3 * v);
        W32(CFG2 + 0x48, fbits(0.9921875f - 0.0703125f * v));
    };
    {
        Opt o; o.ring_fp = false; fresh(o); far_cfg(0);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x30, 8);
        inst(0, false, 0, 0, 4); inst(1, false, 1, 3, 5);
        recs({{0, A, 0, 0, 0, 1, 0}, {0, B, 1, 1, 1, 0, 0}, {6, A, 0, 0, 2, 2, 0}, {1, B, 0, 1, 3, 0, 0}});
        ok &= run(k++, 0x06, 4, 0x00EF7C00, func_0078D8E8);
    }
    {
        Opt o; fresh(o); main_setup(false); far_cfg(1);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0x2); inst_main(1, false, 3, 1, 5, 3, 0);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {2, B, 1, 1, 1, 1, 0x06}, {0, B, 0, 0, 2, 0, 0x11}});
        ok &= run(k++, 0x27, 3, 0x00EF7C10, func_0078E028);
    }
    {
        Opt o; fresh(o); main_setup(false); far_cfg(2);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0x1); inst_main(1, false, 3, 1, 5, 3, 0x6);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {0, B, 1, 1, 1, 1, 0x16}, {0, A, 0, 0, 2, 0, 0x04}});
        ok &= run(k++, 0x28, 3, 0x00EF7C08, func_0078DC88);
    }
    /* 110-114: the blended ties, bucket 0x3A (00789E58, OPD 0x00EF7BD0) / 0x3B (0078C500, OPD 0x00EF7BF0): c[10] from
       cfg2 +0x188..0x1B8 (w - eps, eps doubled 0 / 1 / several times), the fade alpha (bit 0x100; dist inst +0xEC,
       mesh +0x28 / +0x2A: a-fade, clamped at 0, b-fade, clamped at 1, neither) into c[20] past the 1/255 threshold */
    auto blend_cfg = [&](uint32_t v) {
        static const float ws[4] = {0.5f, 3000.0f, 100000.0f, -7.25f};
        W32(CFG2 + 0x188, fbits(0.25f + v)); W32(CFG2 + 0x198, fbits(-1.5f * v)); W32(CFG2 + 0x1A8, fbits(8.0f)); W32(CFG2 + 0x1B8, fbits(ws[v]));
    };
    auto dist = [&](uint32_t kk, float d) { W32(POOL + kk * 0x100 + 0xEC, fbits(d)); };
    /* 110: 0x3A: flags 0 / 2 (CALL 1 / 0, 00784F10 + 007844CC / 007848A8 + the inline loop), the alpha cases, a step
       under the threshold (no write), FP / material changes and repeats (00783948 re-points 08E4), fixed FPs */
    {
        Opt o; fresh(o); main_setup(false); blend_cfg(0);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7), C = mesh(2, 2, 5, 300, 9), Z = mesh(3, 3, 0xFFFF, 0, 9);
        W16(C + 0x28, 0);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0x2); inst_main(1, false, 3, 1, 5, 3, 0); inst_main(2, false, 3, 2, 6, 0xFFFF, 0x5);
        inst_main(3, false, 0, 6, 7, 1, 0); inst_main(4, false, 1, 0, 4, 2, 0);
        dist(0, 33.0f); dist(1, 33.1f); dist(2, 170.0f); dist(3, 33.12f); dist(4, 250.0f);
        recs({{0, A, 0, 0, 0, 0, 0x102}, {0, A, 1, 1, 1, 1, 0x106}, {2, B, 0, 3, 7, 0, 0x10D}, {2, C, 2, 2, 2, 2, 0x111},
              {0, C, 0, 0, 3, 0, 0x110}, {0, Z, 0, 1, 9, 0, 0x04}, {2, B, 3, 2, 4, 5, 0x11E}, {0, A, 1, 3, 5, 0, 0x11E},
              {0, A, 0, 1, 6, 1, 0x11E}, {2, C, 1, 4, 1, 0, 0x108}, {2, C, 0, 4, 2, 0, 0x108}, {0, A, 2, 0, 1, 0, 0x08}});
        ok &= run(k++, 0x3A, 12, 0x00EF7BD0, func_00789E58);
    }
    /* 111: 0x3A with ring FPs (00783948's ring copy for an unchanged FP) and deferral */
    {
        Opt o; o.deferral = true; fresh(o); main_setup(true); blend_cfg(1);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x130, 8);
        inst_main(0, true, 0, 0, 4, 0xFFFF, 0); inst_main(1, false, 1, 3, 5, 2, 0x3); inst_main(2, true, 2, 1, 2, 0xFFFF, 0);
        dist(0, 35.0f); dist(1, 47.5f); dist(2, 20.0f);
        recs({{0, A, 0, 0, 0, 0, 0x103}, {0, A, 1, 0, 1, 0, 0x103}, {2, B, 0, 1, 2, 1, 0x10B}, {2, B, 1, 1, 3, 0, 0x10B}, {0, B, 0, 2, 4, 0, 0x119}});
        ok &= run(k++, 0x3A, 5, 0x00EF7BD0, func_00789E58);
    }
    /* 112: 0x3A, a flags & 8 record (00788F10 takes the rest): the run is unsupported (not judged) */
    {
        Opt o; fresh(o); main_setup(false); blend_cfg(0);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0); inst_main(1, false, 0, 2, 4, 0xFFFF, 0);
        recs({{0, A, 0, 0, 0, 0, 0x02}, {8, A, 0, 1, 1, 0, 0x02}});
        ok &= run(k++, 0x3A, 2, 0x00EF7BD0, func_00789E58);
    }
    /* 113: 0x3B: mat2 present / absent (FP | 0x40, units 8-0xC), the 00785528 FP-0 fallback under | 0x20, the alpha
       cases, sel & 6, packets, masks, fixed FPs */
    {
        Opt o; fresh(o); main_setup(false); blend_cfg(2);
        for (uint32_t i = 0; i < 0x80; i += 8) if (i & 0x20) W32(0x00FCAA40 + 4 * (0x1C2 + (i | 0x10)), 0);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7), C = mesh(2, 2, 6, 300, 9);
        W16(C + 0x28, 0);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0x1); inst_main(1, false, 3, 1, 5, 3, 0x6); inst_main(2, false, 4, 2, 6, 0xFFFF, 0x0); inst_main(3, false, 0, 5, 7, 1, 0xF);
        dist(0, 33.0f); dist(1, 36.0f); dist(2, 160.0f); dist(3, 161.0f);
        recs({{0, A, 0, 0, 0, 0, 0x102}, {0, A, 1, 1, 1, 1, 0x116}, {0, B, 0, 2, 7, 0, 0x118}, {0, C, 2, 3, 2, 2, 0x111},
              {0, B, 0, 0, 3, 0, 0x010}, {0, A, 0, 1, 9, 3, 0x104}, {0, C, 3, 2, 4, 5, 0x11E}, {0, C, 1, 3, 5, 0, 0x100}});
        ok &= run(k++, 0x3B, 8, 0x00EF7BF0, func_0078C500);
    }
    /* 114: 0x3B with ring FPs, deferral and the gate closed (unit 6 the default) */
    {
        Opt o; o.deferral = true; o.gate = false; fresh(o); main_setup(true); blend_cfg(3);
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x130, 8);
        inst_main(0, true, 0, 0, 4, 0xFFFF, 0x1); inst_main(1, false, 1, 3, 5, 2, 0); inst_main(2, true, 2, 1, 2, 0xFFFF, 0x2);
        dist(0, 39.0f); dist(1, 30.0f); dist(2, 64.0f);
        recs({{0, A, 0, 0, 0, 0, 0x102}, {0, B, 1, 1, 1, 0, 0x107}, {0, B, 0, 1, 2, 1, 0x107}, {0, A, 1, 2, 3, 0, 0x106}});
        ok &= run(k++, 0x3B, 4, 0x00EF7BF0, func_0078C500);
    }
    /* 115 / 116: bucket 0x3F (0078B400, OPD 0x00EF7BE0): VP [0x00FE84AC], FP [0x00FCAD00], unit 0 = [material] on a
       material change (the gctx +0x1C cache), 1834 on +0xE6 changes from 0, the fade alpha, masks; 116 deferral, ring
       FP and unit 0 already holding the first record's texture */
    {
        Opt o; fresh(o); main_setup(false); blend_cfg(0);
        static const uint32_t ids3f[2] = {48, 49};
        W32(0x00FE84AC, vpobj(3, 5, 2, ids3f)); W32(0x00FCAD00, fpobj(9, 0, false));
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 2, 0x40, 7), C = mesh(2, 2, 5, 300, 9);
        W16(C + 0x28, 0);
        inst_main(0, false, 0, 0, 4, 0xFFFF, 0); inst_main(1, false, 3, 1, 5, 3, 0); inst_main(2, false, 3, 2, 6, 0xFFFF, 0);
        inst_main(3, false, 0, 6, 7, 1, 0);
        dist(0, 33.0f); dist(1, 33.1f); dist(2, 170.0f); dist(3, 250.0f);
        recs({{0, A, 0, 0, 0, 0, 0x100}, {0, A, 1, 1, 1, 1, 0x100}, {0, B, 0, 1, 2, 3, 0x000}, {0, C, 2, 2, 3, 2, 0x100},
              {0, C, 0, 2, 4, 0, 0x100}, {0, A, 0, 3, 5, 1, 0x100}, {0, B, 1, 0, 6, 0, 0x000}});
        ok &= run(k++, 0x3F, 7, 0x00EF7BE0, func_0078B400);
    }
    {
        Opt o; o.deferral = true; fresh(o); main_setup(true); blend_cfg(1);
        static const uint32_t ids3f[3] = {5, 20, 44};
        W32(0x00FE84AC, vpobj(1, 4, 3, ids3f)); W32(0x00FCAD00, fpobj(7, 12, false));
        const uint32_t A = mesh(0, 0, 0xFFFF, 0x24, 7), B = mesh(1, 1, 3, 0x130, 8);
        inst_main(0, true, 0, 0, 4, 0xFFFF, 0); inst_main(1, false, 1, 3, 5, 2, 0); inst_main(2, true, 2, 1, 2, 0xFFFF, 0);
        W32(GCTX + 0x1C, R32(MATS + 0 * 0x80));
        dist(0, 35.0f); dist(1, 47.5f); dist(2, 20.0f);
        recs({{0, A, 0, 0, 0, 0, 0x100}, {0, A, 1, 0, 1, 0, 0x100}, {0, B, 0, 1, 2, 1, 0x100}, {0, B, 1, 2, 3, 0, 0x100}});
        ok &= run(k++, 0x3F, 4, 0x00EF7BE0, func_0078B400);
    }
    shrub_frames(fresh, ok);
    shrubmain_frames(fresh, main_setup, ok);
    shrub3_frames(fresh, main_setup, ok);
    moby_frames(fresh, ok);
    decal_frames(fresh, ok);
    guppy_frames(fresh, ok);
    rt_frames(fresh, ok);
    rt1a_frames(fresh, ok);
    rt1c_frames(fresh, ok);
    occl_frames(fresh, ok);
    squery_frames(fresh, ok);
    rt12_frames(fresh, ok);
    rt11_frames(fresh, ok);
    printf("records handed to the RSX side: %u; harness faults: %d\n", g_nrec, g_bad);
    if (g_px && (!px_summary(g_dir, g_px == 2) || g_pxbad)) ok = false;
    return ok && !g_bad ? 0 : 1;
}
