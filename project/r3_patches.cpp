// Resistance 3: community RPCS3 patches (patch.yml), ported as guest-memory
// data patches applied once at boot, after the EBOOT is loaded and before the
// game's entry runs -- the moment RPCS3 applies them.
//
// Only disc EBOOT 1.00 is supported: BCUS98176 / BCES01118 01.00, PPU hashes
// 502feb2351d2b637a2704d5a50cb44bc1b781532 (US) and
// 2701cf372814d59f26e771dc9394323d4f799682 (EU), which share every address.
// Every write checks the original value first and is skipped (logged) on a
// mismatch, so another EBOOT (e.g. 1.05) never gets patched at the wrong place.
//
// Code patches (instruction edits) cannot be byte-patched: the PPU code is
// recompiled. Those live as hooks in tools/hooks/r3.json (see README,
// "RPCS3 patches").
//
//   Unlock FPS (Whatcookie, boma), tied to R2_FPS:
//     be32 0x00F02AD4 0x38D1B717   0.001 s frame-time floor -> 0.0001 (here,
//                                  and again by the limiter hook)
//     be32 0x007EEAC8 lfs ...      the game clock's 1/75 lower clamp: the
//                                  r3_dt_floor / r3_dt_ceil hooks in
//                                  func_007EEA44 (tools/hooks/r3.json)
//     be32 0x00736C44 nop          the limiter's wait: the r2_frame_period
//                                  hook in func_00736BAC
//   R2_PATCH_FPS_FLOORS=1  applies the floor at 30 fps too.
//   R2_PATCH_FOV=1         "Extended FOV" (illusion), off by default.
//                          R2_PATCH_FOV_VALUE=<1.0..2.0> view width multiplier, or
//                          <0.3..1.0> the patch's constant (0.7 by default); a value
//                          turns it on by itself unless R2_PATCH_FOV=0. Applied at the
//                          camera frustum setter (R3_FOV_SAFE, below), not as the
//                          constant, unless R3_FOV_SAFE=0.
//   R3_ULTRAWIDE, R3_LOD_SCALE: hooks in tools/hooks/r3.json, see below.
//   R3_MOVE_START_FIX=0    the game's own walk-start test (fails above ~30-75 fps):
//                          r3_move_start_hook in func_001B0EC0, see below.
//   R3_CAR_DT_FIX=0        path-following vehicles' fixed 1/30 s body-bounce step
//                          (pool 0x005F43D8), see r3_car_dt_tick below.
//   R3_PHYS_DT_FIX=0       destruction/debris SPU solver's fixed 1/30 s step (job
//                          igPhysDestruction, hooks/spu/igjob_00D70E00.json), see
//                          r3_phys_dt_tick below.
//   R3_NO_LOADSHED=0       restores the game's GPU-time governor (LOD x0.75 and the
//                          960x640 drop on "slow" frames); default: off (no shedding).
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "ps3emu/ps3types.h"
#include "ppu_recomp.h"
#include "r3_fov_math.h"
#include "r3_dtfloor.h"
#include <atomic>
#include <chrono>
#include <mutex>

extern "C" double r2_fps_target(void);   /* stubs.cpp: 30 = the game's own limiter */
extern "C" void r3_fov_set_live(const char* v);
extern "C" int r3_fov_safe_mode(void);
extern "C" double r3_target_aspect(void);
extern "C" double r3_lod_scale(void);
extern "C" int r2rsx_enabled(void);   /* rpcs3_bridge: 1 = Compatible (RPCS3) renderer */

namespace {

/* -1 unset, 0 off, 1 on */
int env_flag(const char* name)
{
    const char* e = getenv(name);
    if (!e || !*e) return -1;
    if (*e == '0' || !_stricmp(e, "off") || !_stricmp(e, "false") || !_stricmp(e, "no")) return 0;
    return 1;
}

uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
float u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

/* Write `val` at `ea` if it still holds `orig`. */
bool poke32(const char* patch, uint32_t ea, uint32_t orig, uint32_t val)
{
    const uint32_t cur = vm_read32(ea);
    if (cur == val) return true;
    if (cur != orig) {
        fprintf(stderr, "[patch] %s: 0x%08X holds %08X, expected %08X -- skipped (not EBOOT 1.00?)\n",
                patch, ea, cur, orig);
        return false;
    }
    vm_write32(ea, val);
    return true;
}

} // namespace

extern "C" void r3_patches_apply(void)
{
    /* Unlock FPS: the 0.001 s floor. Written here so nothing reads it before
     * the first limiter call; the limiter hook writes it again if needed. */
    if (r2_fps_target() != 30.0 || env_flag("R2_PATCH_FPS_FLOORS") == 1) {
        const bool ok = poke32("fps_floor", 0x00F02AD4u, 0x3A83126Fu, 0x38D1B717u);
        fprintf(stderr, "[patch] Unlock FPS frame-time floor: %s\n", ok ? "on" : "skipped");
    } else {
        fprintf(stderr, "[patch] Unlock FPS: off (R2_FPS=30, the game's own limiter)\n");
    }

    /* Field of view (R2_PATCH_FOV_VALUE, the launcher / F10 / Options "Field of view"): on with
     * R2_PATCH_FOV=1 (= 0.7) or a value alone; R2_PATCH_FOV=0 keeps it off either way. Applied at
     * the frustum setter (R3_FOV_SAFE, default) or as the old constant patch (R3_FOV_SAFE=0). */
    const int fov_flag = env_flag("R2_PATCH_FOV");
    const char* fov_val = getenv("R2_PATCH_FOV_VALUE");
    if (fov_flag == 1 || (fov_flag != 0 && fov_val && *fov_val)) {
        const char* v = (fov_val && *fov_val) ? fov_val : "0.7";
        double sc, k;
        if (!r3fov::parse_fov(v, &sc, &k)) {
            fprintf(stderr, "[patch] R2_PATCH_FOV_VALUE=%s out of range (1.0..2.0 wider, or 0.3..1.0 legacy), using 0.7\n", v);
            v = "0.7";
        }
        r3_fov_set_live(v);
    } else {
        fprintf(stderr, "[patch] Extended FOV (R2_PATCH_FOV): off\n");
    }
    r3_fov_safe_mode();
    r3_target_aspect();

    /* GPU-time load shedding (same governor family as R2's func_002C3780). func_003DCA40, the
     * per-frame step around the frame body func_003DC3F8, converts the previous frame's RSX
     * time (report timestamps, 0x012B6054) to ms and compares it with budget = [0x012B1F40] *
     * 2000.0 (float pool 0x003DC9F8: +0x28 2000.0, +0x2C 1.125, +0x30 2.0, +0x34 1.33, +0x38 1.01,
     * +0x3C 0.9, +0x40 0.84, +0x44 0.75). Above 1.33x / 2x it multiplies the frame's LOD
     * distance scale [0x010F4570+0x2C] by 0.75 (restored at the end of the step), above 1.125x
     * it flags the frame and drops the scene to 960x640 inside the 960x704 targets
     * ([0x012B1F20] = {w, h}). The port's RSX times are host times (shader builds, readbacks,
     * 3x resolution), not PS3 GPU times, so heavy view directions trip it frame by frame:
     * models switch LOD and the scene changes size (upscaler resets) -- detail popping in and
     * out with the view angle. The pool is read only by func_003DCA40 (checked over every
     * function that forms 0x003DC9F8); a huge 2000.0 means no frame is over budget, i.e. the
     * game's normal full-detail path. Default on; R3_NO_LOADSHED=0 restores the game's governor. */
    if (env_flag("R3_NO_LOADSHED") != 0) {
        const bool ok = poke32("no_loadshed", 0x003DCA20u, f2u(2000.0f), f2u(1.0e20f));
        fprintf(stderr, "[patch] no GPU load shedding (LOD x0.75 / 960x640 drop) (R3_NO_LOADSHED): %s\n", ok ? "on" : "skipped");
    } else {
        fprintf(stderr, "[patch] no GPU load shedding (R3_NO_LOADSHED): off (game governor)\n");
    }

    const double lod = r3_lod_scale();
    if (lod != 1.0) fprintf(stderr, "[patch] LOD distance scale (R3_LOD_SCALE): %.2f\n", lod);
    else            fprintf(stderr, "[patch] LOD distance scale (R3_LOD_SCALE): off\n");
}

/* ---- R3_ULTRAWIDE / R3_FOV_SAFE / R3_LOD_SCALE --------------------------------------------
 *
 * The game's tanf (func_00B6CDE8, the same code as R2's func_00788068) has a constant term K at
 * 0x00F0608C (1.0). The old "Extended FOV" patch lowers K, which widens every tangent the game
 * takes: the camera's, but also the shadow cascade fitting, light frustums and the LOD maths --
 * the misaligned / jumping shadows and the black bands of RPCS3 issue #14124 (the community patch
 * was removed for it). Here the widening is applied once, to the inputs of the camera frustum
 * setter func_00799EF0 (r3 = frustum, f1 near, f2 far, f3 horizontal FOV in degrees, f4 aspect
 * w/h, f5/f6 offsets; it stores near/far at +0/+4, the aspect at +0xC, the FOV in radians at
 * +0x10, the vertical FOV at +0x14, tan(h/2)/tan(v/2) at +0x18/+0x1C and the projection at +0x140).
 * The culling planes and the shadow cascades are derived from that frustum, so they follow; the
 * other tanf users keep the original maths. Only 16:9 frustums (aspect 1.70..1.86: the scene,
 * cutscene and viewmodel cameras) are touched; shadow and cube-map frustums (~1) are not.
 *
 * Several callers feed the frustum's own stored FOV and aspect back in every frame
 * (func_001B3E28, func_00276BA4; the viewmodel frustum takes the scene's aspect), so a memo
 * (r3fov::Table) maps a widened value back to its original before widening again.
 *
 *   R3_ULTRAWIDE=off|16:9 (default: 16:9 picture, pillarboxed)
 *               =auto        follow the game window's client area (live)
 *               =21:9 | 32:9 | <w>:<h> | <w>x<h> | <float>   fixed
 *     Hor+: wider than 16:9 keeps the vertical FOV and widens the horizontal one; narrower keeps
 *     the horizontal FOV. The renderer stretches the 16:9 picture to the window
 *     (r2rsx_bridge.cpp, stretch_to_display_area); RSX_HUD_FIX=1 keeps the HUD in a 16:9 area.
 *   R3_FOV_SAFE=1 (default) the FOV setting at the setter; =0 the old constant patch.
 *   R3_FOV_VIEWMODEL=1  the first-person arms / weapon widen with the FOV setting too (default:
 *     they keep their own FOV; ultrawide still applies to them).
 *   R3_LOD_SCALE=<1.0..4.0> LOD / fade distances x n (default 1.0).
 *   R3_LOD_FOV_COMP=0   no LOD compensation for the widening (default on: a widened frustum
 *     keeps the original LOD distances instead of switching to lower detail sooner). */
#include <mutex>
extern "C" void* g_kbm_hwnd;   /* the game window (cellPad.c) */
extern "C" volatile long g_port_frame_no;   /* cellPad.c: frames presented */
extern "C" int r3_level_gen(void);          /* r3_pcextra.cpp: +1 when the game opens another level */
extern "C" __declspec(dllimport) int __stdcall GetClientRect(void* hwnd, long* rect);
extern "C" __declspec(dllimport) unsigned long long __stdcall GetTickCount64(void);

namespace {
const uint32_t kFovConst = 0x00F0608Cu;
/* viewmodel frustums (view+0x2280): func_003F5478 sets [cam+0x2170]+0x2280 from FOV [player+0x2144];
 * func_00276BA4 re-feeds one's own +0x10/+0xC (0x276EE8) and copies it into another view's +0x2280
 * (0x276F50). The table also remembers per frustum that it is a viewmodel. */
bool viewmodel_call(uint32_t lr) { return lr == 0x003F5608u || lr == 0x00276EE8u || lr == 0x00276F50u; }
std::mutex g_fov_mu;
r3fov::Table g_tab;
bool g_tab_used = false;
double g_fov_scale = 1.0, g_fov_k = 1.0;      /* the FOV setting (safe mode) */

double kmem(void)
{
    const float k = u2f(vm_read32(kFovConst));
    return (k >= 0.3f && k <= 1.0f) ? (double)k : 1.0;
}

bool viewmodel_widens(void)
{
    static int w = -1;
    if (w < 0) {
        w = env_flag("R3_FOV_VIEWMODEL") == 1;
        fprintf(stderr, "[patch] FOV viewmodel (R3_FOV_VIEWMODEL): %s\n", w ? "widened" : "original FOV");
    }
    return w != 0;
}
} // namespace

extern "C" int r3_fov_safe_mode(void)
{
    static int m = -1;
    if (m < 0) {
        m = env_flag("R3_FOV_SAFE") != 0;
        fprintf(stderr, "[patch] FOV safe mode (R3_FOV_SAFE): %s\n", m ? "on (camera frustum only)" : "off (constant patch)");
    }
    return m;
}

/* R3_ULTRAWIDE, at boot and live (F10 menu / Options rows, r3_pcport.cpp): the mode and the fixed
 * aspect are read by the frustum hook every frame, so a change takes effect on the next frame. */
extern "C" void r2rsx_set_stretch(int on);   /* rpcs3_bridge: the picture stretched over the window */
namespace {
std::atomic<int> g_aspect_mode{-1};          /* -1 not read yet, 0 off, 1 follow the window, 2 fixed */
std::atomic<double> g_aspect_fixed{0.0};
std::once_flag g_aspect_once;
} // namespace

extern "C" void r3_aspect_set_live(const char* e)
{
    double fixed = 0.0;
    int mode = r3fov::parse_aspect(e, &fixed);
    fprintf(stderr, "[aspect] R3_ULTRAWIDE=%s: %s\n", (e && *e) ? e : "(unset)",
            mode == 0 ? "off (16:9)" : mode == 1 ? "Hor+, follows the window" : "Hor+, fixed");
    if (mode == 2) fprintf(stderr, "[aspect] target %.4f\n", fixed);
    /* the native renderers (R2_RSX=vulkan/native/d3d12) always pillarbox the 16:9 image, so a
     * wider frustum would only squeeze the picture: stay at 16:9 there */
    if (mode != 0 && !r2rsx_enabled()) {
        fprintf(stderr, "[aspect] WARNING: R3_ULTRAWIDE=%s needs the Compatible (RPCS3) renderer; the native "
                        "renderer (R2_RSX=%s) shows 16:9 with side bars -- ultrawide off\n",
                e, getenv("R2_RSX") ? getenv("R2_RSX") : "?");
        mode = 0;
    }
    g_aspect_fixed.store(fixed);
    g_aspect_mode.store(mode);
    if (r2rsx_enabled()) r2rsx_set_stretch(mode != 0);
}

extern "C" double r3_target_aspect(void)
{
    static double live = 16.0 / 9.0;
    static unsigned long long next = 0;
    std::call_once(g_aspect_once, [] { if (g_aspect_mode.load() < 0) r3_aspect_set_live(getenv("R3_ULTRAWIDE")); });
    const int mode = g_aspect_mode.load();
    if (mode <= 0) return 0.0;
    if (mode == 2) return g_aspect_fixed.load();
    const unsigned long long now = GetTickCount64();
    if (now >= next && g_kbm_hwnd) {
        next = now + 250;
        long r[4] = {0, 0, 0, 0};
        if (GetClientRect(g_kbm_hwnd, r) && r[2] > 64 && r[3] > 64) {
            const double a = (double)r[2] / (double)r[3];
            if (fabs(a - live) > 0.002) {
                live = a;
                fprintf(stderr, "[aspect] window %ldx%ld: aspect %.4f\n", r[2], r[3], a);
            }
        }
    }
    return live;
}

/* the FOV setting, at boot and live (F10 menu / Options rows, r3_pcport.cpp): "" = original */
extern "C" void r3_fov_set_live(const char* v)
{
    double sc, k;
    if (!r3fov::parse_fov(v, &sc, &k)) { fprintf(stderr, "[patch] FOV: bad value '%s', ignored\n", v ? v : ""); return; }
    if (r3_fov_safe_mode()) {
        std::lock_guard<std::mutex> lk(g_fov_mu);
        g_fov_scale = sc; g_fov_k = k;
        fprintf(stderr, "[patch] Extended FOV: %s (safe: camera frustum only)\n",
                (sc == 1.0 && k == 1.0) ? "original" : v);
        return;
    }
    const double kk = k != 1.0 ? k : sc != 1.0 ? r3fov::k_for_scale(sc) : 1.0;
    const uint32_t cur = vm_read32(kFovConst);
    if (!(u2f(cur) >= 0.3f && u2f(cur) <= 1.0f)) {
        fprintf(stderr, "[patch] fov: 0x%08X holds %08X -- skipped (not EBOOT 1.00?)\n", kFovConst, cur);
        return;
    }
    vm_write32(kFovConst, f2u((float)kk));
    fprintf(stderr, "[patch] Extended FOV: %s (constant patch, K %.3f)\n", kk == 1.0 ? "original" : "on", kk);
}

/* func_00799EF0 entry (tools/hooks/r3.json) */
extern "C" void r3_frustum_hook(ppu_context* ctx)
{
    const double t = r3_target_aspect();
    const bool safe = r3_fov_safe_mode() != 0;
    std::lock_guard<std::mutex> lk(g_fov_mu);
    const bool fov_on = safe && (g_fov_scale != 1.0 || g_fov_k != 1.0);
    if (!g_tab_used && t <= 0.0 && !fov_on) return;
    const r3fov::Setting st{ t, fov_on ? g_fov_scale : 1.0, fov_on ? g_fov_k : 1.0, kmem(), viewmodel_widens() };
    g_tab.begin((uint32_t)g_port_frame_no, r3_level_gen());
    double nf, na;
    if (!r3fov::frustum_step(g_tab, (uint32_t)ctx->gpr[3], ctx->fpr[3], ctx->fpr[4], viewmodel_call((uint32_t)ctx->lr),
                             st, &nf, &na))
        return;
    ctx->fpr[3] = (double)(float)nf;
    ctx->fpr[4] = (double)(float)na;
    g_tab_used = true;
}

/* R3_LOD_SCALE=<1.0..4.0>, default 1.0 (off). func_0079C918 (r3 = view, f1 = multiplier; called
 * by the frame renderer at 0x274EB4 with [R17+0x2C]) computes the LOD projection scale
 * (W/2) / tan(fov/2) * tan(36 deg) / (W0/2) * f1 into view+0x4C and its inverse into the globals
 * 0x012B64D0.. that the LOD distance tests use; larger = detail kept further out. */
extern "C" double r3_lod_scale(void)
{
    static double s = -1.0;
    if (s < 0.0) {
        s = 1.0;
        if (const char* e = getenv("R3_LOD_SCALE")) {
            const double x = atof(e);
            if (x >= 1.0 && x <= 4.0) s = x;
            else if (*e && x != 0.0)
                fprintf(stderr, "[patch] R3_LOD_SCALE=%s out of range 1.0..4.0, using 1.0\n", e);
        }
    }
    return s;
}

/* LOD multiplier for view `view`: R3_LOD_SCALE times, with R3_LOD_FOV_COMP (default on), the
 * widening applied to that view's frustum (so a wider FOV does not drop detail sooner). */
static double lod_factor(uint32_t view)
{
    static int comp = -1;
    if (comp < 0) {
        comp = env_flag("R3_LOD_FOV_COMP") != 0;
        fprintf(stderr, "[patch] LOD FOV compensation (R3_LOD_FOV_COMP): %s\n", comp ? "on" : "off");
    }
    double m = r3_lod_scale();
    if (comp) {
        std::lock_guard<std::mutex> lk(g_fov_mu);
        if (g_tab_used) m *= g_tab.widening(view, (double)u2f(vm_read32(view + 0x10)), kmem());
    }
    return m;
}

/* func_0079C918 entry (tools/hooks/r3.json): f1 is the caller's multiplier */
extern "C" void r3_lod_hook(ppu_context* ctx)
{
    const double m = lod_factor((uint32_t)ctx->gpr[3]);
    if (m != 1.0) ctx->fpr[1] = (double)(float)(ctx->fpr[1] * m);
}

/* func_0079C810 return (tools/hooks/r3.json): the same LOD scale as func_0079C918 with no
 * multiplier and no store, returned in f1 (r31 = view). Its callers keep it in f31 for their
 * size-vs-distance tests: 0x0075F50C (object radius [+0x14] * scale vs distance, func_007B9A28)
 * and 0x00778404 (scale passed on via f31 around func_00776FA8). */
extern "C" void r3_lod_ret_hook(ppu_context* ctx)
{
    const double m = lod_factor((uint32_t)ctx->gpr[31]);
    if (m != 1.0) ctx->fpr[1] = (double)(float)(ctx->fpr[1] * m);
}
/* R3_MOVE_START_FIX (default on; 0 = the game's original test). Ground state 0x2B1
 * (func_001B0EC0), before its func_00187130 call at 0x001B11B4: while the measured velocity
 * is zero (r27 != 0), the steering rates f2/f3 are scaled so the first step from a standstill
 * is as large as at 30 fps; otherwise the 0.3 m/s start test at 0x001B11E4 zeroes it above
 * ~30-75 fps and the hero cannot walk again until a jump (GitHub R3 #14). See r3_dtfloor.h. */
static uint32_t g_move_entry;   /* current controller ring entry of the ground-state update */

/* func_001B0EC0 at 0x001B0F3C (tools/hooks/r3.json): r30 = the hero's controller entry */
extern "C" void r3_move_note_entry(uint64_t entry) { g_move_entry = (uint32_t)entry; }

extern "C" void r3_move_start_hook(ppu_context* ctx, uint64_t vel_zero, uint64_t state)
{
    static int on = -1;
    static r3_movelock_watch watch = {};
    if (on < 0) {
        on = env_flag("R3_MOVE_START_FIX") != 0;
        fprintf(stderr, "[patch] walk-start fix (R3_MOVE_START_FIX): %s\n", on ? "on" : "off");
    }
    const bool vz = (uint32_t)vel_zero != 0;
    const double dt = (double)u2f(vm_read32(0x012DAE0Cu)), scale = (double)u2f(vm_read32(0x012DAE08u));
    const double k = r3_move_start_boost(dt, scale);
    if (!watch.fired && g_move_entry) {
        const double sx = (double)u2f(vm_read32(g_move_entry + 0x10)), sy = (double)u2f(vm_read32(g_move_entry + 0x14));
        const int held = sx * sx + sy * sy >= 0.0625;
        const double now = (double)std::chrono::duration_cast<std::chrono::microseconds>(
                               std::chrono::steady_clock::now().time_since_epoch()).count() / 1000.0;
        if (r3_movelock_step(&watch, now, held, vz, 150.0)) {
            const uint32_t h = vm_read32((uint32_t)state + 0x14);
            fprintf(stderr,
                    "[move-lock] stick held 150 ms with zero hero velocity (ground state 0x2B1): fix=%d dt=%.5f scale=%.3f "
                    "boost=%.2f maxspd=%.3f rate=%.3f/%.3f stick=(%.2f,%.2f) vel120=(%.3f,%.3f,%.3f) "
                    "17a7=%u 17a8=%u ba=%u 252=%u 534=%08X 1684=%08X 16b0=%.2f\n",
                    on, dt, scale, k, ctx->fpr[1], ctx->fpr[2], ctx->fpr[3], sx, sy,
                    (double)u2f(vm_read32(h + 0x120)), (double)u2f(vm_read32(h + 0x124)), (double)u2f(vm_read32(h + 0x128)),
                    vm_read8(h + 0x17A7), vm_read8(h + 0x17A8), vm_read8(h + 0xBA), vm_read8(h + 0x252),
                    vm_read32(h + 0x534), vm_read32(h + 0x1684), (double)u2f(vm_read32(h + 0x16B0)));
        }
    }
    if (!on || !vz || k == 1.0) return;
    ctx->fpr[2] = (double)(float)(ctx->fpr[2] * k);
    ctx->fpr[3] = (double)(float)(ctx->fpr[3] * k);
}
/* R3_ANIM_BLEND_GUARD (default on; 0 = the game's original behaviour). RL 160363 / RPCS3 #16005
 * ("access violation writing 0x8c at 0x006d8c98"). The play-animation functions (func_006D4E58,
 * func_006D4AF0, func_006D53B8, func_006D57A8 and their entries 4 bytes earlier; f3 = crossfade
 * seconds) take a leaf and a blend node from the model's 32-slot animation tree (model+0x94:
 * slot table +0x1D0, free head +0x2E0, used count u8 +0x2F0) for each crossfade (f3 > 0) until the
 * fade ends. An animation restarted every frame piles crossfades up faster than they finish (more
 * so at high frame rates); at 32 the slot allocators (func_006D8878 / func_006D8C2C) carry on with a
 * NULL node, write through address 0 and the game exits. When the tree is nearly full the start is
 * made a hard switch (f3 = 0): each function's own path then frees the pending crossfades (the whole
 * tree, or the anim's layer) and replays the anim with a short 0.05 s fade. Below 28 used slots
 * nothing changes. R3_ANIM_BLEND_LOG=1 logs each time it steps in. */
extern "C" void r3_anim_blend_guard_ex(ppu_context* ctx, uint32_t model, uint32_t anim, uint32_t replay_lr)
{
    static int on = -1, log = 0;
    if (on < 0) {
        log = env_flag("R3_ANIM_BLEND_LOG") == 1;
        on = env_flag("R3_ANIM_BLEND_GUARD") != 0;
        if (log) fprintf(stderr, "[patch] anim blend-tree guard (R3_ANIM_BLEND_GUARD): %s\n", on ? "on" : "off");
    }
    if (!on || !(ctx->fpr[3] > 0.0) || !anim || !model) return;
    if ((uint32_t)ctx->lr == replay_lr) return;   /* the hard-switch path's own replay */
    const uint32_t tree = vm_read32(model + 0x94);
    if (!tree) return;
    const uint32_t used = vm_read8(tree + 0x2F0);
    if (vm_read32(tree + 0x2E0) != 0 && used < 28) return;
    if (log) {
        static unsigned n = 0;
        if (n < 200 && (++n <= 20 || n % 20 == 0))
            fprintf(stderr, "[anim-guard] tree %08X %u/32 slots used: anim %08X fade %.3f -> hard switch (lr %08X) #%u\n",
                    tree, used, anim, ctx->fpr[3], (uint32_t)ctx->lr, n);
    }
    ctx->fpr[3] = 0.0;
}

/* func_006D4E54 / func_006D4E58 entry (tools/hooks/r3.json): r3 = model, r4 = anim */
extern "C" void r3_anim_blend_guard(ppu_context* ctx)
{
    r3_anim_blend_guard_ex(ctx, (uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4], 0x006D4F14u);
}
/* R3_CAR_DT_FIX (default on; 0 = the game's fixed step). Path-following vehicles (PathFollowerCar,
 * vtable 0x00D54C28, slot +0x154 = func_005F4A60, run from the PathFollower update func_005E8C78)
 * bounce their body on a spring model: func_005F4538 adds each contact point's ground spring and
 * damping to the force/torque at +0x820/+0x840, then func_005F43E8 integrates it with a constant
 * 1/30 s step from its float pool 0x005F43D4 = {0.5, 1/30, 0.0001, 1.0, 0.4} (only reader):
 *     v(+0x834) += F.y * 0.5 * h;  body y += v * h;  w(+0x850) += T * 0.5 * h;  turn by |w| * 0.4 * h
 * The same update scales its other timer (+0x8CC) by the game clock's dt (0x012DAE0C), but this
 * step is once per frame at 1/30, so above 30 fps the bounce/sway runs faster than real time
 * (2x at 60). With the fix the pool's h is the frame's game-clock step (unscaled, clamped to at
 * most 1/30 like the original), written once per frame by the limiter; at the PS3's own 30 fps
 * limiter the constant stays 1/30. */
/* The frame's game-clock step (0x012DAE0C dt / 0x012DAE08 scale: unscaled by slow motion),
 * clamped to [1/500, 1/30] like the fixed steps it replaces. */
static double r3_frame_step(void)
{
    const double dt = (double)u2f(vm_read32(0x012DAE0Cu)), sc = (double)u2f(vm_read32(0x012DAE08u));
    double h = sc > 1e-4 ? dt / sc : 1.0 / 30.0;
    if (!(h > 0.0) || h > 1.0 / 30.0) h = 1.0 / 30.0;
    if (h < 1.0 / 500.0) h = 1.0 / 500.0;
    return h;
}
extern "C" volatile int g_r3_freecam = 0;   /* photo mode's free camera on (r3_pcextra.cpp); see r3_freecam_hook */
extern "C" void r3_car_dt_tick(int above30)
{
    static int on = -1;
    static uint32_t written = 0;
    const uint32_t ea = 0x005F43D8u, orig = 0x3D088889u;   /* 1/30 */
    if (on < 0) {
        on = env_flag("R3_CAR_DT_FIX") != 0;
        fprintf(stderr, "[patch] vehicle body step (R3_CAR_DT_FIX): %s\n", on ? "on" : "off");
    }
    const uint32_t cur = vm_read32(ea);
    if (cur != orig && cur != written) return;   /* not EBOOT 1.00 */
    uint32_t want = orig;
    if (g_r3_freecam) want = f2u(1e-4f);   /* free camera: the world frozen */
    else if (on && above30) want = f2u((float)r3_frame_step());
    if (cur != want) vm_write32(ea, want);
    written = want;
}

/* R3_PHYS_DT_FIX (default on; 0 = the game's fixed step). The destruction/debris rigid-body
 * solver, SPU job "igPhysDestruction" (image 0x00D70E00, kicked once per frame by func_008A2C88
 * from the physics frame func_0089A42C, with no dt in its parameters), steps its bodies with
 * constants built in its code at LS 0x57C4 / 0x5C90: h = 1/30 (0x3D088888), 1/h = 30, a
 * per-step decay 0.9125 of each body's +0x20 activity value (asleep below 1e-4), and the
 * per-step gravity velocity (0,-19.6/30,0) from its data at LS 0x80B0. Above 30 fps debris
 * flew, fell and settled faster than real time (2x at 60). The hooks in
 * tools/hooks/spu/igjob_00D70E00.json read these four words per job run: h, 1/h, 0.9125^(30h)
 * and the gravity-step scale 30h. At the PS3's own 30 fps limiter (or with the switch off)
 * they are the game's own constants bit for bit. */
extern "C" volatile uint32_t r3_phys_dt_k[4] = { 0x3D088888u, 0x41F00000u, 0x3F699999u, 0x3F800000u };
extern "C" uint32_t r3_phys_dt(void* /*spu ctx*/, int k) { return r3_phys_dt_k[k & 3]; }
extern "C" void r3_phys_dt_tick(int above30)
{
    static int on = -1;
    if (on < 0) {
        on = env_flag("R3_PHYS_DT_FIX") != 0;
        fprintf(stderr, "[patch] debris physics step (R3_PHYS_DT_FIX): %s\n", on ? "on" : "off");
    }
    const double h = g_r3_freecam ? 1e-4 : (on && above30) ? r3_frame_step() : 1.0 / 30.0;   /* free camera: frozen */
    /* A full 1/30 step (switch off, 30 fps, or clamped) uses the SPU code's own words: its h is
     * 0x3D088888, one ulp below (float)(1.0/30.0) = 0x3D088889. */
    if (h >= 1.0 / 30.0) {
        r3_phys_dt_k[0] = 0x3D088888u; r3_phys_dt_k[1] = 0x41F00000u;
        r3_phys_dt_k[2] = 0x3F699999u; r3_phys_dt_k[3] = 0x3F800000u;
        return;
    }
    const double r = 30.0 * h;
    r3_phys_dt_k[0] = f2u((float)h);
    r3_phys_dt_k[1] = f2u((float)(1.0 / h));
    r3_phys_dt_k[2] = f2u((float)std::pow((double)u2f(0x3F699999u), r));
    r3_phys_dt_k[3] = f2u((float)r);
}
/* R3_FREECAM (opt-in, photo mode): a free camera. While on (g_r3_freecam, set by r3_pcextra.cpp's
 * photo mode) the game keeps running with its clock clamped to 0.1 ms a frame (r3_dt_floor /
 * r3_dt_ceil, the dt ticks above), so the scene keeps being drawn but nothing moves, and the
 * player camera's world matrix is replaced here. func_0079C1D8 (r3 = frustum object, r4 = 4x4
 * world matrix: rows right, up, axis, position) stores the camera at frustum+0x100 and derives
 * the view matrix (+0xC0), its copies and the frustum planes from it, so culling, LOD and lighting
 * follow the new camera. The player camera's frustum is the player-0 view (player + 0x2170) + 0x1C00
 * (player table 0x01063DA0: count at +0x28, players from +8). */
namespace {
std::mutex g_fc_mu;
struct FreeCam {
    bool have = false;
    double p[3] = { 0, 0, 0 }, ax[3][3] = {};          /* position, rows right / up / axis (game's own basis) */
    double mv[3] = { 0, 0, 0 }, dyaw = 0, dpitch = 0;   /* pending input */
} g_fc;
uint32_t fc_main_frustum(void)
{
    if (vm_read32(0x01063DA0u + 0x28u) == 0) return 0;
    const uint32_t p0 = vm_read32(0x01063DA8u);
    if (!p0) return 0;
    const uint32_t view = vm_read32(p0 + 0x2170u);
    return view ? view + 0x1C00u : 0;
}
/* rotate v about the unit axis k by angle a (Rodrigues) */
void fc_rot(double v[3], const double k[3], double a)
{
    const double c = std::cos(a), s = std::sin(a), d = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    const double cr[3] = { k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0] };
    for (int i = 0; i < 3; i++) v[i] = v[i] * c + cr[i] * s + k[i] * d * (1.0 - c);
}
void fc_norm(double v[3])
{
    const double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-9) for (int i = 0; i < 3; i++) v[i] /= l;
}
}
/* movement in camera space (right, up, along the camera's forward), metres; rotation in radians */
extern "C" void r3_freecam_input(double right, double up, double fwd, double dyaw, double dpitch)
{
    std::lock_guard<std::mutex> lk(g_fc_mu);
    g_fc.mv[0] += right; g_fc.mv[1] += up; g_fc.mv[2] += fwd; g_fc.dyaw += dyaw; g_fc.dpitch += dpitch;
}
/* func_0079C1D8 entry (tools/hooks/r3.json) */
extern "C" void r3_freecam_hook(ppu_context* ctx)
{
    std::lock_guard<std::mutex> lk(g_fc_mu);
    if (!g_r3_freecam) {
        g_fc.have = false; g_fc.mv[0] = g_fc.mv[1] = g_fc.mv[2] = g_fc.dyaw = g_fc.dpitch = 0.0;
        return;
    }
    const uint32_t fr = (uint32_t)ctx->gpr[3], m = (uint32_t)ctx->gpr[4];
    if (!fr || !m || fr != fc_main_frustum()) return;
    float r[16];
    for (int i = 0; i < 16; i++) r[i] = u2f(vm_read32(m + 4u * (uint32_t)i));
    if (!g_fc.have) {
        const double zl = std::sqrt((double)r[8] * r[8] + (double)r[9] * r[9] + (double)r[10] * r[10]);
        if (!(zl > 0.5 && zl < 2.0)) return;
        for (int j = 0; j < 3; j++) { for (int i = 0; i < 3; i++) g_fc.ax[j][i] = r[4 * j + i]; fc_norm(g_fc.ax[j]); }
        g_fc.p[0] = r[12]; g_fc.p[1] = r[13]; g_fc.p[2] = r[14];
        g_fc.have = true;
        fprintf(stderr, "[freecam] on at (%.2f, %.2f, %.2f) axis (%.3f, %.3f, %.3f) up (%.3f, %.3f, %.3f)\n", g_fc.p[0], g_fc.p[1], g_fc.p[2],
                g_fc.ax[2][0], g_fc.ax[2][1], g_fc.ax[2][2], g_fc.ax[1][0], g_fc.ax[1][1], g_fc.ax[1][2]);
    }
    double (*ax)[3] = g_fc.ax;
    /* yaw about world up (+y), pitch about the camera's right axis; the game's basis and handedness are kept */
    if (g_fc.dyaw != 0.0) { const double wy[3] = { 0, 1, 0 }; for (int j = 0; j < 3; j++) fc_rot(ax[j], wy, g_fc.dyaw); }
    if (g_fc.dpitch != 0.0) {
        double y2[3] = { ax[1][0], ax[1][1], ax[1][2] }, z2[3] = { ax[2][0], ax[2][1], ax[2][2] };
        fc_rot(y2, ax[0], g_fc.dpitch); fc_rot(z2, ax[0], g_fc.dpitch);
        if (std::fabs(z2[1]) < 0.995 && y2[1] * ax[1][1] > 0.0)   /* stop short of straight up / down */
            for (int i = 0; i < 3; i++) { ax[1][i] = y2[i]; ax[2][i] = z2[i]; }
    }
    /* re-orthonormalise (z kept, then x, then y) with the original handedness */
    {
        fc_norm(ax[2]);
        double d = ax[0][0] * ax[2][0] + ax[0][1] * ax[2][1] + ax[0][2] * ax[2][2];
        for (int i = 0; i < 3; i++) ax[0][i] -= d * ax[2][i];
        fc_norm(ax[0]);
        d = ax[1][0] * ax[2][0] + ax[1][1] * ax[2][1] + ax[1][2] * ax[2][2];
        const double e = ax[1][0] * ax[0][0] + ax[1][1] * ax[0][1] + ax[1][2] * ax[0][2];
        for (int i = 0; i < 3; i++) ax[1][i] -= d * ax[2][i] + e * ax[0][i];
        fc_norm(ax[1]);
    }
    /* the camera looks down +axis (the projection at frustum+0x140 has w = view z) */
    for (int i = 0; i < 3; i++) g_fc.p[i] += ax[0][i] * g_fc.mv[0] + ax[1][i] * g_fc.mv[1] + ax[2][i] * g_fc.mv[2];
    g_fc.mv[0] = g_fc.mv[1] = g_fc.mv[2] = g_fc.dyaw = g_fc.dpitch = 0.0;
    const double x[3] = { ax[0][0], ax[0][1], ax[0][2] }, y[3] = { ax[1][0], ax[1][1], ax[1][2] }, z[3] = { ax[2][0], ax[2][1], ax[2][2] };
    const float out[16] = { (float)x[0], (float)x[1], (float)x[2], 0.0f, (float)y[0], (float)y[1], (float)y[2], 0.0f,
                            (float)z[0], (float)z[1], (float)z[2], 0.0f, (float)g_fc.p[0], (float)g_fc.p[1], (float)g_fc.p[2], 1.0f };
    for (int i = 0; i < 16; i++) vm_write32(m + 4u * (uint32_t)i, f2u(out[i]));
}
/* R3_DECALS=<2..8> (opt-in remaster): longer-lasting bullet holes / scorch marks. The level start creates the decal
 * pool with 512 decals and a 1 MB decal geometry heap (func_006F6xxx: li r6,0x200; lis r7,0x10; bl func_00718C1C,
 * r4 = the level allocator {base, end, cur, reserve}); the oldest decal is reused when it is full, so marks vanish
 * after a few hundred shots. This multiplies both (the handle keeps a 12-bit index: at most 4096), only when the
 * allocator has room for the extra memory plus a 2 MB margin; otherwise the original sizes are kept. */
extern "C" void r3_decal_pool(ppu_context* ctx, uint64_t* count, uint64_t* bytes)
{
    static int k = -1;
    if (k < 0) { const char* e = getenv("R3_DECALS"); k = e && *e ? atoi(e) : 1; if (k < 1) k = 1; if (k > 8) k = 8; }
    if (k <= 1) return;
    const uint32_t n = (uint32_t)*count, b = (uint32_t)*bytes;
    if (n == 0 || n > 4096 || b == 0) return;
    uint32_t n2 = n * (uint32_t)k; if (n2 > 4096) n2 = 4096;
    const uint32_t b2 = (uint32_t)((uint64_t)b * n2 / n);
    const uint32_t al = (uint32_t)ctx->gpr[4];
    const uint32_t end = vm_read32(al + 4), cur = vm_read32(al + 8), res = vm_read32(al + 0xC);
    const int64_t room = (int64_t)end - (int64_t)res - (int64_t)cur;
    const int64_t need = (int64_t)(n2 - n) * 0x100 + (int64_t)(b2 - b) + 0x200000;
    static int said = 0;
    if (room < need) {
        if (said++ < 4) fprintf(stderr, "[decals] kept %u decals: level memory has %lld KB free, %lld KB needed\n", n, (long long)(room >> 10), (long long)(need >> 10));
        return;
    }
    *count = n2; *bytes = b2;
    if (said++ < 4) fprintf(stderr, "[decals] pool %u -> %u decals, heap %u -> %u KB (level memory free %lld KB)\n", n, n2, b >> 10, b2 >> 10, (long long)(room >> 10));
}

/* R3_DECALS also slows decal ageing by the same factor (marks fade N times later). func_00720280 (decal update) reads
 * the ticks since its last update from obj+0x1E, adds them to each decal's age (+0x20) and fades / frees the decal once
 * the age passes its lifetime (+0x28 << 12). The ticks are divided by N here; the remainder is carried per object so
 * no time is lost, and a purged decal (age set to its lifetime) still goes on the next non-zero tick. */
extern "C" uint64_t r3_decal_age(uint32_t obj, uint64_t delta)
{
    static int k = -1;
    if (k < 0) { const char* e = getenv("R3_DECALS"); k = e && *e ? atoi(e) : 1; if (k < 1) k = 1; if (k > 8) k = 8; }
    if (k <= 1) return delta;
    static uint32_t key[8]; static uint32_t rem[8];
    int i = 0;
    while (i < 8 && key[i] && key[i] != obj) i++;
    if (i == 8) i = (int)(obj >> 7) & 7;
    if (key[i] != obj) { key[i] = obj; rem[i] = 0; }
    const uint32_t t = (uint32_t)(delta & 0xFFFF) + rem[i];
    rem[i] = t % (uint32_t)k;
    return t / (uint32_t)k;
}

/* R3 custom difficulty. func_001B78B8 returns the active per-difficulty multiplier table, *(0x0106E240) +
 * index * 0x4BC (0 Easy/Casual, 1 Medium/Normal, 2 Hard, 3 Brutal/Superhuman, 4 Superhuman co-op), built from
 * configs/difficulty.csv. The table is 303 floats; field roles were matched against the CSV by their five values:
 *   enemy damage rows ("Damage", "Melee Damage", "Rock Damage", ...): Easy < 1 and Brutal >= 1.25 (no other row
 *   has that shape; Hulk health is 1,1,1,2,2.5 and so is excluded by Easy = 1),
 *   +0x4AC Global "Health drop frequency" (1.5 1.2 1 0.8 0.8), +0x4B0 Global "Ammo Pickup" (1.5 1.2 1 1 1).
 * Opt-in: R3_DIFF_DAMAGE / R3_DIFF_HEALTHDROPS / R3_DIFF_AMMO multiply those fields of all five tables in place
 * (once; the pristine values are kept and re-applied if the game reloads the tables). R3_DIFF_DUMP=1 writes the
 * five tables to logs\diffdump.txt. */
static float r3_diff_env(const char* n)
{
    const char* e = getenv(n);
    if (!e || !*e) return 1.0f;
    const float v = (float)atof(e);
    return (v >= 0.0f && v <= 10.0f) ? v : 1.0f;
}
static float r3_diff_f(uint32_t ea) { const uint32_t u = vm_read32(ea); float v; memcpy(&v, &u, 4); return v; }
static void r3_diff_w(uint32_t ea, float v) { uint32_t u; memcpy(&u, &v, 4); vm_write32(ea, u); }

extern "C" uint64_t r3_diff_table(uint64_t r3)
{
    enum { N = 0x4BC / 4, L = 5 };
    static int mode = -1;
    static float k_dmg = 1, k_hp = 1, k_ammo = 1;
    static bool dump = false;
    static uint32_t s_base = 0;
    static float pristine[L][N];
    static int sentinel = -1;
    if (mode < 0) {
        const char* d = getenv("R3_DIFF_DUMP"); dump = d && *d == '1';
        k_dmg = r3_diff_env("R3_DIFF_DAMAGE"); k_hp = r3_diff_env("R3_DIFF_HEALTHDROPS"); k_ammo = r3_diff_env("R3_DIFF_AMMO");
        mode = (k_dmg != 1.0f || k_hp != 1.0f || k_ammo != 1.0f) ? 1 : 0;
        if (mode) fprintf(stderr, "[diff] custom difficulty: enemy damage x%g, health drops x%g, ammo pickups x%g\n", k_dmg, k_hp, k_ammo);
        if (!mode && !dump) mode = 2;
    }
    if (mode == 2) return r3;
    const uint32_t base = vm_read32(0x0106E240u);
    if (!base) return r3;
    if (dump) {
        dump = false;
        if (FILE* f = fopen("logs\\diffdump.txt", "w")) {
            for (uint32_t o = 0; o < N; o++) {
                fprintf(f, "%03X", o * 4);
                for (uint32_t l = 0; l < L; l++) fprintf(f, " %g", r3_diff_f(base + l * 0x4BC + o * 4));
                fprintf(f, "\n");
            }
            fclose(f);
            fprintf(stderr, "[diff] tables dumped (base 0x%08X, current 0x%08X)\n", base, (uint32_t)r3);
        }
        if (!mode) { mode = 2; return r3; }
    }
    /* (re)apply when the tables are new: other base, or the sentinel field no longer holds the scaled value */
    const bool fresh = base != s_base ||
        (sentinel >= 0 && r3_diff_f(base + sentinel * 4) != pristine[0][sentinel] * k_dmg);
    if (fresh) {
        for (uint32_t l = 0; l < L; l++)
            for (uint32_t o = 0; o < N; o++) pristine[l][o] = r3_diff_f(base + l * 0x4BC + o * 4);
        int nd = 0; sentinel = -1;
        for (uint32_t o = 0; o < N; o++) {
            float k = 1.0f;
            if (pristine[0][o] < 1.0f && pristine[3][o] >= 1.25f && o * 4 < 0x4AC) { k = k_dmg; nd++; if (sentinel < 0) sentinel = (int)o; }
            else if (o * 4 == 0x4AC) k = k_hp;
            else if (o * 4 == 0x4B0) k = k_ammo;
            if (k != 1.0f)
                for (uint32_t l = 0; l < L; l++) r3_diff_w(base + l * 0x4BC + o * 4, pristine[l][o] * k);
        }
        if (k_dmg == 1.0f || k_dmg == 0.0f) sentinel = -1;   /* unscaled field: only a new base re-applies */
        s_base = base;
        fprintf(stderr, "[diff] applied to tables at 0x%08X: %d enemy damage fields\n", base, nd);
    }
    return r3;
}