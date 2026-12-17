// Resistance 3 -- PC port launcher.
//
// One window: a sidebar (Display / Graphics / Upscaling & Frame Gen / Performance /
// Controls / Audio / Interface & Notifications / Advanced / Trophies / Saves & tools /
// About + Play) and a page of settings drawn by hand with GDI+ (no stock controls, so it looks the
// same everywhere and scales with the Windows DPI setting).
//
// Everything is saved the moment it changes:
//   settings.ini  -- the launcher's own choices
//   settings.bat  -- the same choices as `set` lines; run.bat calls it
//   controls.txt  -- keyboard & mouse bindings, read by the game at start
// so run.bat keeps working with or without the launcher.
//
// Build (build.bat does this):
//   clang-cl /nologo /O2 /EHsc project\launcher.cpp /Fe:Launcher.exe /link /SUBSYSTEM:WINDOWS
//            user32.lib gdi32.lib shell32.lib gdiplus.lib dwmapi.lib

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <dxgi.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <string>
#include <vector>
#include <functional>

#include "port_ini_migrate.h"
#include "port_gamefiles.h"
#include "r2_autoconfig.h"
#include "r3_trophy_data.h"
#include <shlobj.h>
#include <shlwapi.h>
#pragma comment(lib, "shlwapi.lib")
#include <tlhelp32.h>
#include <intrin.h>
#include <immintrin.h>
#include <mmdeviceapi.h>
#include <audioclient.h>

#ifdef _MSC_VER
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#endif

using namespace Gdiplus;

// ===========================================================================
// Settings (settings.ini / settings.bat)
// ===========================================================================
struct Choice { const char* label; const char* value; };
// Where a data-driven option (add_option) is listed. The built-in settings are placed by layout() itself.
enum Section { SEC_NONE, SEC_GAME_QUALITY, SEC_RENDER_QUALITY, SEC_PC, SEC_INPUT, SEC_X_DISPLAY, SEC_X_FX, SEC_X_PAD, SEC_SHADERS };
struct Setting {
    const char* key;      // settings.ini key
    const char* title;
    const char* help;     // shown in the help strip while hovered
    std::vector<Choice> choices;
    int def;
    int sel = 0;
    // data-driven options only (add_option): settings.bat writes `set "env=value"` (nothing for ""),
    const char* env = nullptr;
    int section = SEC_NONE;
    const char* only_renderer = nullptr;      // greyed out unless this renderer is selected ("rpcs3" / "vulkan" / "rpcs3|d3d12")
    const char* tier_val[4] = {};            // recommended value for the Low/Medium/High/Ultra tier (nullptr = def)
    // not on any page (testing / diagnostic / experimental rows, launcher_cats.inc cat_mark_hidden): settings.ini
    // values are ignored, the default is written, and log / diagnostic switches write nothing to settings.bat
    bool hidden = false;
};

enum { S_DISPLAY, S_WINDOW, S_FPS, S_VSYNC, S_RES, S_FSR, S_UPSCALE, S_ANISO, S_FILTER, S_SHARPEN, S_RENDERER, S_CPU,
       S_SHADER, S_COUNT };

// Environment switches that only log, trace, profile, validate or dump: a hidden option with one of these names
// never reaches settings.bat, whatever its default or an old settings.ini says.
static bool env_is_debug(const char* env)
{
    static const char* const pat[] = { "DIAG", "_LOG", "LOG_", "PROF", "STATS", "TRACE", "DEBUG", "DUMP", "VERIFY",
                                       "VALIDATE", "_CHECK", "BENCH", "FRAMETIME", "HITCH", "_AB", "GPU_TIME",
                                       "PGO", "RECORD", "FIFODIFF", "FIFO_DIFF", "CENSUS", "CAPTURE", "GPU_PASS",
                                       "OFFCPU", "FT_EXCLUDE" };
    for (const char* p : pat) if (strstr(env, p)) return true;
    return false;
}
static std::vector<Setting> g_set = {
    { "display", "Display mode",
      "Borderless fills the screen and switches with Alt+Tab instantly. Exclusive fullscreen has the "
      "lowest latency. Windowed uses the window size below.",
      { {"Borderless fullscreen", "borderless"}, {"Exclusive fullscreen", "exclusive"}, {"Windowed", "windowed"} }, 0 },
    { "window", "Window size",
      "Size of the game window in Windowed mode.",
      { {"1280 x 720", "1280x720"}, {"1600 x 900", "1600x900"}, {"1920 x 1080", "1920x1080"},
        {"2560 x 1440", "2560x1440"}, {"3840 x 2160", "3840x2160"}, {"5120 x 2160 (ultrawide)", "5120x2160"} }, 2 },
    { "fps", "Frame rate",
      "60 fps is recommended. 30 fps is the PS3 original; 40 or 45 suit handhelds and 90/120 Hz "
      "screens. Above 75 fps the game can miss stick movement.",
      { {"30 fps  (PS3 original)", "30"}, {"40 fps  (Steam Deck / 120 Hz screens)", "40"}, {"45 fps  (90 Hz screens)", "45"},
        {"60 fps  (recommended)", "60"}, {"72 fps  (144 Hz screens)", "72"}, {"90 fps  (may break movement)", "90"},
        {"120 fps  (may break movement)", "120"}, {"144 fps  (may break movement)", "144"}, {"165 fps  (may break movement)", "165"},
        {"240 fps  (may break movement)", "240"}, {"Match display refresh  (above 75: may break movement)", "refresh"},
        {"Just under refresh  (G-Sync / FreeSync; above 75: may break movement)", "vrr"},
        {"Uncapped  (may break movement)", "0"} }, 3 },
    { "vsync", "VSync",
      "Removes screen tearing. Use Off with a G-Sync or FreeSync monitor for the lowest input lag; "
      "Auto suits other screens.",
      { {"Off", "0"}, {"On", "1"}, {"Adaptive", "adaptive"}, {"Auto", "auto"} }, 0 },
    { "res", "Render resolution",
      "The resolution the game draws at. Higher is sharper but costs GPU time. With DLSS or FSR "
      "upscaling, keep it at your screen's resolution.",
      { {"1280 x 720  (PS3 original)", "1"}, {"1920 x 1080  (3D 1440 x 1056)", "1.5"}, {"2560 x 1440  (3D 1920 x 1408)", "2"},
        {"3200 x 1800  (3D 2400 x 1760)", "2.5"}, {"3840 x 2160  (3D 2880 x 2112)", "3"}, {"Match screen  (auto)", "auto"} }, 4 },
    { "fsr", "Anti-aliasing",
      "Smooths jagged edges. NVIDIA DLSS is best on GeForce RTX cards; AMD FSR 3.1 works on any GPU.",
      { {"Off  (PS3 original)", "0"}, {"AMD FSR 3.1", "1"}, {"NVIDIA DLSS", "2"},
        {"Intel XeSS  (experimental)", "4"} }, 2 },
    { "upscale", "Upscaling",
      "Draws the scene at a lower resolution and upscales it, which is much faster. Native (DLAA) gives "
      "the best quality.",
      { {"Native  (DLAA)", "1"}, {"Quality  (67%)", "0.667"}, {"Balanced  (58%)", "0.58"},
        {"Performance  (50%)", "0.5"} }, 3 },
    { "aniso", "Texture filtering",
      "Keeps floors and walls sharp at an angle. 16x is recommended on modern GPUs.",
      { {"Trilinear  (PS3 original)", "0"}, {"Anisotropic 2x", "2"}, {"Anisotropic 4x", "4"},
        {"Anisotropic 8x", "8"}, {"Anisotropic 16x", "16"} }, 0 },
    { "filter", "Scaling",
      "How the picture is resized to fit your screen. Smooth suits most people.",
      { {"Smooth", "linear"}, {"Sharp pixels", "point"}, {"AMD FSR 1", "fsr"} }, 0 },
    { "sharpen", "Sharpening",
      "Adds sharpness to counter the softness of upscaling and anti-aliasing.",
      { {"Off", "0"}, {"Low", "0.25"}, {"Medium", "0.5"}, {"High", "0.8"} }, 1 },
    { "renderer", "Renderer",
      "Compatible is the renderer to use. Direct3D 12 is not working yet.",
      // The native Vulkan renderer is hidden (code kept): register_options() adds it back only with
      // R3_RENDERER_FORCE_NATIVE=1; a saved "vulkan" / "native" loads as Compatible (main.cpp r3_renderer_migrate).
      // Direct3D 12 (experimental) is offered independently of that hide (main.cpp rsx_d3e_wanted).
      { {"Compatible  (RPCS3)", "rpcs3"}, {"Direct3D 12  (not working yet - testing only)", "d3d12"} }, 0 },
    { "cpu", "CPU profile",
      "How the game uses your processor. Auto is recommended.",
      { {"Auto", "auto"}, {"Low  (4 cores)", "low"}, {"Mid  (6 cores)", "mid"}, {"High  (8+ cores)", "high"} }, 0 },
    { "shaders", "Shader compilation",
      "Synchronous (recommended) may hitch briefly the first time an effect appears. Asynchronous "
      "avoids the hitch, but objects can be missing for a moment.",
      { {"Synchronous", "sync"}, {"Asynchronous", "async"}, {"Asynchronous + interpreter  (experimental)", "interp"} }, 0 },
};

// ---------------------------------------------------------------------------
// Data-driven options: one call per environment switch, shown on the page launcher_cats.inc puts them on
// and written to settings.bat as `set "ENV=value"` (a "" value writes nothing: the game's default).
// tiers: the recommended value for Low / Medium / High / Ultra PCs (nullptr = the default choice).
//
//   add_option(SEC_GAME_QUALITY, "lod", "Level of detail", "Help text.", "R2_LOD",
//              { {"Original", ""}, {"High", "1"}, {"Ultra", "2"} }, 0, { "", "", "1", "2" });
//   add_option(SEC_RENDER_QUALITY, "shadowres", "Shadow resolution", "...", "RSX_SHADOW_SCALE",
//              { {"Original", ""}, {"2x", "2"} }, 0, {}, "rpcs3");
// ---------------------------------------------------------------------------
[[maybe_unused]] static void add_option(int section, const char* key, const char* title, const char* help, const char* env,
                       std::vector<Choice> choices, int def, std::vector<const char*> tiers = {},
                       const char* only_renderer = nullptr)
{
    Setting s{ key, title, help, std::move(choices), def };
    s.env = env; s.section = section; s.only_renderer = only_renderer;
    for (size_t i = 0; i < tiers.size() && i < 4; i++) s.tier_val[i] = tiers[i];
    g_set.push_back(std::move(s));
}
static void register_options()
{
    if (const char* fn = getenv("R3_RENDERER_FORCE_NATIVE"); fn && *fn == '1')   // developer override (hidden renderer)
        g_set[S_RENDERER].choices.push_back({ "Native Vulkan  (developer)", "vulkan" });
    // GRAPHICS QUALITY (game-side quality patches: LOD, shadows, FOV, post effects) and
    // RENDERER QUALITY (renderer switches) are added here as they land.
    add_option(SEC_GAME_QUALITY, "fov", "Field of view",
               "Widens the camera view. Your arms and weapon keep the original view.",
               "R2_PATCH_FOV_VALUE", { {"Original", ""}, {"+10%", "1.1"}, {"+20%", "1.2"}, {"+30%", "1.3"},
                                       {"+40%", "1.4"}, {"+50%", "1.5"}, {"+60%", "1.6"},
                                       {"Wider  (old setting, 0.85)", "0.85"}, {"Widest  (old setting, 0.7)", "0.7"} }, 0);
    add_option(SEC_GAME_QUALITY, "aspect", "Ultrawide / aspect ratio  (experimental)",
               "Widens the 3D view on ultrawide screens instead of showing black bars. Fit window matches "
               "your window's shape.",
               "R3_ULTRAWIDE", { {"16:9  (PS3 original)", ""}, {"Fit window", "auto"}, {"21:9", "21:9"}, {"32:9", "32:9"} }, 0);
    // VKR2Upscaler.cpp (patch) r2aa_run: PORT_MBLUR, remaster motion blur from the upscaler's motion vectors
    add_option(SEC_RENDER_QUALITY, "mblur", "Motion blur (remaster)",
               "Blurs moving parts of the picture. Needs DLSS, DLAA, FSR 3.1 or XeSS anti-aliasing. Off is "
               "the PS3 look.",
               "PORT_MBLUR", { {"Off  (PS3 original)", ""}, {"Low  (25%)", "25"}, {"Medium  (50%)", "50"},
                               {"High  (75%)", "75"}, {"Full  (100%)", "100"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "hudfix", "Ultrawide HUD",
               "On ultrawide screens, keeps the HUD and menus in a centred 16:9 area instead of stretching "
               "them.",
               "RSX_HUD_FIX", { {"Stretched", ""}, {"Centred 16:9  (experimental)", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_GAME_QUALITY, "lodscale", "Level of detail distance",
               "Keeps detailed models visible further away. Costs CPU and GPU time.",
               "R3_LOD_SCALE", { {"Original", ""}, {"1.5x", "1.5"}, {"2x", "2"}, {"3x", "3"} }, 0);
    add_option(SEC_GAME_QUALITY, "noloadshed", "Reduce detail under load",
               "Off keeps full detail every frame. Game lowers detail when it thinks it is slow, which can "
               "cause pop-in. Recommended: Off.",
               "R3_NO_LOADSHED", { {"Off  (full detail)", ""}, {"Game  (PS3 behaviour)", "0"} }, 0);
    add_option(SEC_RENDER_QUALITY, "shadowscale", "Shadow resolution",
               "Draws shadows at a higher resolution for sharper, steadier edges. Costs GPU time and video "
               "memory.",
               "RSX_SHADOW_SCALE", { {"Original", ""}, {"2x", "2"}, {"4x", "4"} }, 0, {}, "rpcs3");
    // VKPresent.cpp (patch) VKGSRender::r3_dynres_tick: render scale follows the GPU load against the Frame rate setting
    add_option(SEC_RENDER_QUALITY, "dynres", "Dynamic resolution  (experimental)",
               "Lowers the render resolution in heavy scenes to hold your Frame rate setting, and raises it "
               "again when the GPU has room. Each change causes a short hitch.",
               "RSX_DYN_RES", { {"Off", ""}, {"On", "2"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "dynresfloor", "Dynamic resolution: lowest",
               "How far Dynamic resolution may go below your Render resolution.",
               "RSX_DYN_RES_FLOOR", { {"50%", "0.5"}, {"67%", "0.67"}, {"75%", "0.75"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "fxfullres", "Effects resolution",
               "Draws smoke, particles and glow at full resolution instead of half or quarter. Sharper "
               "effects, costs GPU time.",
               "RSX_FX_FULLRES", { {"Original", ""}, {"Full", "1"}, {"Full (all)", "2"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "ssao", "Ambient occlusion",
               "Soft shadows in corners and creases. Game is the original look; the other modes are "
               "experimental. Costs GPU time.",
               "R3_AO_MODE", { {"Game  (the game's own)", ""}, {"Port SSAO  (extra, experimental)", "1"},
                                 {"CACAO  (experimental)", "cacao"}, {"Off  (no AO)", "off"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "aoquality", "Ambient occlusion quality",
               "Quality of the CACAO ambient occlusion. Higher is smoother but costs more GPU time.",
               "R3_AO_QUALITY", { {"Medium", ""}, {"Low", "low"}, {"High", "high"} }, 0, {}, "rpcs3");
    // FragmentProgramDecompiler.cpp (patch): RSX_WATER_SSR, see VKR2Gfx.h water_ssr_level
    add_option(SEC_RENDER_QUALITY, "waterssr", "Water reflections (SSR)",
               "Adds real reflections of the scene on water. High reflects further away. Costs GPU time only "
               "where there is water.",
               "RSX_WATER_SSR", { {"Off  (PS3 original)", ""}, {"Low", "low"}, {"High", "high"} }, 0, {}, "rpcs3");
    // VKFragmentProgram.cpp / RSXFragmentTextureOps.glsl (patch): RSX_SHADOW_PCF, see VKR2Gfx.h shadow_pcf_level
    add_option(SEC_RENDER_QUALITY, "shadowpcf", "Soft shadows",
               "Smooths the blocky edges of shadows. High is softer. Costs a little GPU time.",
               "RSX_SHADOW_PCF", { {"Off  (PS3 original)", ""}, {"Low", "low"}, {"High", "high"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "texpack", "Texture pack",
               "Loads replacement textures from the mods\\textures folder.",
               "RSX_TEXPACK", { {"Off", ""}, {"On  (mods\\textures)", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "texdump", "Dump textures",
               "Writes every texture the game uploads to texdump\\ (DDS / PNG) for making a texture pack. Slow; "
               "leave off for play.",
               "RSX_TEXDUMP", { {"Off", ""}, {"On", "1"}, {"Menus / HUD only  (for HD UI pack)", "ui"},
                               {"Hashes only  (fast, for textures_hd)", "hashes"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "texhd", "HD texture pack (textures_hd)",
               "Loads HD replacement textures from the textures_hd folder. Textures switch to HD a moment "
               "after they appear. Off is the PS3 look.",
               "RSX_TEXTURES_HD", { {"Off  (PS3 original)", ""}, {"On  (textures_hd)", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "decals", "Longer-lasting bullet holes",
               "Bullet holes and scorch marks stay longer and more of them are kept (the PS3 keeps 512 for about 80 seconds). "
               "Off is the PS3 look.",
               "R3_DECALS", { {"Off  (PS3 original)", ""}, {"x2", "2"}, {"x4  (about 5 minutes)", "4"}, {"x8", "8"} }, 0);
    add_option(SEC_RENDER_QUALITY, "hdui", "HD UI pack",
               "Uses the HD menu and HUD textures made with Saves & tools > Create HD UI pack.",
               "RSX_HD_UI", { {"Off", ""}, {"On  (mods\\hd_ui)", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "objmv", "Object motion vectors",
               "Gives moving characters their own motion data for DLSS and FSR: less ghosting, small GPU "
               "cost.",
               "RSX_DLSS_OBJMV", { {"Off", "0"}, {"On", "1"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp RSX_FSR_FX_REACTIVE: effect-draw coverage as FSR 3.1's reactive mask (remaster, opt-in)
    add_option(SEC_RENDER_QUALITY, "fsr_fxreactive", "FSR: steadier smoke and sparks (reactive mask)",
               "FSR only: reduces smearing on smoke, fire and sparks.",
               "RSX_FSR_FX_REACTIVE", { {"Off", ""}, {"On", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_RENDER_QUALITY, "dlsspreset", "DLSS preset",
               "Which DLSS model to use. Auto picks the best one for your GPU. K is sharpest; E and F are "
               "fastest on RTX 20 and 30 cards.",
               "RSX_DLSS_PRESET", { {"Auto", ""}, {"NVIDIA default", "0"}, {"E  (CNN)", "5"}, {"F  (CNN)", "6"},
               {"J  (transformer)", "10"}, {"K  (transformer)", "11"}, {"L  (transformer 2, Ultra Perf.)", "12"},
               {"M  (transformer 2, Perf.)", "13"} }, 0);
    // SHADER CACHE (Performance page): VKGSRender.cpp preload_shaders. Not part of the recommendation.
    add_option(SEC_SHADERS, "precompile", "Compile shaders before playing",
               "Builds the shaders you have already seen before play starts, so they never stutter. Turn off "
               "only if your GPU driver crashes while compiling.",
               "PORT_SHADER_PRELOAD", { {"On", "1"}, {"Off", "0"} }, 0, {}, "rpcs3");
    add_option(SEC_SHADERS, "shaderthreads", "Shader compile threads",
               "How many CPU threads compile shaders at start-up. Auto is best for most PCs.",
               "R2_PRELOAD_BOOT_THREADS", { {"Auto  (all cores but one)", ""}, {"2", "2"}, {"4", "4"}, {"6", "6"}, {"8", "8"},
                                            {"12", "12"}, {"16", "16"} }, 0, {}, "rpcs3");
    // r2rsx_bridge.cpp apply_shader_defaults: RPCS3 "Async with Shader Interpreter"
    add_option(SEC_SHADERS, "shaderinterp", "Shader interpreter while compiling",
               "Draws objects whose shaders are still compiling with a slower method so nothing goes "
               "invisible. Rarely needed; Off is recommended.",
               "R2_SHADER_INTERP", { {"Off", ""}, {"On", "1"} }, 0, {}, "rpcs3");
    // r2rsx_bridge.cpp: g_cfg.video.texture_lod_bias, added to every texture's own bias (on top of the upscaler's)
    add_option(SEC_RENDER_QUALITY, "lodbias", "Texture detail (LOD bias)",
               "Makes distant textures sharper or softer. Sharper settings can shimmer in motion.",
               "R2_LOD_BIAS", { {"As the game", ""}, {"-0.5  (sharper)", "-0.5"}, {"-1  (sharpest)", "-1"},
                                {"+0.5  (softer)", "0.5"} }, 0, {}, "rpcs3");
}

// PC-port behaviour (Display / Audio / Interface / Advanced pages, see launcher_cats.inc). Kept apart from register_options() (graphics).
static BOOL CALLBACK pc_mon_enum(HMONITOR m, HDC, LPRECT, LPARAM lp)
{
    auto* out = (std::vector<Choice>*)lp;
    MONITORINFOEXA mi; mi.cbSize = sizeof mi;
    char label[96];
    const int n = (int)out->size();               // 1-based: choice 0 is "Primary"
    if (GetMonitorInfoA(m, &mi))
        snprintf(label, sizeof label, "Monitor %d  (%ldx%ld%s)", n, mi.rcMonitor.right - mi.rcMonitor.left,
                 mi.rcMonitor.bottom - mi.rcMonitor.top, (mi.dwFlags & MONITORINFOF_PRIMARY) ? ", primary" : "");
    else snprintf(label, sizeof label, "Monitor %d", n);
    char num[8]; snprintf(num, sizeof num, "%d", n);
    out->push_back({ _strdup(label), _strdup(num) });
    return TRUE;
}
// Channels of the default playback device's shared-mode mix format (0 = unknown), so the speaker layout
// default follows the real output: Stereo on headphones / stereo speakers instead of always 5.1 (R2 #12).
static int default_speaker_channels()
{
    const HRESULT ci = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int ch = 0;
    IMMDeviceEnumerator* en = NULL;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), NULL, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&en)) && en) {
        IMMDevice* dev = NULL;
        if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) && dev) {
            IAudioClient* ac = NULL;
            if (SUCCEEDED(dev->Activate(__uuidof(IAudioClient), CLSCTX_ALL, NULL, (void**)&ac)) && ac) {
                WAVEFORMATEX* wf = NULL;
                if (SUCCEEDED(ac->GetMixFormat(&wf)) && wf) { ch = wf->nChannels; CoTaskMemFree(wf); }
                ac->Release();
            }
            dev->Release();
        }
        en->Release();
    }
    if (SUCCEEDED(ci)) CoUninitialize();
    return ch;
}
static void register_pc_options()
{
    std::vector<Choice> mons = { {"Primary monitor", ""} };
    EnumDisplayMonitors(NULL, NULL, pc_mon_enum, (LPARAM)&mons);
    add_option(SEC_PC, "monitor", "Monitor",
               "Which screen the game opens on.",
               "RSX_MONITOR", std::move(mons), 0);
    add_option(SEC_PC, "winremember", "Remember window position",
               "In Windowed mode, the game opens where you last left its window.",
               "RSX_WINDOW_REMEMBER", { {"On", ""}, {"Off  (always centred)", "0"} }, 0);
    add_option(SEC_PC, "background", "When the game is in the background",
               "What happens when you Alt+Tab away: pause and mute, mute only, or keep running.",
               "R2_BACKGROUND", { {"Pause and mute", ""}, {"Mute only", "mute"}, {"Keep running", "run"} }, 0);
    // stubs.cpp port_speakers / cellAudio.c audio_buffer_ms (switches that had no launcher option before)
    // default (= the recommended choice) follows the default playback device: stereo -> Stereo, 8+ ch -> 7.1
    const int spk_ch = default_speaker_channels();
    add_option(SEC_PC, "speakers", "Speaker layout",
               "The speaker layout the game mixes for. Auto follows your audio device.",
               "PORT_SPEAKERS", { {"Auto", ""}, {"7.1 surround", "8"}, {"Stereo", "2"}, {"5.1 surround", "6"} },
               (spk_ch > 0 && spk_ch <= 2) ? 2 : 0);
    // cellAudio.c audio_backend_init (GitHub R1 #39): host output channels
    add_option(SEC_PC, "audio_channels", "Audio output",
               "How many channels are sent to Windows. Auto follows your device's speaker setup.",
               "PORT_AUDIO_CHANNELS", { {"Auto", ""}, {"Stereo", "2"}, {"5.1", "6"}, {"7.1", "8"} }, 0);
    add_option(SEC_PC, "audio_buffer", "Audio buffer",
               "How much sound is buffered ahead. Larger stops crackling on a busy CPU but adds a little "
               "delay.",
               "PORT_AUDIO_BUFFER_MS", { {"Auto", ""}, {"80 ms", "80"}, {"100 ms", "100"}, {"150 ms", "150"},
                                         {"200 ms", "200"} }, 0);
    add_option(SEC_PC, "spatial", "Headphone 3D audio",
               "Turns the surround mix into 3D sound on headphones. Needs Windows Sonic, Dolby Atmos or DTS "
               "Headphone:X turned on in Windows.",
               "PORT_SPATIAL_AUDIO", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "fullrange", "Full dynamic range",
               "Keeps loud and quiet sounds at their original distance, so explosions do not pump. Sound is "
               "quieter overall.",
               "PORT_AUDIO_FULL_RANGE", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "hfcut", "Soften high sounds",
               "Accessibility, off by default. Softens high sounds (hiss, whistles, glass, gunfire crack) for tinnitus or "
               "sensitive hearing: everything above the chosen pitch fades out gradually. Applies at the next start.", "PORT_AUDIO_HFCUT", { {"Off", ""}, {"Gentle (8 kHz)", "8000"}, {"Strong (5 kHz)", "5000"} }, 0);
    // cellAudio.c audio_mix_one_block (ps3emu/port_pc_extras.h pcx_audio_apply); also F9 > More PC Options
    add_option(SEC_PC, "volume", "Master volume",
               "Volume of all game sound. Also in game with F9.",
               "PORT_VOLUME", { {"100%", ""}, {"90%", "90"}, {"80%", "80"}, {"70%", "70"}, {"60%", "60"}, {"50%", "50"},
                                {"40%", "40"}, {"30%", "30"}, {"20%", "20"}, {"10%", "10"}, {"Muted", "0"} }, 0);
    add_option(SEC_PC, "audio_mono", "Mono audio",
               "Plays all sound in both ears. Helps with hearing in one ear or a single speaker.",
               "PORT_AUDIO_MONO", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "skipintro", "Skip intro movies",
               "Skips the logo and opening movies and goes straight to the title screen.",
               "SKIP_INTRO", { {"On", ""}, {"Off", "0"} }, 0);
    add_option(SEC_PC, "menufps", "Frame rate in menus",
               "Limits the frame rate in menus, loading screens and cutscenes to save power and heat.",
               "PORT_MENU_FPS", { {"Same as in game", ""}, {"60 fps", "60"}, {"30 fps", "30"} }, 0);
    add_option(SEC_PC, "padglyphs", "Controller button prompts",
               "Which button icons the game shows with a controller. Auto matches your controller.",
               "R2_PAD_GLYPHS", { {"Auto", ""}, {"Xbox", "xbox"}, {"PlayStation", "ps"}, {"Nintendo  (Switch)", "nintendo"},
                                 {"Keyboard keys", "keys"} }, 0);
    add_option(SEC_PC, "present", "Presentation mode",
               "How frames reach the screen. Default follows VSync; Immediate suits G-Sync / FreeSync "
               "monitors.",
               "R2_PRESENT", { {"Default  (follow VSync)", ""}, {"Immediate  (VRR / tearing)", "immediate"},
                               {"Mailbox  (no tearing, no VRR)", "mailbox"}, {"FIFO  (VSync)", "fifo"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "dsync", "Display sync",
               "Auto checks whether G-Sync / FreeSync works and, if not, paces frames evenly to avoid "
               "judder. Recommended: Auto.",
               "R3_DISPLAY_SYNC", { {"Auto", ""}, {"VRR  (G-Sync / FreeSync)", "vrr"}, {"Fixed refresh", "fixed"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "refreshswitch", "Refresh rate switch",
               "Exclusive fullscreen: switches your screen's refresh rate to one that matches the frame "
               "rate, for smoother motion. Not needed with G-Sync / FreeSync.",
               "PORT_REFRESH_SWITCH", { {"Off", ""}, {"On", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "overlay", "Performance overlay",
               "Shows frame rate and frame time in a corner of the game. F3 shows or hides it in game.",
               "R2_OVERLAY", { {"Off  (F3 shows it)", ""}, {"On at start", "1"}, {"Disabled  (F3 does nothing)", "0"} }, 0);
    add_option(SEC_PC, "ovgraph", "Frame-time graph",
               "Adds a frame-time graph under the performance overlay. Red bars are stutters.",
               "PORT_OVERLAY_GRAPH", { {"On", ""}, {"Off", "0"} }, 0);
    // port_osd.h posd_ui_scale: the PC menus (F9 / F10 / hold Esc), the overlay and notifications
    add_option(SEC_PC, "uiscale", "UI scale",
               "Size of the PC menus, overlay and notifications. Auto makes them larger on 1440p and 4K "
               "screens.",
               "PORT_UI_SCALE", { {"Auto", ""}, {"75%", "75"}, {"100%", "100"}, {"125%", "125"}, {"150%", "150"},
                                  {"175%", "175"}, {"200%", "200"} }, 0);
    // r3_cheats.cpp: optional single-player cheats (also F9 rows; never online or in a benchmark run)
    add_option(SEC_PC, "diff_dmg", "Enemy damage",
               "Custom difficulty: multiplies the damage enemies deal on every difficulty (on top of the difficulty "
               "you pick in the game). Off is the PS3 game.",
               "R3_DIFF_DAMAGE", { {"Off  (PS3 original)", ""}, {"x0.5", "0.5"}, {"x0.75", "0.75"}, {"x1.5", "1.5"}, {"x2", "2"}, {"x3", "3"} }, 0);
    add_option(SEC_PC, "diff_health", "Health pickups",
               "Custom difficulty: how often enemies drop health. Off is the PS3 game.",
               "R3_DIFF_HEALTHDROPS", { {"Off  (PS3 original)", ""}, {"x0.5", "0.5"}, {"x1.5", "1.5"}, {"x2", "2"} }, 0);
    add_option(SEC_PC, "diff_ammo", "Ammo pickups",
               "Custom difficulty: how much ammo pickups give. Off is the PS3 game.",
               "R3_DIFF_AMMO", { {"Off  (PS3 original)", ""}, {"x0.5", "0.5"}, {"x1.5", "1.5"}, {"x2", "2"} }, 0);
    add_option(SEC_PC, "cheat_god", "God mode",
               "Single-player cheat: enemies cannot hurt you. Trophies are off until the game restarts.",
               "PORT_CHEAT_GODMODE", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "cheat_ammo", "Infinite ammo",
               "Single-player cheat: your weapons never run out. Trophies are off until the game restarts.",
               "PORT_CHEAT_AMMO", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "cheat_grenades", "Infinite grenades",
               "Single-player cheat: you never run out of grenades. Trophies are off until the game "
               "restarts.",
               "PORT_CHEAT_GRENADES", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "cheat_keys", "Cheat hotkeys",
               "In game, Ctrl+F1 toggles God mode and Ctrl+F2 infinite ammo and grenades.",
               "PORT_CHEAT_KEYS", { {"Off", ""}, {"On", "1"} }, 0);
    // r3_cheats.cpp: the game's own unlocks answer "unlocked" (save not written; also an F9 row)
    add_option(SEC_PC, "unlock_all", "Unlock all chapters and extras",
               "Unlocks every chapter and all Extras store items. Trophies are off until the game restarts.",
               "PORT_CHEAT_UNLOCK", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "trophytoast", "Trophy notifications",
               "Shows a small notification when you earn a trophy. Trophies are always recorded.",
               "R2_TROPHY_TOAST", { {"On", ""}, {"Off", "0"} }, 0);
    add_option(SEC_PC, "trophystyle", "Trophy pop-up style",
               "PS3 shows a PS3-style trophy pop-up; Classic shows the port's older notification.",
               "PORT_TROPHY_STYLE", { {"PS3", ""}, {"Classic", "old"} }, 0);
    // r3_pcextra.cpp: the "Hold Space / A to skip" hint when a movie starts (skipping itself is "cutscene_skip")
    add_option(SEC_PC, "skiphint", "Show cutscene skip hint",
               "Shows a short \"Hold to skip\" hint when a movie starts.",
                              "PORT_SKIP_HINT", { {"Auto", ""}, {"On", "1"}, {"Off", "0"} }, 0);
    add_option(SEC_PC, "mods", "Mods folder",
               "Loads mods from the mods folder next to the game. See docs\\MODDING.md.",
               "R2_MODS", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "adtrig", "DualSense adaptive triggers",
               "DualSense only: adds trigger resistance when firing and aiming.",
               "PAD_ADAPTIVE_TRIGGERS", { {"Off", ""}, {"On", "1"} }, 0);
    // cellAvconfExt.c / r2rsx_bridge.cpp: the PS3 video-out gamma (out = in^g)
    add_option(SEC_PC, "gamma", "Brightness",
               "Makes the whole picture brighter or darker, on top of the game's own brightness.",
               "PS3_DISPLAY_GAMMA", { {"Game default", ""}, {"Brighter", "0.9"}, {"Brightest", "0.8"},
                                      {"Darker", "1.1"}, {"Darkest", "1.2"} }, 0);
    // cellSysutil.c sysutil_language: the PS3 system language the game reads
    add_option(SEC_PC, "language", "Game language",
               "The game's language. Auto follows Windows. Languages without voice-over use English speech "
               "with subtitles.",
               "PS3_LANG", { {"Auto  (Windows language)", ""}, {"English", "en"}, {"English (UK)", "en-gb"},
                             {"French", "fr"}, {"Spanish", "es"}, {"German", "de"}, {"Italian", "it"},
                             {"Portuguese (Brazil)", "pt-br"}, {"Portuguese", "pt"}, {"Dutch", "nl"},
                             {"Russian", "ru"}, {"Polish", "pl"}, {"Danish", "da"}, {"Finnish", "fi"},
                             {"Norwegian", "no"}, {"Swedish", "sv"}, {"Japanese", "ja"}, {"Korean", "ko"} }, 0);
}
// Advanced > TESTING pages (launcher_cats.inc): the switches of fixes that are new and not yet tested in game, and the
// diagnostic logs used to check them. On = the fix (the game's own default unless noted); Off = the behaviour before it.
// Logs are off by default.
static void register_test_options()
{
    // r2rsx_bridge.cpp apply_accuracy_defaults: RSX_ACC_BUFFERS (accuracy first, D:\Games\tmp\audit\ACCURACY_GFX.md)
    add_option(SEC_PC, "t_acc_buffers", "Accurate render-target memory  (RPCS3 accuracy)",
               "RPCS3's Read Color Buffers, Read Depth Buffer and Write Depth Buffer. On: a new render target starts "
               "from what the game left in memory (not a blank image) and picks up memory the game changed, and the "
               "game reads the real depth image back. Costs frame rate (more copies between graphics card and memory). "
               "Off: the old faster settings.",
               "RSX_ACC_BUFFERS", { {"On  (accurate, default)", ""}, {"Off  (old, faster)", "0"} }, 0, {}, "rpcs3");
    // RSXZCULL.cpp r3_occ_aa_samples: RSX_OCC_AA_SAMPLES
    add_option(SEC_PC, "t_occ_aa_samples", "Exact visibility counts without MSAA  (RPCS3 accuracy)",
               "The PS3 counts visibility tests in anti-aliasing samples (2 or 4 per pixel). With DLSS / FSR / XeSS "
               "(or MSAA off) the counts came out at half or a quarter of the PS3's, so light flares faded and small "
               "objects were hidden too early. On: counts in PS3 samples. Off: the old counts.",
               "RSX_OCC_AA_SAMPLES", { {"On  (accurate, default)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKDraw.cpp r3_lod_exact: RSX_LOD_EXACT
    add_option(SEC_PC, "t_lod_exact", "Exact texture detail levels  (RPCS3 accuracy)",
               "The PS3 sets a texture's detail-level bias in 1/256 steps. RPCS3's Vulkan renderer rounded it to "
               "half steps, and a texture without detail levels drawn smaller than its size always used its "
               "close-up filter. On: the PS3's bias steps and filters. Off: the old rounding.",
               "RSX_LOD_EXACT", { {"On  (accurate, default)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp prepare_rtts depth_rebound_unchanged: R3_LAZY_READBACK
    add_option(SEC_PC, "t_lazyrb", "Fewer depth readbacks  (accurate render-target memory)",
               "With accurate render-target memory the depth image is written back to memory for the game. When the game "
               "binds the same depth image again, the renderer started an early copy of it that was always thrown away "
               "right after, and that copy forced extra work on the graphics card. On: no early copy then; the game still "
               "gets the real depth image whenever it reads it. Off: the old behaviour.",
               "R3_LAZY_READBACK", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // ps3recomp/libs/input/pad_sdl3.c padx_steam_ignore_lift: PAD_STEAM_IGNORE
    add_option(SEC_PC, "t_padsteam", "PlayStation controllers when started from Steam  (issue #55)",
               "Steam tells the games it starts to hide every PlayStation and Nintendo controller, expecting its own "
               "virtual controller to stand in. When it does not (DSX / DS4Windows running, the controller hidden from "
               "Steam, Steam Input off), a DualSense or DSX's DualShock 4 mode gave no input and only an Xbox pad worked. "
               "On: such a controller is used unless Steam's virtual controller is there for it. Off: Steam's list as is.",
               "PAD_STEAM_IGNORE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // Emu/RSX/port_strict.h: RSX_STRICT
    add_option(SEC_PC, "t_acc_strict", "Strict rendering  (RPCS3 accuracy)",
               "The accuracy parts of RPCS3's Strict Rendering Mode: exact texture reads of render targets, no "
               "depth-test and copy shortcuts, exact sync signals. Anisotropic filtering keeps your setting. Costs some "
               "frame rate. Off: the old shortcuts.",
               "RSX_STRICT", { {"On  (accurate, default)", ""}, {"Off  (old, faster)", "0"} }, 0, {}, "rpcs3");
    // r2rsx_bridge.cpp apply_accuracy_defaults: RSX_SHADER_PRECISION
    add_option(SEC_PC, "t_acc_shaderprec", "Shader precision  (RPCS3 accuracy)",
               "RPCS3's Shader Precision. Ultra: full-precision dot products, as RPCS3's most accurate setting. "
               "High: the old setting. The first run after a change rebuilds the shaders.",
               "RSX_SHADER_PRECISION", { {"Ultra  (accurate, default)", ""}, {"High  (old)", "high"} }, 0, {}, "rpcs3");
    // texture_cache.h: R2_FBO_COMMIT_FLUSH
    add_option(SEC_PC, "t_acc_commitflush", "Read back render targets before reuse  (RPCS3 accuracy)",
               "On: when a new render target is placed over an older one, the older one is copied back to memory "
               "first, as in RPCS3. Off: the old shortcut that drops it (faster; anything that reads that memory "
               "before the new one is written sees older data).",
               "R2_FBO_COMMIT_FLUSH", { {"On  (accurate, default)", ""}, {"Off  (old, faster)", "0"} }, 0, {}, "rpcs3");
    // port_rbattr.h: RSX_ADS_RSX_LATE
    add_option(SEC_PC, "t_acc_adslate", "Current-frame small textures  (RPCS3 accuracy)",
               "On: a small texture made from a render target always shows this frame's image, as in RPCS3. Off: the "
               "old shortcut that uses last frame's copy every other frame to avoid waiting for the graphics card.",
               "RSX_ADS_RSX_LATE", { {"On  (accurate, default)", ""}, {"Off  (old, faster)", "1"} }, 0, {}, "rpcs3");
    // port_rbattr.h: RSX_AV_NEIGHBOUR_SKIP
    add_option(SEC_PC, "t_acc_avneighbour", "Write back render targets next to game data  (RPCS3 accuracy)",
               "On: when the game touches memory on the same page as a render target, the render target is written "
               "back first, as in RPCS3. Off: the old shortcut that skips it (faster, can show an older image).",
               "RSX_AV_NEIGHBOUR_SKIP", { {"On  (accurate, default)", ""}, {"Off  (old, faster)", "1"} }, 0, {}, "rpcs3");
    // port_avnb.h: RSX_AV_NEIGHBOUR_LAZY
    add_option(SEC_PC, "t_acc_avlazy", "Faster accurate aim readbacks",
               "With the row above on: when the game (its SPU jobs or the renderer's own vertex reads) only touches "
               "bytes next to a render target, it reads or writes them directly and the render target is not written "
               "back; it is still written back the moment anything touches its own bytes, so the game sees the same "
               "data as with the full write-back, or newer (as on PS3), never older (saves 3-15 ms readbacks on "
               "aiming frames). Off: write back on every such access.",
               "RSX_AV_NEIGHBOUR_LAZY", { {"On  (default)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");    // r2rsx_bridge.cpp: R2_ZCULL (unset = relaxed; strict-equivalent with R2_ZCULL_EXACTFAST)
    add_option(SEC_PC, "t_zcull_mode", "Background object visibility checks",
               "The game asks the graphics card which objects are hidden behind others and skips drawing those. Fast "
               "(default): with \"Visibility checks: exact without the slowdown\" on, the game sees the same answers in "
               "the same order as RPCS3's strict mode, without its waits. Exact: RPCS3's strict mode, the renderer waits "
               "for the graphics card at every frame (up to 6.4 ms a frame in Haven).",
               "R2_ZCULL", { {"Fast, exact order  (default)", ""}, {"Exact  (RPCS3 strict, slower)", "sync"} }, 0, {}, "rpcs3");
    // ps3recomp\third_party\rpcs3 GLSLCommon.h r3_skin_id (issue #43)
    add_option(SEC_PC, "t_skinid", "Rainbow neck fix  (owner buffer)",
               "Issue #43: the rainbow / orange / green patches on characters' necks and faces. On: each skinned "
               "character marks its own pixels, so its second (material) pass lands exactly on them. Off: the old "
               "depth test (the neck can show the rainbow again).",
               "RSX_EQ_SKIN_ID", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // GLSLCommon.h r3_skin_id_edge (issue #43, test run 1: thin rainbow lines along the neck's triangle edges)
    add_option(SEC_PC, "t_skinedge", "Rainbow neck: triangle-edge lines",
               "Issue #43: thin pink / yellow lines in a net pattern on a character's neck in close-ups, with the owner "
               "buffer fix on. On: pixels on the edge between two triangles of the same character are painted too. "
               "Off: the owner buffer as in the first test build (the lines can show).",
               "RSX_EQ_SKIN_ID_EDGE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp / rsx_cache.h R3_PRELOAD_SID_VARIANTS (pipelines of the #43 neck fix in the boot preload)
    add_option(SEC_PC, "t_sidpreload", "Haven freezes fix  (shader preload)",
               "The 0.3 - 5 second freezes when first entering Haven areas (town defense, boat, town center). The "
               "neck fix above draws characters and scenery with its own version of each graphics pipeline, built "
               "the first time it is needed, in the middle of play. On: the start-up shader preload also builds "
               "those versions (the first start after this update takes longer once). Off: the old behaviour.",
               "R3_PRELOAD_SID_VARIANTS", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // ProgramStateCache.h / VKPipelineCompiler.cpp R3_PIPE_KEY_NORM (one pipeline per draw state that renders the same)
    add_option(SEC_PC, "t_pipenorm", "Fewer shader freezes  (pipeline sharing)",
               "Short freezes the first time a scene, enemy or effect shows up. Many of the graphics pipelines built "
               "during play differ from an existing one only in settings the GPU ignores for that draw (for example "
               "blend factors with blending off, stencil values with the stencil test off). On: those draws share the "
               "existing pipeline instead of building another. Off: the old behaviour.",
               "R3_PIPE_KEY_NORM", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKPipelineCompiler.cpp R3_PIPE_CACHE_AUTOSAVE (driver pipeline cache saved during play)
    add_option(SEC_PC, "t_pipesave", "Keep shaders built during play",
               "The driver's shader cache was only saved after the start-up preload, never at exit, so shaders built "
               "while playing were built again from scratch at the next start. On: the cache is also saved in the "
               "background during play, after a batch of new shaders and when no shader was built for 20 s (at most "
               "every 5 minutes). Off: the old behaviour.",
               "R3_PIPE_CACHE_AUTOSAVE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Preload.cpp r2seed (port_r2seed.h): PORT_SHADER_RECORD, for scripts\make_shader_seed.ps1
    add_option(SEC_PC, "t_shaderrecord", "Record shaders built during play (for the shared list)",
               "For building the shared shader list. On: every graphics pipeline the game uses in play that a new "
               "player's start-up preload would not have is added once to shadercache\\recorded_pipelines.txt (shader "
               "hashes, render state and the level; no shader code), and logs\\run.log gets a one-line summary per "
               "level. Send that file to the developers, or merge it with scripts\\make_shader_seed.ps1. Off: nothing "
               "is recorded.",
               "PORT_SHADER_RECORD", { {"Off", ""}, {"On  (writes shadercache\\recorded_pipelines.txt)", "1"} }, 0, {}, "rpcs3");
    // VKPipelineCompiler.cpp / VKDraw.cpp R3_PIPE_DYN_STATE (VK_EXT_extended_dynamic_state)
    add_option(SEC_PC, "t_pipedyn", "Fewer shader freezes: dynamic state  (try)",
               "On: culling, depth test and stencil settings are set per draw instead of being part of each graphics "
               "pipeline, so about half the pipelines built during play are no longer needed. The first start with it "
               "On (and the first start after turning it Off again) takes longer on \"Compiling shaders\" once. "
               "Report any missing, see-through or flickering surfaces. Off: the normal setting.",
               "R3_PIPE_DYN_STATE", { {"Off  (normal)", ""}, {"On  (try)", "1"} }, 0, {}, "rpcs3");
    // rsx_cache.h / VKR2Preload.cpp R3_PIPE_RECENT (recent pipeline working set first)
    add_option(SEC_PC, "t_piperecent", "Faster start: recent shaders first  (try)",
               "\"Compiling shaders\" at start links every pipeline in the shader cache before the game starts, which "
               "takes minutes after a driver update or on AMD. On: the game remembers which pipelines were used most "
               "recently; only that many are linked before the game starts, the rest in the background while playing "
               "(something new may be missing for a moment, or freeze briefly, until it is ready). The first start "
               "with it On only records the list. Off: the normal setting.",
               "R3_PIPE_RECENT", { {"Off  (normal)", ""}, {"1000 most recent", "1000"}, {"2000 most recent", "2000"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp R3_PIPE_COLD_SKIP (sync shader mode: skip plain opaque draws while their pipeline builds)
    add_option(SEC_PC, "t_pipecold", "Fewer shader freezes: build in background  (try)",
               "With the normal (sync) shader setting the game freezes for 50-300 ms whenever a new pipeline is "
               "built. On: for plain solid scenery and characters only, the pipeline is built in the background and "
               "that object is not drawn until it is ready (it pops in a few frames late instead of a freeze). "
               "Shadows, see-through effects, post-processing, HUD and visibility tests still wait. Off: the normal setting.",
               "R3_PIPE_COLD_SKIP", { {"Off  (normal)", ""}, {"On  (try)", "1"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp R3_PIPE_COLD_BUDGET_MS (sync shader mode: inline pipeline builds up to N ms per frame, then as t_pipecold)
    add_option(SEC_PC, "t_pipecoldbudget", "Shader freezes: cap per frame  (smoother)",
               "When many new pipelines are needed at once (a new area), the normal (sync) shader setting can freeze "
               "the game for over half a second. On: pipelines are still built right away until the renderer has spent "
               "this long on them in one frame; after that, plain solid scenery and characters that still need one are "
               "built in the background and pop in a few frames late (as Fewer shader freezes: build in background), "
               "so a burst costs about this much per frame instead of one long freeze. Shadows, see-through effects, "
               "post-processing, HUD and visibility tests still wait. Off: every pipeline is built right away, as before.",
               "R3_PIPE_COLD_BUDGET_MS", { {"8 ms  (default)", ""}, {"16 ms", "16"}, {"4 ms", "4"}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Gfx.cpp RSX_VP_PRECISE_ALL (issue #48 green surfaces; A/B, game default "skinned only")
    add_option(SEC_PC, "t_vpprecise", "Green surfaces: exact vertex math  (try)",
               "Issue #48: green patches on walls, floors or objects. Skinned only: the normal setting (exact math for "
               "characters). All: exact math for every 3D model so both drawing passes line up; try it if you see green "
               "surfaces (the first start recompiles all shaders once). Off: the old 0.3.1 behaviour.",
               "RSX_VP_PRECISE_ALL", { {"Skinned only  (normal)", ""}, {"All  (try for green)", "2"}, {"Off  (old)", "0"} },
               0, {}, "rpcs3");
    add_option(SEC_PC, "t_skinfar", "Rainbow neck: wider depth window  (try)",
               "Issue #43 / #48: if the rainbow neck or green skin still shows, On also lets a character's material pass "
               "land slightly behind the earlier pass. Off: the normal setting (a hand or collar can never be painted "
               "over by the neck).",
               "RSX_EQ_SKIN_FAR", { {"Off  (normal)", ""}, {"On  (try)", "1"} }, 0, {}, "rpcs3");
    // r2rsx_bridge.cpp R2_MSAA (issue #48: green surfaces seen only with Anti-aliasing Off, where the scene is multisampled)
    add_option(SEC_PC, "t_msaa", "Green surfaces with Anti-aliasing Off  (try)",
               "Issue #48: with Anti-aliasing Off the game's scene is drawn with multisampling (MSAA), a path DLSS, FSR "
               "and XeSS never use; green surfaces were only reported there. Off: no MSAA, the same drawing path as with "
               "DLSS / FSR (edges are not smoothed). Has no effect while DLSS, FSR or XeSS is on.",
               "R2_MSAA", { {"MSAA  (normal)", ""}, {"No MSAA  (try for green)", "0"} }, 0, {}, "rpcs3");
    // GLSLCommon.h r3_depth_eq_far_lsb (RSXROPEpilogue.glsl)
    add_option(SEC_PC, "t_eqfar", "Distant flicker fix  (depth match far away)",
               "Textures, walls and tree shadows in the distance flickering or blinking. Much of the scenery is drawn "
               "twice and the second pass only shows where it lands on exactly the same depth as the first. Far away "
               "the two passes can land a little apart, so those pixels came and went from frame to frame. On: far "
               "away (from about 5 m, fully from 20 m) the match is looser; close up it stays strict. Off: the old match.",
               "RSX_DEPTH_EQ_FAR", { {"On  (fix)", ""}, {"Stronger  (try)", "128"}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // GLSLCommon.h r3_eq_msaa_slope_permille (RSXROPPrologue.glsl / RSXROPEpilogue.glsl), issue #48
    add_option(SEC_PC, "t_eqmsaa", "Green surfaces fix  (Anti-aliasing Off, sloped surfaces)",
               "Issue #48: with Anti-aliasing Off (multisampling), roofs, decks, poles and angled walls showed green or "
               "rainbow colours while walls facing the camera looked right. The second drawing pass compares its depth "
               "with the first pass's depth of each sample, but the graphics card can measure the new depth at the pixel "
               "centre, a quarter pixel away, which on a sloped surface at a high resolution is far more than the strict "
               "match allows. On: the match also allows that sub-pixel distance. Has no effect while DLSS, FSR or XeSS is on. "
               "Off: the old match.",
               "RSX_EQ_MSAA_SLOPE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // GLSLCommon.h r3_eq_msaa_samplez (RSXROPPrologue.glsl / RSXROPEpilogue.glsl / VKVertexProgram.cpp), issue #48
    add_option(SEC_PC, "t_eqmsaa_samplez", "Green surfaces fix 2  (Anti-aliasing Off, exact sample depth)",
               "Issue #48, exact version of the fix above: with Anti-aliasing Off (multisampling) the second drawing pass "
               "now measures its depth at each sample itself, like the PS3, instead of trusting the graphics card's value, "
               "which some cards take at the pixel centre. The match then stays strict, so nothing behind a surface can "
               "show through it. Where the card's depth cannot be matched (unusual depth setups) the fix above is used. "
               "Has no effect while DLSS, FSR or XeSS "
               "is on. Off: the old way (only the fix above).",
               "RSX_EQ_MSAA_SAMPLEZ", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // ppu_recomp.h ppu_fmadds / ppu_loader.cpp ppu_fp_fmadds_interp (ACCURACY_CPU.md)
    add_option(SEC_PC, "t_fmadds_fused", "CPU maths: PS3-exact fused rounding (fmadds)",
               "How one PS3 multiply-add instruction (fmadds) rounds. On: fused, the exact result rounded "
               "once, as on a PS3 (with \"multiply-adds round once\" on). Off: the product is rounded first, "
               "then added, as RPCS3's slower interpreter does. The results differ only in rare last-bit "
               "cases.",
               "PS3_PPU_FMADDS_INTERP", { {"On  (like a PS3)", ""}, {"Off  (RPCS3 interpreter rounding)", "1"} }, 0);
    // ppu_lifter.py preamble ppu_fmas / ppu_loader.cpp ppu_fp_fmas_exact (ACCURACY_CPU.md)
    add_option(SEC_PC, "t_fmas_exact", "CPU maths: multiply-adds round once (as on a PS3)",
               "Accuracy fix. The PS3's single-precision multiply-adds (fmadds, fmsubs, fnmadds, fnmsubs) round "
               "the exact result once. The PC version rounded twice (to double, then to single), which is one "
               "step off in rare halfway cases; RPCS3 does the same. On: rounds once, like a PS3. Off: twice, "
               "as before.",
               "PS3_PPU_FMAS_EXACT", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // ppu_lifter.py preamble ppu_fadds.. / ppu_loader.cpp ppu_fp_farith_exact (ACCURACY_CPU.md)
    add_option(SEC_PC, "t_farith_exact", "CPU maths: add, multiply, divide round once (as on a PS3)",
               "Accuracy fix. The PS3's single-precision add, subtract, multiply and divide (fadds, fsubs, fmuls, "
               "fdivs) round the exact result once. The PC version rounded twice (to double, then to single), "
               "which is one step off in rare halfway cases when an input is a full double. On: rounds once, "
               "like a PS3. Off: twice, as before.",
               "PS3_PPU_FARITH_EXACT", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // ppu_context.h ppu_vscr_reset_value / ppu_loader.cpp ppu_vmx_nj
    add_option(SEC_PC, "t_vmx_nj", "CPU maths: tiny vector values become zero (as on a PS3)",
               "Accuracy fix. A PS3 starts every thread with its vector unit turning extremely small numbers into zero, "
               "and the game's code expects that. The PC version kept them, so some physics, animation and AI maths "
               "could come out slightly different. On: like a PS3 (and RPCS3). Off: keep them, as before.",
               "PS3_PPU_VMX_NJ", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // spu_helpers.h spu__xf_rare / spu__xf_fix2/3
    add_option(SEC_PC, "t_spu_xfloat", "CPU maths: SPU extended-range floats (as on a PS3)",
               "Accuracy fix. The PS3's SPU co-processors have no infinity or NaN: numbers above the PC's largest float are "
               "still ordinary numbers there. The PC version clamped them to the largest PC float. Now those rare values are "
               "computed exactly as on a PS3 (RPCS3's Accurate xfloat); ordinary maths is unchanged. On: like a PS3. Off: clamp, as before.",
               "PS3_SPU_ACCURATE_XFLOAT", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // lv2_register.c lv2_spu_run_fb_sync (ACCURACY_CPU.md)
    add_option(SEC_PC, "t_spu_fpmode", "CPU maths: SPU float mode for SPU code on game threads (as on a PS3)",
               "Accuracy fix. SPU co-processor maths rounds toward zero and turns extremely small numbers into zero. "
               "Every SPU thread is set up that way, but SPU code that the port re-runs on a game (PowerPC) thread, "
               "e.g. after the game sends a message to an SPU worker that had already finished, used the PC's "
               "rounding instead. On: SPU rounding there too. Off: PC rounding, as before.",
               "PS3_SPU_FP_MODE_SYNC", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // spu_helpers.h spu__dp_enter (ACCURACY_CPU.md)
    add_option(SEC_PC, "t_spu_dpnear", "CPU maths: SPU double precision rounds to nearest (as on a PS3)",
               "Accuracy fix. The SPU co-processors round their rare double-precision maths to nearest, like a PC. "
               "The port runs SPU code with round-toward-zero (correct for their single-precision maths), which also "
               "truncated the double-precision results by one last bit. On: round to nearest, as on a PS3 (RPCS3 truncates here). "
               "Off: truncate, as before.",
               "PS3_SPU_DP_NEAREST", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // spu_helpers.h spu__dp_enter, PS3_SPU_DP_DENORM (ACCURACY_CPU.md)
    add_option(SEC_PC, "t_spu_dpdenorm", "CPU maths: SPU double precision keeps tiny results (as on a PS3)",
               "Accuracy fix. The SPU co-processors produce very small (denormal) double-precision results, and only treat such "
               "tiny numbers as zero when they are inputs. The port flushed the results to zero as well. "
               "On: keep tiny results, as on a PS3 (RPCS3 flushes them to zero). Off: flush them to zero, as before.",
               "PS3_SPU_DP_DENORM", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // ppu_vmx.h vmx_vexptefp / vmx_vlogefp (RPCS3 Common.h ppu_vexptefp / ppu_vlogefp)
    add_option(SEC_PC, "t_vexplog", "CPU maths: PS3 vector 2^x / log2 estimates",
               "Accuracy fix. Two PS3 vector instructions (vexptefp, vlogefp) only estimate 2^x and log2(x); the PS3 "
               "returns fixed values that RPCS3 reproduces bit for bit. The PC version computed the exact result "
               "instead. On: the PS3's values. Off: exact, as before.",
               "PS3_PPU_ACCURATE_VEXPLOG", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // GLSLCommon.h r3_skin_id_msaa (VKGSRender::r3_sid_surface), issue #43
    add_option(SEC_PC, "t_skinidmsaa", "Rainbow neck fix also with Anti-aliasing Off",
               "Issue #43: the fix for rainbow or purple necks and faces (each skin triangle only draws where it is the "
               "front one) was switched off while the scene is multisampled, which is the case with Anti-aliasing Off "
               "(no DLSS, FSR or XeSS). On: the fix also works then. Off: the old behaviour (fix only with an upscaler).",
               "RSX_EQ_SKIN_ID_MSAA", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // main.cpp R3_FLICKER_AB (replaces the Test J file)
    add_option(SEC_PC, "t_flickerab", "Distant flicker test  (one setting per run)",
               "If distant textures or tree shadows still flicker: play the same spot once per choice and note which "
               "one looks best. Close-up depth off = no extra depth window on close-ups; Looser = 4 steps instead of 2; "
               "No sharpening = no DLSS / FSR texture sharpening; Neck slope = the neck window limited by slope; "
               "Like RPCS3 = RPCS3's own much looser depth match everywhere (a rug can vanish in the Home basement). "
               "Off: normal.",
               "R3_FLICKER_AB", { {"Off  (normal)", ""}, {"Close-up depth off", "near"}, {"Looser depth match", "lsb"},
                                  {"No texture sharpening", "lod"}, {"Neck slope", "slope"}, {"Like RPCS3", "upstream"} },
               0, {}, "rpcs3");
    // VKR2Gfx.cpp RSX_FX_SMAP_SKIP (issue #41)
    add_option(SEC_PC, "t_fxsmap", "Dark bodies fix  (effects resolution)",
               "Issue #41: dead bodies and the gun turning nearly black in sunlight with Effects resolution set to Full or Full (all). "
               "On: effect images that share memory with a shadow map stay at the normal scale, so shadows are read "
               "correctly. Off: the old scaling (the dark bodies can come back).",
               "RSX_FX_SMAP_SKIP", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // r3_patches.cpp r3_anim_blend_guard (RL 160363, RPCS3 #16005)
    add_option(SEC_PC, "t_animguard", "Fight crash fix  (animation tree)",
               "The \"internal error\" crash in fights, mostly in New York and at higher frame rates. On: when a "
               "character's 32-slot animation tree is nearly full, a new crossfade becomes an instant switch "
               "instead of overflowing it. Off: the old behaviour (the crash can happen).",
               "R3_ANIM_BLEND_GUARD", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // spu_channels.c job 403 queue pop
    add_option(SEC_PC, "t_j403pop", "Ladder / Haven freeze fix  (job 403)",
               "The freezes on the Death Squad ladder out of the tunnels, in Haven (#42), at the end of Haven and in "
               "St. Louis. On: two processor jobs no longer both take the same item from a queue. Off: the old "
               "behaviour (the earlier safety net still skips the bad call).",
               "SPU_J403_POP_FIX", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // r3_native_dof.c (RPCS3 #15928 / #15051)
    add_option(SEC_PC, "t_dofself", "Smooth aiming with aim blur",
               "Aiming down sights with Aim blur: PC fast. On: the graphics card draws the zoom blur from the first "
               "aimed frame and checks itself a few frames later, without waiting. Off: the old check that could "
               "stall the first aimed frames and fall back to the slow path for a while.",
               "R3_DOF_GPU_SELFCHECK", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_dofdepth", "Aim blur depth fix (boat)",
               "Aiming down sights with Aim blur: PC fast. On: scenes that keep the depth image elsewhere (Haven "
               "boat) keep the fast blur. Off: the old behaviour, which gave up there and used the slow PS3 method "
               "(black or purple aim frames, stutter) for the rest of the session.",
               "R3_DOF_DEPTH_RELEARN", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_dofps3fix", "Aim blur fallback fix (firing)",
               "Aiming down sights while the game's own aim blur runs (before the fast blur starts, or after it "
               "gave up). On: black or purple blur frames, often while firing, show the previous good frame "
               "instead. Off: the old behaviour.",
               "R3_DOF_PS3_FALLBACK_FIX", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_dofrecover", "Aim blur: retry fast blur next level",
               "On: if the fast aim blur gave up in one scene, it tries again after the next level loads (up to "
               "4 times). Off: a give-up lasts until the game is restarted (old).",
               "R3_DOF_FAST_RECOVER", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_dofgpukeep", "Aim blur: GPU blur survives a bad frame",
               "On: a frame the GPU aim blur cannot draw shows the previous blurred frame (if one from the last "
               "0.25 s exists, else it turns off as before); it turns off after 30 such frames in a row and tries "
               "again on the next level. Off: one such frame turned it "
               "off for the session, and every later aim used the slow CPU blur (old).",
               "R3_DOF_GPU_KEEP", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_dofexactmt", "Aim blur: PS3 exact on several cores",
               "With Aim blur set to PS3 exact (or when the fast blur gives up), the game's own aim-blur job "
               "runs on the CPU. On: its big per-pixel loops are split across 2 to 4 threads (1 to 3 helpers), the "
               "same result bit for bit, less time per aimed frame. Needs 8 or more logical processors. "
               "Off: one core (old).",
               "R3_DOF_EXACT_MT", { {"On  (faster, same picture)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_dofps3gate", "Aim blur: wait for the GPU (game's blur)",
               "On: the game's own aim blur waits (at most 20 ms) until the GPU finished the picture it blurs, "
               "so firing while aiming no longer gives black or purple frames. Off: the old behaviour.",
               "R3_DOF_PS3_RSX_GATE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // r3_native_dof.c R3_DOF_PS3_GUARDS (the guards above also with Aim blur: PS3 exact)
    add_option(SEC_PC, "t_dofps3guards", "Aim blur: PS3 exact keeps its guards",
               "With Aim blur set to PS3 exact (not the default since 2026-12-09), the aim-blur safety checks (wait for the GPU, keep the "
               "finished blur image, neutral image on hip fire) were off: while aiming, an older frame could show "
               "over the current one, and firing could flash a black frame. On: they run as with PC fast. The "
               "blur itself is unchanged. Off: the old behaviour.",
               "R3_DOF_PS3_GUARDS", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // r3_dof_fast.c R3_DOF_FAST_MASK (issue #61)
    add_option(SEC_PC, "t_doffastmask", "Aim blur: scope near-blur fix (Bullseye)",
               "On: the fast aim blur also draws the extra near-object blur the game adds while scoped in, so it "
               "matches the game's own blur and no longer falls back to it (torn bands and a big frame-rate drop "
               "when scoping, e.g. with the Bullseye). Off: the old behaviour.",
               "R3_DOF_FAST_MASK", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // VKRenderTargets.h RSX_SPLIT_SCALE_FIX (issue #62)
    add_option(SEC_PC, "t_splitscale", "Render-target size fix (crash at high resolution)",
               "On: a GPU render target made for a different resolution scale is not reused, and copies between "
               "render targets stay inside the image (crash 'VKTexture.cpp:218 copy_image_to_buffer' on the boat "
               "level at 1440p). Off: the old behaviour.",
               "RSX_SPLIT_SCALE_FIX", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // port_rbattr.h (renderer, per-draw texture check)
    add_option(SEC_PC, "t_texexpiry", "Faster texture check  (performance)",
               "A little less renderer CPU time on every draw. The picture is identical. On: the faster check. "
               "Off: the old, slower check.",
               "RSX_TEX_EXPIRY_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // port_rbattr.h RSX_RT_GPU_REINTERPRET_CHECK_EVERY (periodic self-check of the render-target reinterpret)
    add_option(SEC_PC, "t_reintcheck", "No periodic render-target self-check  (smoother)",
               "The renderer no longer re-checks its GPU-built render-target textures against a full readback every "
               "600 uses while playing; each such check made the graphics card finish its work mid-frame (a 3-10 ms "
               "hitch). The check only writes a log line, so the picture is the same. The first 8 checks at start stay. "
               "Off: the old periodic check.",
               "RSX_RT_GPU_REINTERPRET_CHECK_EVERY", { {"On  (no periodic check)", ""}, {"Off  (old)", "600"} }, 0, {}, "rpcs3");
    // r3_native_j411.c (job 411 MT19937 seed; on by default with R3_SPU_FAST)
    add_option(SEC_PC, "t_mtseed", "Native random-number job  (performance)",
               "Job 411's random-number seeding runs as native PC code (about 4x faster; saves roughly 50 ms of "
               "processor time per second of play). It checks itself against the original while playing and switches "
               "itself off on any difference. Off: the original (lifted PS3) code.",
               "R3_NATIVE_JOBS_MTSEED", { {"On", ""}, {"Off", "0"} }, 0);
    // r3_native_pgs.c (job 408 physics solver; opt-in in the game, on in this test build)
    add_option(SEC_PC, "t_pgs", "Native physics solver loop  (performance)",
               "The inner loop of the physics solver (job 408: contacts and joints) runs as native PC code. A small "
               "gain (about 1% of one processor thread). It checks itself against the original while playing and "
               "switches itself off on any difference. Off: the original (lifted PS3) code.",
               "R3_NATIVE_JOBS_PGS", { {"On", "1"}, {"Off", ""} }, 0);
    // r3_native_lsclear.c (job kernel LS fill loop; on by default)
    add_option(SEC_PC, "t_lsclear", "Faster job start-up  (performance)",
               "Before every processor job runs, its work memory is cleared; this now runs as one native memory clear "
               "(about 30x faster, roughly 2% of one processor thread). Self-checked like the other native jobs. "
               "Off: the original (lifted PS3) code.",
               "R3_NATIVE_JOBS_LSCLEAR", { {"On", ""}, {"Off", "0"} }, 0);
    // r3_native_bink_mc.c (job 421 Bink motion blocks; opt-in in the game, on in this test build)
    add_option(SEC_PC, "t_binkmc", "Native movie decoding, part 2  (performance)",
               "Two more of the movie decoder's per-block loops (job 421, Bink video: intro and cutscene movies) run as "
               "native PC code. Self-checked like the other native jobs. Off: the original (lifted PS3) code.",
               "R3_NATIVE_JOBS_BINK_MC", { {"On", "1"}, {"Off", ""} }, 0);
    // r3_native_geom.c r3nj_geom_cull (job 422; opt-in in the game, on in this test build)
    add_option(SEC_PC, "t_cull", "Native triangle culling  (performance)",
               "The geometry job (job 422) that drops off-screen and back-facing triangles before the graphics card "
               "sees them runs as native PC code, 8 triangles at a time. Self-checked like the other native jobs. "
               "Off: the original (lifted PS3) code.",
               "R3_NATIVE_JOBS_CULL", { {"On", "1"}, {"Off", ""} }, 0);
    // r3_native_fill.c (jobs 403/406 fill loops, kernels 11/12; on by default with R3_SPU_FAST)
    add_option(SEC_PC, "t_jobfill", "Native job memory fill  (performance)",
               "The two paired processor jobs the game waits on every frame (403 and 406) spend much of their time "
               "filling memory 16 bytes at a time; this runs those fills as one native memory fill instead. "
               "Self-checked like the other native jobs (switches itself off on any difference). "
               "Off: the original (lifted PS3) code.",
               "R3_NATIVE_JOBS_FILL", { {"On", ""}, {"Off", "0"} }, 0);
    // r3_native_jobs.c R3_SPU_FAST (default 1): the exact job 411 seed and job 403/406 fill kernels on by default
    add_option(SEC_PC, "t_spufast", "Native processor jobs for 60 fps  (performance)",
               "Turns on by default the native PC versions of the processor-job loops that give exactly the same "
               "results as the PS3 code: job 411's random-number seeding (about 4x faster) and the memory fills of "
               "jobs 403 and 406, which the game waits on every frame. Self-checked while playing (any difference "
               "switches that loop back to the original). The two rows above still turn each one off. "
               "Off: the old default (these loops run the original lifted PS3 code).",
               "R3_SPU_FAST", { {"On", ""}, {"Off  (old)", "0"} }, 0);
    // spu_coherency.c PORT_RSX_WRITE_WAKE (default 1): RSX writes wake SPUs parked on the line (wake only)
    add_option(SEC_PC, "t_rsxwake", "SPU wake on graphics writes  (performance)",
               "When the graphics side writes to memory that a waiting SPU job is watching, the job is woken at once "
               "instead of noticing on its next check up to 1 ms later. The job still decides from the data itself, "
               "so the game sees exactly the same results, only sooner. Off: only the 1 ms check, as before.",
               "PORT_RSX_WRITE_WAKE", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // spu_channels.c PORT_SPU_LR_SPIN_US (jobs 403/406 hand-off; opt-in in the game, on in this test build)
    add_option(SEC_PC, "t_lrspin", "Faster job hand-off  (performance)",
               "Two paired processor jobs (403 and 406) hand work to each other many times per frame. On: a waiting "
               "job briefly spins (up to 50 microseconds) instead of going to sleep, so it does not pay a Windows "
               "wake-up each time; it stops spinning by itself where waits are long. Off: it sleeps at once, as before.",
               "PORT_SPU_LR_SPIN_US", { {"On  (50 us)", "50"}, {"Off  (old)", ""} }, 0);
    // spu_channels.c PORT_SPU_LR_SPIN_SITE (per-site gate of the hand-off spin above; off by default)
    add_option(SEC_PC, "t_lrspinsite", "Smarter job hand-off spin  (performance)",
               "Works with \"Faster job hand-off\" (that one must be On). Each processor lane decides whether spinning "
               "pays off separately for each place it waits, instead of once for everything. Without this, the lane's "
               "long idle waits (where spinning never helps) switch the spin off for the short hand-offs between jobs "
               "403 and 406 too, so they pay a Windows wake-up again. Only the timing changes. Off: one decision per lane.",
               "PORT_SPU_LR_SPIN_SITE", { {"Off", ""}, {"On", "1"} }, 0);
    // stubs.cpp R3_SPU_REQ_FAST (default 1): job 406 spins on the collision request line before it sleeps
    add_option(SEC_PC, "t_spureqfast", "Faster collision queries  (performance)",
               "The game asks a processor job for collision answers (line of sight, ground, bullets) many times per frame "
               "and waits for each answer. On: between questions the job briefly spins (up to 100 microseconds) instead "
               "of going to sleep, so each answer no longer waits for a Windows wake-up. Same answers, only sooner. "
               "Off: the job sleeps at once, as before.",
               "R3_SPU_REQ_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // cellSpurs.c SPURS_KERNEL_SPIN=1 (test, default 0): the SPURS coordinator polls with a yield instead of a 1 ms sleep
    add_option(SEC_PC, "t_spurskspin", "Job scheduler busy polling  (performance test)",
               "The thread that hands new work to the processor jobs normally checks for it about once per millisecond. "
               "On: it checks continuously, so work the game posts without telling it starts sooner. Uses more CPU "
               "while the game runs. Only the timing changes.",
               "SPURS_KERNEL_SPIN", { {"Off", ""}, {"On", "1"} }, 0);
    // cellSpurs.c SPURS_IDLE_BACKOFF_MAX=0 (test, default 4): idle-polled workloads are re-polled on every pass
    add_option(SEC_PC, "t_spursbackoff", "Job scheduler without idle back-off  (performance test)",
               "Job lists with nothing to do are normally checked less and less often (up to about 16 ms apart). "
               "On: they are checked on every pass. Only the timing changes.",
               "SPURS_IDLE_BACKOFF_MAX", { {"Off", ""}, {"On", "0"} }, 0);
    // spu_channels.c PORT_SPU_LR_SPIN_ADAPT=0 (test, default off): the hand-off spin skips the adaptive gate
    add_option(SEC_PC, "t_lrspinalways", "Job hand-off spin on every wait  (performance test)",
               "Needs Faster job hand-off. Normally a job thread whose waits are mostly long stops spinning before it "
               "sleeps, and then its short hand-offs pay a Windows wake-up too. On: it spins on every hand-off wait. "
               "Uses a little more CPU while jobs wait. Only the timing changes.",
               "PORT_SPU_LR_SPIN_ADAPT", { {"Off", ""}, {"On", "0"} }, 0);
    // ppu_loader.cpp PPU_VEC_STORE_COH (default 1): stvx / stve*x / stvlx / stvrx / st*brx / dcbz on an SPU-reserved line wake the SPU like a scalar store
    add_option(SEC_PC, "t_vecstorecoh", "Vector stores wake waiting jobs  (accuracy)",
               "On the PS3 any store by the main processor to a memory line a processor job is watching tells that job "
               "at once. The 16-byte vector stores and the cache-line clear did not, so such a job only noticed on its "
               "next 1 ms re-check. On: they notify like every other store. Off: old behaviour.",
               "PPU_VEC_STORE_COH", { {"On  (PS3 behaviour)", ""}, {"Off  (old)", "0"} }, 0);
    // sys_timer.c R3_JOBWAIT_HELP (napping SPU pollers woken by the store they wait for / the game thread's job wait)
    add_option(SEC_PC, "t_jobhelp", "Wake waiting jobs early  (performance)",
               "The game thread often waits for processor jobs that are themselves waiting for new data and take short naps "
               "between checks. On: a napping job is woken the moment the data it watches is written, or the moment the game "
               "thread starts waiting for it, instead of finishing its nap. Only the timing changes. Off: the old naps.",
               "R3_JOBWAIT_HELP", { {"Off", ""}, {"On", "1"} }, 0);
    // r3_native_jobs.c g_r3nj_check
    add_option(SEC_PC, "t_njcheck", "Native jobs self-check",
               "How often the native PC versions of PS3 jobs are compared with the original code while you play "
               "(a difference switches that native job off). On: the first 8 calls, then 1 in 4096. Every call: "
               "the strongest check, but slower. Off: no checking (not recommended while testing).",
               "R3_NATIVE_JOBS_CHECK", { {"On", ""}, {"Every call  (slower)", "1"}, {"Off", "0"} }, 0);
    // port_frametime.h PORT_FT_EXCLUDE
    add_option(SEC_PC, "t_ftexclude", "Frame-time report: gameplay only",
               "Only matters with the Frame-time report log on. On: the shader preload, loading screens and menus are "
               "left out of the numbers (listed on their own line). Off: every frame counts, as before.",
               "PORT_FT_EXCLUDE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // ps3recomp runtime: upstream fixes (#804/#794, #666, #894)
    add_option(SEC_PC, "t_evqdestroy", "Safe event queues  (upstream fix)",
               "Fewer rare hangs and crashes at level changes and loading: an event queue is destroyed safely while "
               "other threads still wait on it. Off: the old immediate destroy.",
               "PS3_EVQ_DESTROY_LEGACY", { {"On  (fix)", ""}, {"Off  (old)", "1"} }, 0);
    add_option(SEC_PC, "t_locksleep", "Less spinning on SPU locks  (upstream fix)",
               "Shorter stalls: a thread that waits more than about 1 ms for the SPU memory lock sleeps instead of "
               "spinning, so the thread holding it gets a core. Off: the old spinning.",
               "SPU_LOCKLINE_SLEEP", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_sigpoll", "No 1-second task freezes  (upstream fix)",
               "Shorter stalls: a background task whose wake-up was missed waits at most 2 ms instead of 1 second. "
               "Off: the old 1-second wait.",
               "PS3RECOMP_SPU_SIGNAL_POLL_MS", { {"On  (fix)", ""}, {"Off  (old)", "1000"} }, 0);
    // ppu_sysprx.cpp lwm_try/lwm_acquire/lwm_release (ps3recomp #577 / #822)
    add_option(SEC_PC, "t_lwmutex", "Faster game locks  (upstream, performance)",
               "The small locks the game takes many times a frame no longer call into Windows when no other thread "
               "holds them, and a freed lock goes to the thread that has waited longest. Off: the old Windows "
               "semaphore for every lock.",
               "PS3_LWMUTEX_ATOMIC", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_levelpoll", "Shorter pause when a level starts  (loading)",
               "When a level starts, the game checks every 100 ms whether it may go on. It now notices within "
               "1 ms, which cuts up to about 0.1 s from the stall at level start. Off: the old 100 ms checks.",
               "PS3_USLEEP_POLL", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // vm_native.cpp memory_protect: no VirtualQuery precheck (RSX_MM_FAST_PROTECT)
    add_option(SEC_PC, "t_mmfast", "Faster memory protection on the renderer  (performance)",
               "The renderer no longer asks Windows for a memory area's current protection before changing it. That "
               "question can take up to a millisecond for a large area, which slowed the renderer thread when render "
               "targets and textures change. Off: the old check first.",
               "RSX_MM_FAST_PROTECT", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // MM.cpp mm_flush(addr) / mm_protect(rw): apply only the queued protections a fault needs (RSX_AV_MM_EXACT)
    add_option(SEC_PC, "t_avmmexact", "Fewer game pauses on renderer-watched memory  (performance, test)",
               "When the game writes to memory the renderer watches, the game thread first applied every waiting "
               "memory-protection change up to the one for that page, often dozens of unrelated ones. It now applies "
               "only the changes for that page (and older ones that overlap them); the rest are still applied by the "
               "renderer's helper thread, in order. Off: the old behaviour.",
               "RSX_AV_MM_EXACT", { {"Off  (old behaviour)", ""}, {"On  (fewer pauses)", "1"} }, 0);
    // RSXFIFO.cpp run_FIFO: next command packet without the rsx::thread loop round trip (RSX_FIFO_CHAIN)
    add_option(SEC_PC, "t_fifochain", "Faster renderer command reading  (performance)",
               "The renderer reads the game's graphics commands in small packets and went back to its main loop after "
               "every one, about 70,000 times a frame, even when that loop had nothing else to do. It now goes straight "
               "on to the next packet in that case. Same commands, same order. Off: the old round trip.",
               "RSX_FIFO_CHAIN", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // RSXFIFO.cpp run_FIFO: no call to handlers that do nothing for an unchanged value (RSX_METHOD_SAME_SKIP)
    add_option(SEC_PC, "t_sameskip", "Skip repeated renderer settings  (performance)",
               "About a third of the game's graphics commands set a value that is already set. For blend, depth, "
               "stencil, cull and render-target settings the renderer now skips the check that would find nothing "
               "to do. Off: the check runs every time.",
               "RSX_METHOD_SAME_SKIP", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // VKDraw.cpp load_texture_env: keep a render-target texture unit whose registers and surface are unchanged (RSX_TEX_RT_REUSE)
    add_option(SEC_PC, "t_texrtreuse", "Reuse render-target textures between draws  (performance, test)",
               "When the game sets a texture that is one of its own rendered images (shadows, glow, blur) to the same "
               "values again, the renderer looked it up again from scratch every draw. It now keeps the previous answer "
               "when nothing about that image changed. Self-checked: every 64th reuse is compared with the full lookup "
               "and the reuse turns itself off on any difference. Validate: always does the full lookup and only "
               "reports differences (for testing). Off: the full lookup every time, as before.",
               "RSX_TEX_RT_REUSE", { {"Off  (old)", ""}, {"On  (faster, self-checked)", "1"}, {"Validate (test)", "2"} }, 0);
    // texture_cache.cpp buffered_section::fast_hash_internal: 4-lane hash (RSX_TEX_HASH_FAST, default on since r3-rsx-cpu)
    add_option(SEC_PC, "t_texhashfast", "Faster small-texture change check  (performance)",
               "Small textures (under 4 KB) are checked for changes by reading them through a checksum on every use. "
               "The checksum now runs four streams side by side, about twice as fast. Same detection of changes. "
               "Off: the old one-stream checksum.",
               "RSX_TEX_HASH_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // VKR2Upscaler.cpp om_cpu_scope: objmv CPU-time counter only read when printed (RSX_AA_QUIET_TIMERS)
    add_option(SEC_PC, "t_quiet_timers", "Fewer clock reads per draw with DLSS/FSR  (performance)",
               "With DLSS / FSR / XeSS and object motion on, the renderer read the clock twice for every moving-object "
               "draw to fill a time counter that is only shown in diagnostic logs. On: the clock is only read when "
               "those logs are on. Same picture; slightly less work per frame. Off: read on every draw (old).",
               "RSX_AA_QUIET_TIMERS", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp jd_has / ps_add: cached jittered-content lookups in the DLSS/FSR draw hooks (RSX_AA_HOOK_FAST)
    add_option(SEC_PC, "t_aahookfast", "Cheaper DLSS/FSR work per draw  (performance)",
               "With DLSS / FSR / XeSS on, every draw asks whether the images it reads or tests against hold jittered "
               "content. These answers are now remembered for the rest of the frame instead of being looked up again on "
               "every draw. Same answers, same picture. Only matters with an upscaler on. Off: looked up every draw, as before.",
               "RSX_AA_HOOK_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // vkutils/data_heap.cpp: Resizable BAR placement of the per-draw heaps (RSX_REBAR_RINGS)
    add_option(SEC_PC, "t_rebarrings", "Resizable BAR for per-draw data  (performance, test)",
               "With Resizable BAR on (the whole video memory visible to the processor), the vertex, index and constant "
               "data of every draw is written straight into video memory, so the graphics card no longer reads it "
               "across the PCIe bus each frame. 'Also texture uploads' does the same for new textures. Same picture. "
               "Each buffer moves only while Windows reports room for it in video memory (with 768 MB or more to spare); "
               "otherwise, and without Resizable BAR, it stays where it was. Off: only the small constant buffers use it (old).",
               "RSX_REBAR_RINGS", { {"Off  (old)", ""}, {"On  (per-draw data)", "1"}, {"On  (also texture uploads)", "2"} }, 0, {}, "rpcs3");
    // RSXOffload.cpp / VKTexture.cpp R3_RSX_MT: texture staging copies on the RSX offloader thread (port_rsx_mt.h)
    add_option(SEC_PC, "t_rsxmt", "Texture loading on a helper thread  (performance, test)",
               "The renderer thread copies every new texture from game memory itself, which adds to the stutters when "
               "a new area or many effects appear (hundreds of textures in one frame). On: those copies run on the "
               "renderer's helper thread while the renderer carries on, and it waits for them only before the GPU or "
               "the game can see the result. Same pictures expected; report any wrong, flickering or garbled textures. "
               "Needs 8 or more CPU threads (on smaller CPUs it costs about as much as it saves, so On does nothing there; "
               "Force runs it anyway). Off: the old behaviour.",
               "R3_RSX_MT", { {"Off  (old)", ""}, {"On  (8+ CPU threads, test)", "1"}, {"Force  (test)", "2"} }, 0);
    // VKProgramPipeline.cpp descriptor_table_t::r2_push: push only the changed slots (RSX_PUSH_DELTA, needs RSX_VK_PUSH_DESC on; default on since r3-rsx-cpu)
    add_option(SEC_PC, "t_pushdelta", "Send only changed textures per draw  (performance)",
               "With Cheaper texture binding per draw On, the renderer handed all of a draw's textures and buffers to "
               "the GPU driver again even when only one or two had changed since the previous draw. It now hands over "
               "only the changed ones; the driver keeps the rest. Same picture. Off: all of them every draw, as before.",
               "RSX_PUSH_DELTA", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp on_begin_conditional_rendering: occlusion results copied in batches per slot (RSX_COND_BATCH, port of R2_COND_BATCH)
    add_option(SEC_PC, "t_cond_batch", "Fewer render passes for hidden-object checks  (performance)",
               "Many objects are drawn only if an earlier visibility check passed. For each one the renderer copied that "
               "check's result for the GPU, which ended the scene's render pass. The results of all finished checks are "
               "now copied together, each to its own slot, in one break. Same values, same picture. Off: one copy and "
               "pass break per object, as before.",
               "RSX_COND_BATCH", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXThread.cpp r2_zcull_crit_flush + VKR2Gfx.cpp r2gx_on_draw: housekeeping trims (RSX_HK_ZCULL_FAST / RSX_GX_DIAG_FAST, port of R2)
    add_option(SEC_PC, "t_hkfast", "Renderer housekeeping trims  (performance)",
               "Two small savings on the renderer thread. The check that hands waiting visibility results to the GPU "
               "early now remembers when it can next be due and skips its work until then, and three log-only "
               "diagnostics per draw are skipped when none of them is switched on. Same picture, same results. "
               "Off: the visibility-result check runs every time, as before.",
               "RSX_HK_ZCULL_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXZCULL.cpp r3_on_cb_submitted (RSX_ZCULL_HINT_COALESCE): queries already sent by an ordinary submit are not hinted again
    add_option(SEC_PC, "t_zcullhint", "Fewer early visibility-result sends  (performance)",
               "The renderer sends visibility checks the game reads to the graphics card early, which ends and sends "
               "the command buffer being recorded. It did not notice when an ordinary send had already taken a check "
               "along, so it could send a nearly empty command buffer once more. Now it does. Same checks, same "
               "results, nothing waits longer. Off: as before.",
               "RSX_ZCULL_HINT_COALESCE", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXGraphEngine.cpp fp_analysis_lookup (RSX_FP_ANALYSIS_CACHE): per-address cache of the fragment program analysis
    add_option(SEC_PC, "t_fpancache", "Remember analysed pixel shaders  (performance)",
               "Each time the game switches to another pixel shader the renderer read the whole shader again to find "
               "its length and the textures it uses. It now remembers that for the last 64 shader addresses and only "
               "checks that the shader's instructions are unchanged. Same result, same picture. Off: read every time, as before.",
               "RSX_FP_ANALYSIS_CACHE", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp r3_gen_map_t (RSX_EQ_SKIN_MEMO): EQ_SKIN cutout / skin-ID draw tables keep their entries across depth clears
    add_option(SEC_PC, "t_eqskinmemo", "Reuse the skin-fix draw lists between frames  (performance)",
               "The character-skin depth fixes keep a list of draws per frame and emptied it at every depth clear, so "
               "every frame rebuilt it from scratch. Entries are now kept and only marked as belonging to an older frame. "
               "The fixes see exactly the same lists. Off: emptied every frame, as before.",
               "RSX_EQ_SKIN_MEMO", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp vp_lookup (RSX_AA_VP_GEN_MEMO): DLSS/FSR draw hook skips the vertex-shader compare when the shader was not reloaded
    add_option(SEC_PC, "t_aavpmemo", "DLSS/FSR draw hook: skip the unchanged vertex-shader check  (performance)",
               "For every scene draw the DLSS/FSR motion tracking compared the whole vertex shader with the last one. "
               "The renderer now counts shader reloads; when none happened since the last draw, the last answer is reused "
               "without the compare. Same result. Off: compare on every draw, as before.",
               "RSX_AA_VP_GEN_MEMO", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKDraw.cpp RSX_TEX_RT_REUSE eligibility, VKProgramPipeline.cpp r2_push (RSX_TEXFLICKER_FIX, port of R2_TEXFLICKER_FIX)
    add_option(SEC_PC, "t_texflicker", "Texture flicker fix for the reuse / changed-texture switches",
               "Hardens two renderer switches. 'Reuse render-target textures between draws' (test switch) never reuses "
               "a multisampled image, whose full lookup brings in the newly drawn samples first. 'Send only changed "
               "textures per draw' keeps its own list of the textures changed since the last hand-over, so nothing "
               "else can clear it and leave a stale texture on a draw. Same picture. Off: the old checks.",
               "RSX_TEXFLICKER_FIX", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // vkutils/device.cpp + memory.cpp RSX_MEM_PRIORITY (VK_EXT_memory_priority: render targets in high-priority VRAM blocks; port of R2)
    add_option(SEC_PC, "t_mem_priority", "Fewer hitches when video memory is full",
               "When the game needs more video memory than the card has, Windows moves some of it to system memory and "
               "could pick the render targets drawn into every frame, so the frame stalled while they came back. On: "
               "render targets, depth buffers and the upscaler / frame-generation images are kept in high-priority video "
               "memory, so Windows moves textures first. Same picture. Does nothing on GPUs without VK_EXT_memory_priority. "
               "Off: all video memory at the same priority (old).",
               "RSX_MEM_PRIORITY", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKSplit2.h: the joining rsx::thread copies transform constants the stage-2 worker has not started (RSX_SPLIT2_STEAL)
    add_option(SEC_PC, "t_split2steal", "No waiting for the constants helper  (performance)",
               "The renderer hands each draw's shader constants to a helper thread to copy, but the game changes them "
               "again right after almost every draw, so the renderer mostly sat waiting for the helper to wake up and "
               "copy. On: the renderer copies whatever the helper has not started yet itself and only waits for the "
               "one copy already under way. Same data, same picture. Off: always wait for the helper (old). "
               "Does nothing with Renderer helper threads Off.",
               "RSX_SPLIT2_STEAL", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXGraphEngine.cpp null_fs_eligible: shared null fragment program for draws that write no colour (RSX_NULL_FS, RPCS3 PR #19786 idea)
    add_option(SEC_PC, "t_nullfs", "Skip pixel shading in shadow and depth-only passes  (performance, test)",
               "Shadow maps, the depth pre-pass and stencil light volumes are drawn with colour writes switched off, but "
               "the GPU still ran the game's pixel shader for every pixel of them, textures included. On: such draws use "
               "one shared empty pixel shader, so the GPU only computes depth. Draws whose shader can still cut pixels "
               "(alpha test, cut-out foliage, depth written by the shader) keep their own shader. Same picture expected; "
               "report missing or wrong shadows. Off: the game's shader always runs (old).",
               "RSX_NULL_FS", { {"Off  (old)", ""}, {"On  (faster)", "1"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp load_program_env: reuse the bound fragment env when its 32 bytes did not change (RSX_FENV_MEMO)
    add_option(SEC_PC, "t_fenvmemo", "Reuse unchanged pixel-shader settings  (performance, test)",
               "Before most draws the renderer wrote a small block of pixel-shader settings (fog, alpha test, pixel "
               "position) into video memory again, even when it was exactly the same as the block already in use. "
               "On: an identical block is not written again; the draw uses the copy it already has. Same picture. "
               "Off: written every time (old).",
               "RSX_FENV_MEMO", { {"Off  (old)", ""}, {"On  (faster)", "1"} }, 0, {}, "rpcs3");
    // RSXZCULL.h r3_recycle_alloc: reuse the report queue's freed blocks (RSX_ZCULL_RECYCLE)
    add_option(SEC_PC, "t_zcullrecycle", "Reuse occlusion report memory  (performance, test)",
               "The renderer keeps a queue of the game's visibility (occlusion) reports. Every time the queue ran empty "
               "its memory was handed back to Windows and requested again for the next report, hundreds of times a "
               "frame. On: that memory is kept and reused. Same reports, same picture. Off: freed and requested every time (old).",
               "RSX_ZCULL_RECYCLE", { {"Off  (old)", ""}, {"On  (faster)", "1"} }, 0, {}, "rpcs3");
    // RSXFIFO.cpp run_FIFO + port_fifo_direct.h: settings-only command packets written straight into the renderer state (RSX_FIFO_DIRECT)
    // default on since wip/r3-rsx-state (new key: a saved t_fifodirect= was the old default Off); RSX_FIFO_DIRECT_GUARD self-check
    add_option(SEC_PC, "t_fifodirect2", "Direct renderer command path  (performance, test)",
               "Most of the game's graphics command packets only store a setting. On: such a packet is written "
               "straight into the renderer's state in one step, and filler (NOP) words no longer send the renderer "
               "back to its main loop. Every other command takes the normal path, and one packet in 256 is checked "
               "against it (the direct path turns itself off if they ever differ). Off: every packet goes through "
               "the full command reader (old).",
               "RSX_FIFO_DIRECT", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // port_guest_kick.h: RSX label / report / REF / flip / GET-reached-PUT writes wake parked guest polls (RSX_LABEL_KICK,
    // default on since r3-rsx-wake; load_settings migrates files without labelkick_default=)
    add_option(SEC_PC, "t_labelkick", "Wake the game when the renderer signals  (performance, test)",
               "The game often waits for the renderer to reach a marker or finish its commands by checking in a "
               "loop, and after a short while it sleeps between checks. On: the renderer wakes those waits as soon "
               "as it writes the marker or runs out of commands, so the game does not sleep out its timer (up to "
               "~0.5 ms per wait). Off: the waits wake on their timer only (old).",
               "RSX_LABEL_KICK", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // nv406e.cpp R3_FRAME_LABEL_FAST (default 1 since 12-09 A/B; load_settings migrates files without framelabel_default=)
    add_option(SEC_PC, "t_framelabelfast", "Overlap game and renderer frames  (performance)",
               "At the end of each frame the game waits until the renderer has finished the previous frame. The port "
               "also waited for the graphics card to finish drawing it, so the game and the renderer mostly took turns. "
               "On: the renderer signals as soon as it has read the frame, so both work at the same time. "
               "Safe: keeps waiting while visibility results are still due. "
               "Off: old (about 20% slower in heavy scenes). If you see flickering lights or objects, try Safe or Off.",
               "R3_FRAME_LABEL_FAST", { {"On  (faster)", ""}, {"Safe", "2"}, {"Off  (old)", "0"} }, 0);
    // r3_hot.cpp occ_native_wait: the port's own occlusion waits park on the same wake (R3_OCC_WAIT_KICK)
    add_option(SEC_PC, "t_occwaitkick", "Wake occlusion waits when the result arrives  (performance, test)",
               "For lens flares the port waits for the renderer's visibility results itself. On: that wait wakes as "
               "soon as the result is written (with the setting above). Off: it checks again on a short timer, "
               "which can oversleep by half a millisecond or more on a busy CPU (old).",
               "R3_OCC_WAIT_KICK", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // ppu_loader.cpp ps3_indirect_call_impl: per-thread hit cache on the fast indirect-call path (PPU_ICALL_CACHE)
    add_option(SEC_PC, "t_icallcache", "Faster game function calls  (performance)",
               "The game code calls many of its functions through tables. On: each game thread remembers the "
               "functions it called recently instead of searching the whole function list every time. Same "
               "functions are called; only the search is skipped. Off: search every time (old).",
               "PPU_ICALL_CACHE", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // ppu_loader.cpp ppu_lookup_icall: 2-way per-thread indirect-call hit cache (PPU_ICALL_2WAY)
    add_option(SEC_PC, "t_icall2way", "Game function call cache with two slots  (performance)",
               "Each game thread remembers the functions it called recently. On: every cache slot holds two "
               "functions, so two often-used functions no longer push each other out and the long search runs "
               "less often. Same functions are called. Off: one function per slot (old).",
               "PPU_ICALL_2WAY", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // r2rsx_bridge.cpp / rsx_utils.h (RPCS3 #15991): small render targets unscaled above 1x
    // r2rsx_bridge.cpp (#33): approximate ZCULL counts by default on CPUs with fewer than 6 cores
    add_option(SEC_PC, "t_zcullapprox", "Audio stutter fix on 4-core CPUs (#33)",
               "Crackling / stuttering sound on CPUs with fewer than 6 cores. On: on such CPUs the light / flare "
               "visibility counts are estimated instead of waiting for the graphics card each frame (no effect on "
               "6+ cores). Off: exact counts on every CPU, as before.",
               "PORT_SCARCE_ZCULL_APPROX", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // r2rsx_bridge.cpp: RSX_ZCULL_COUNT=approx on every CPU (RPCS3 "ZCULL Accuracy: Approximate", #15928); A/B test, default off
    add_option(SEC_PC, "t_zcullcount", "Approximate visibility counts on every CPU (test)",
               "Test switch for a speed comparison. On: light / flare / object visibility counts are \"any pixel visible\" "
               "instead of exact pixel counts on every CPU, as RPCS3's ZCULL Accuracy: Approximate (relaxed order kept). "
               "Not exact: flares can show at full strength through wall gaps and fewer hidden objects are skipped. "
               "Off (default): exact counts.",
               "RSX_ZCULL_COUNT", { {"Off  (exact, default)", ""}, {"On  (approximate, test)", "approx"} }, 0, {}, "rpcs3");
    // stubs.cpp (#33): chapter-end fios wait escape (func_00922304 hook)
    // spu_channels.c spu_overlay_note_get: a small SPU DMA read looks up its source address instead of checking all 33 code entries (SPU_OVL_GET_FAST)
    add_option(SEC_PC, "t_ovlget_fast", "Faster SPU memory reads  (performance, test)",
               "Every time an SPU job reads memory (about 14,000 times a frame), the port checks whether the read "
               "brought in code it knows, by comparing it with all 33 known code blocks. Small reads are now looked up "
               "by address in a sorted list instead. Same result, less SPU time. Off: all 33 are checked, as before.",
               "SPU_OVL_GET_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_levelescape", "Mississippi freeze escape (#33)",
               "Black-screen freeze at the end of the Mississippi chapter. On: if the game's end-of-level wait makes "
               "no progress for 10 seconds, the game moves on to the next chapter. Off: it waits forever, as before.",
               "R3_LEVELEND_ESCAPE", { {"On  (fix, 10 s)", ""}, {"Off  (old)", "0"} }, 0);
    // r3_patches.cpp r3_car_dt_tick (pool 0x005F43D8, func_005F43E8)
    add_option(SEC_PC, "t_cardt", "Vehicle bounce speed fix  (above 30 fps)",
               "Trucks, cars and other vehicles that drive along a set path bounce and sway on their springs with a "
               "fixed 1/30 s step every frame, so above 30 fps that motion ran faster than real time (twice as fast "
               "at 60). On: the step follows the frame time. Off: the old fixed step. No change at 30 fps.",
               "R3_CAR_DT_FIX", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // r3_patches.cpp r3_phys_dt_tick + tools/hooks/spu/igjob_00D70E00.json (SPU job igPhysDestruction)
    add_option(SEC_PC, "t_physdt", "Debris physics speed fix  (above 30 fps)",
               "Pieces of destroyed objects (debris, breakables) are simulated on the SPU with a fixed 1/30 s step "
               "every frame, so above 30 fps they flew, fell and came to rest faster than real time (twice as fast "
               "at 60). On: the step follows the frame time. Off: the old fixed step. No change at 30 fps.",
               "R3_PHYS_DT_FIX", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    add_option(SEC_PC, "t_scalemin", "Lines on the ground fix",
               "Black lines on the ground and noise lines at the bottom / right edge above 1x render resolution. "
               "On: the game's small helper images (240 pixels or less) stay at the PS3 size, as RPCS3 advises. "
               "Off: the old threshold (16 pixels; the lines can come back).",
               "RSX_SCALE_MIN_DIM", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_scalematch", "Lines fix: matching pixel positions",
               "Goes with the lines fix: shader pixel positions and light / flare visibility counts use the same "
               "\"is this image scaled\" rule as the images themselves. Off: the old rule (height only).",
               "RSX_SCALE_MATCH", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // r2rsx_bridge.cpp apply_launcher_overrides: render scale x 1280/960 so the 960 x 704 3D scene reaches the output width
    add_option(SEC_PC, "t_scenefit", "Full-width 3D picture  (sharper, costs GPU time)",
               "Resistance 3 draws its 3D scene at 960 x 704 (3/4 of the width) and stretches it to 16:9, so at Render "
               "resolution 2560 x 1440 the 3D picture (and the DLSS / FSR output) was only 1920 pixels wide and looked "
               "softer than the screen. On: the scene is drawn wide enough to fill the chosen resolution (2560 x 1440: "
               "2640 x 1936, scaled down to the screen); about 1.8x the GPU work and more video memory. "
                              "Off: 3D scene at 3/4 of the width (old).",
               "R3_RES_SCENE_FIT", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKRenderTargets.cpp (RPCS3 #17416 / #16548)
    add_option(SEC_PC, "t_surftrim", "Video memory growth fix",
               "Video memory kept growing at high render resolutions. On: old render targets that nothing used for "
               "60 frames and that newer ones have fully drawn over are released once render targets use more than "
               "a quarter of video memory. Off: they are all kept, as before.",
               "RSX_SURFACE_TRIM", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKRecordThread.cpp / VKSplit2.h / VKR2Upscaler.cpp: RSX_RECORD_THREAD, RSX_SPLIT2 and RSX_PIPE_SPLIT default to
    // RSX_HELPER_THREADS (unset = on); each still wins when set by hand
    add_option(SEC_PC, "t_helperthreads", "Renderer helper threads  (frame rate)",
               "The graphics thread hands its Vulkan command recording and per-draw constant work to helper threads "
               "(as in Resistance 2). In busy scenes the graphics thread is the bottleneck, so this raises the frame "
               "rate on CPUs with 6 or more cores. Turn it off if you see flicker, missing objects or crashes. "
               "Off: everything on the graphics thread, as before.",
               "RSX_HELPER_THREADS", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2PcExtras.cpp r2pc_reflex_skip / VKR2FrameGen.cpp (game-thread waits measured in r3_pcextra.cpp)
    add_option(SEC_PC, "t_reflex_auto", "Skip Reflex wait when the game already waits  (frame rate)",
               "With Reflex on, the game thread was also put to sleep before each frame even when it then waited for "
               "the graphics thread anyway, losing up to several ms a frame. On: that sleep is skipped while the game "
               "thread already waits 2 ms or more a frame. Off: always sleep, as before.",
               "R3_REFLEX_SLEEP_AUTO", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXZCULL.cpp RSX_OCC_PRECISE
    add_option(SEC_PC, "t_occ_precise_hot", "Send awaited visibility checks sooner  (frame rate)",
               "Visibility checks (light flares, occlusion) that the game recently waited for are sent to the GPU "
               "straight away instead of waiting their turn, so the game waits less. Same picture. Off: as before.",
               "RSX_OCC_PRECISE_HOT", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXZCULL.cpp find_query / r2_pop_retired
    add_option(SEC_PC, "t_zcull_find", "Faster occlusion checks  (performance)",
               "The graphics thread no longer searches the whole list of pending visibility checks when the answer "
               "is already known. Same picture. Off: the old search.",
               "RSX_ZCULL_FIND_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_zcull_retire", "Faster occlusion clean-up  (performance)",
               "Finished visibility checks are removed from the front of the list instead of moving the whole list "
               "each time. Same picture. Off: the old way.",
               "RSX_ZCULL_RETIRE_FAST", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp release_GCM_label RSX_HOSTLABEL_SYNC (drain the offloader before the host-label submit)
    add_option(SEC_PC, "t_waitflush", "Freeze fix: GPU helper-thread deadlock",
               "With Multithreaded RSX and Host GPU Labels on, the game could freeze for good (sound may go on). "
               "A host-label update was handed to the GPU helper thread behind a memory copy that hit renderer-"
               "watched memory; the renderer then waited for the label while the helper thread waited for the "
               "renderer. On: the renderer lets the helper thread finish its queue before handing over the label, "
               "as it already does for every other GPU submit. Off: the old behaviour (as RPCS3).",
               "RSX_HOSTLABEL_SYNC", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // r2rsx_bridge.cpp R2_HOST_LABELS -> g_cfg.video.host_label_synchronization (R3 label-0x41 frame-fence A/B)
    add_option(SEC_PC, "t_hostlabels", "Host GPU labels  (test)",
               "At the end of each frame the game waits for a marker the graphics chip writes. Normally the renderer "
               "waits for the GPU to go idle and then writes the marker itself. On: the GPU writes the marker, so the "
               "renderer can keep going (RPCS3's \"Allow Host GPU Labels\"; needs a GPU with VK_EXT_external_memory_host, "
               "the log says if it took effect). Off: as before.",
               "R2_HOST_LABELS", { {"Off  (old)", ""}, {"On  (test)", "1"} }, 0);
    // VKTextureCache.cpp texpool_lock RSX_TEXPOOL_LOCK (cached image pool changed only under m_cached_pool_lock)
    add_option(SEC_PC, "t_texpool_lock", "Crash fix: texture pool when video memory is full",
               "The game could crash (in the \"Vulkan Driver Manager\" thread) when video memory ran low. The renderer "
               "keeps a pool of spare texture images that the GPU helper thread refills whenever the GPU finishes a "
               "frame, while the renderer empties it when video memory is short; emptying it skipped the pool's lock, "
               "so both could change it at once and corrupt it. On: every change to the pool takes its lock. "
               "Off: the old behaviour (as RPCS3).",
               "RSX_TEXPOOL_LOCK", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKPresent.cpp port_subopt_rebuild R3_SUBOPT_KEEP (VK_SUBOPTIMAL_KHR with an unchanged window: no swapchain rebuild)
    add_option(SEC_PC, "t_subopt_keep", "Keep presenting when a notification or overlay appears",
               "When Windows shows a notification, the volume overlay or another overlay, the graphics driver can report "
               "the window picture as no longer ideal although its size has not changed. The renderer then rebuilt the "
               "window picture, which waits for the graphics card (a hitch). On: it keeps presenting and rebuilds only when "
               "the window size changed, or if the report lasts 240 frames in a row. Off: the old behaviour (as RPCS3).",
               "R3_SUBOPT_KEEP", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // texture_cache.h upload_texture RSX_TEX_SLOT_MEMO: repeat texture units answered from the texture search memo entry
    add_option(SEC_PC, "t_tex_slot_memo", "Faster repeated texture lookups  (performance)",
               "Busy scenes look up about 1,500 textures a frame, mostly the same ones again. Each lookup worked out the "
               "texture's size and layout from its settings before checking the texture cache. On: when a texture unit "
               "has exactly the same settings as an earlier lookup, and that texture has not been changed, moved or "
               "re-protected since, the earlier answer is reused. Same textures, same picture. Off: the full lookup "
               "every time (old).",
               "RSX_TEX_SLOT_MEMO", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // VKCompute.cpp r2_cs_prewarm_begin (RSX_CS_PREWARM): texture-path compute programs built on a worker at start-up
    add_option(SEC_PC, "t_cs_prewarm", "Prepare texture converters at start-up  (smoothness)",
               "The renderer converts some textures and depth buffers on the graphics card with small helper programs. "
               "Each one was prepared the first time it was needed, in the middle of a frame, which added up to about "
               "10-30 ms to that frame. On: all of them are prepared in the background while the game starts. Same "
               "programs, same picture. Off: prepared on first use (old).",
               "RSX_CS_PREWARM", { {"On  (smoother)", ""}, {"Off  (old)", "0"} }, 0);
    // VKCompute.cpp r2_prewarm_compute (RSX_PASS_PREWARM): SSAO / CACAO, upscaler helper, pre-filter, bloom, FG, aim-blur passes and overlay shaders built on a worker
    add_option(SEC_PC, "t_pass_prewarm", "Prepare effect passes at start-up  (smoothness)",
               "Ambient occlusion, the upscaler's helper passes (effect mask, motion blur, stability checks), the downsample "
               "pre-filter, native bloom, frame generation, aim blur (PC fast) and the overlay shaders run "
               "small programs on the graphics card. Each one was prepared the first time it ran, usually on the first "
               "frame of gameplay, which made that frame tens of milliseconds long. On: they are prepared in the "
               "background while the game starts. Same programs, same picture. Off: prepared on first use (old).",
               "RSX_PASS_PREWARM", { {"On  (smoother)", ""}, {"Off  (old)", "0"} }, 0);
    // VKR2Upscaler.cpp hook_pre_resolve: the camera vote's matrix extractions shared with a helper thread, also with object motion off (RSX_VOTE_OFFLOAD, port of R2_VOTE_OFFLOAD)
    add_option(SEC_PC, "t_voteoffload", "Camera-motion maths on a helper thread  (performance)",
               "With DLSS / FSR / XeSS on, once a frame the renderer works out how the camera moved from the shapes it "
               "drew. With object motion vectors off (the default) the renderer did all of that maths itself; now a "
               "helper thread takes about half of it, and the two share it evenly. Same results, same picture. Only "
               "matters with an upscaler on. Off: as before.",
               "RSX_VOTE_OFFLOAD", { {"On  (faster)", ""}, {"Off  (old behaviour)", "0"} }, 0);
    // VKHelpers.cpp / VKDraw.cpp / VKRenderPass.cpp: RSX_QUERY_INPASS (port of R2 3bdba86 + 1258647)
    add_option(SEC_PC, "t_query_inpass", "Fewer render pass breaks at visibility tests  (GPU speed)",
               "Strict rendering also ended the GPU's render pass at every visibility (occlusion) test, "
               "hundreds of times per frame in busy scenes, which costs most at high resolution scale. That is "
               "a workaround for one mobile driver, not an accuracy setting. On: tests run inside the open pass "
               "(as RPCS3); each test is closed and resumed at a pass end, as the GPU rules require. Same "
               "picture, same visibility counts. Off: the old pass breaks.",
               "RSX_QUERY_INPASS", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // VKGSRender.cpp memo2 2048x2 + ProgramStateCache.h ucode MRUs 1024/256 (RSX_PIPE_MEMO_BIG)
    add_option(SEC_PC, "t_pipe_memo_big", "Larger pipeline lookup memory  (performance)",
               "Busy frames use several hundred different shader and render-state combinations. The memory that skips the "
               "full pipeline search after a shader switch had 512 single slots, so combinations kept pushing each other "
               "out. On: 4,096 slots in pairs, and larger shader lookup tables. Same pipelines, same picture; about 5 MB "
               "more memory. Off: the old sizes.",
               "RSX_PIPE_MEMO_BIG", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0);
    // RSXThread.cpp R2_ZCULL_EXACTFAST (deferred labels with relaxed ZCULL)
    add_option(SEC_PC, "t_zcull_exactfast", "Visibility checks: exact without the slowdown  (stops popping)",
               "The renderer tells the game it has finished a batch of drawing only once the visibility results "
               "from that batch are in, so the game never reads last frame's results and objects stop popping in and "
               "out. It only waits for the graphics card when the game itself waits for such a batch, so it costs "
               "almost no speed. Off: the old fast mode (objects can pop for a frame).",
               "R2_ZCULL_EXACTFAST", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // vkutils/device.cpp (patch): RSX_VK_PUSH_DESC, on since 0.3.0 (RPCS3 #19384 idea)
    add_option(SEC_PC, "t_pushdesc", "Cheaper texture binding per draw  (performance)",
               "The renderer hands each draw's textures to the GPU driver directly instead of first filling a "
               "descriptor set from a pool. On since 0.3.0; same picture. Off: the pool, as in older versions "
               "(try it if you see wrong or flickering textures).",
               "RSX_VK_PUSH_DESC", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // r3_hot.cpp occ_flare_hold (opt-in in the game, on in this test build)
    add_option(SEC_PC, "t_flarehold", "Lens flare flicker fix",
               "Far lens flares and light glows (for example the green flare of the Chimera tower in Chapter 4) "
               "flickered on and off. On: a light that was visible stays visible for up to 12 frames when its "
               "visibility check briefly says hidden. A light that really goes behind a wall then fades a fraction "
               "of a second later. Short: 4 frames. Off: the old behaviour.",
               "R3_OCC_FLARE_HOLD", { {"On  (fix, 12 frames)", "12"}, {"Short  (4 frames)", "4"}, {"Off  (old)", ""} }, 0);
    // r3_hot.cpp occ_flare_hold, R3_OCC_FLARE_SMOOTH (needs the flicker fix above)
    add_option(SEC_PC, "t_flaresmooth", "Lens flare pulsing fix",
               "Goes with the Lens flare flicker fix (needs it On). Big light flares (for example the green streak and "
               "ring of the Terraformer beam in Haven) still blinked, probably because their visibility count only dropped low "
               "instead of to zero. On: a dip keeps the last bright value and fades it out over the hold time. Off: "
               "the flicker fix alone.",
               "R3_OCC_FLARE_SMOOTH", { {"On  (fix)", "1"}, {"Off  (old)", ""} }, 0);
    // r3_hot.cpp occ_flare_hold, R3_OCC_FLARE_AVG (fa_sample; window from VKR2Upscaler.cpp r2aa_jitter_cycle)
    add_option(SEC_PC, "t_flareavg", "Lens flare flicker fix (upscaler jitter)",
               "With DLSS / FSR / XeSS the camera moves by a fraction of a pixel every frame. A small, far or half-hidden "
               "light (or one at the edge of the screen) then covers a different number of pixels in each frame, so its "
               "flare flickered or pulsed. On: each light's visibility is averaged over one full jitter cycle, so it stays "
               "steady. A light that really goes behind a wall fades out over a fraction of a second. Replaces the two "
               "flare fixes above while an upscaler is on. Off: the old behaviour.",
               "R3_OCC_FLARE_AVG", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // r3_hot.cpp occ_flare_hold -> fr_average, R3_OCC_FLARE_RATIO (light record vis/ref probes, func_0075F370)
    add_option(SEC_PC, "t_flareratio", "Lens flare brightness flicker fix (upscaler jitter)",
               "Goes with the Lens flare flicker fix (needs it On). A flare's brightness comes from two more visibility checks "
               "per light (how much of the light is visible compared with its full size). Those were not averaged, so with "
               "DLSS / FSR / XeSS the flare could still pulse brighter and dimmer while staying on. On: both checks are "
               "averaged over the same jitter cycle, so the brightness stays steady. Off: the old behaviour.",
               "R3_OCC_FLARE_RATIO", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // r3_hot.cpp occ_nw_step / occ_nw_prev, R3_OCC_NOWAIT + R3_OCC_NOWAIT_LATE (port of R2_OCC_NOWAIT_LATE=glare)
    add_option(SEC_PC, "t_occnowait", "Occlusion no-wait  (experimental, off)",
               "When a visibility check comes back late, the game waits for it, which can stall a frame. On: it does not "
               "wait; late checks reuse each object's last result and lens flares keep their last brightness (or stay off), "
               "and the next frame catches up once. Glare: every object is drawn and only lights reuse their last result "
               "(the Resistance 2 setting). Turns the lens flare flicker fix off while on, and saves nothing when the "
               "graphics card is the bottleneck. Off: the game's own wait (exact).",
               "R3_OCC_NOWAIT", { {"Off  (exact, default)", ""}, {"On", "1"}, {"On, glare", "glare"} }, 0);
    // r3_hot.cpp occ_nw_step, R3_OCC_NOWAIT_SLOW_MS (port of R2_OCC_NOWAIT_SLOW_MS)
    add_option(SEC_PC, "t_occnowaitslow", "Occlusion no-wait auto-off  (needs the option above)",
               "With occlusion no-wait on, if its catch-up keeps taking 25 ms or more (the graphics card is a whole frame "
               "behind), it saves nothing, so it turns itself off. Never: it stays on.",
               "R3_OCC_NOWAIT_SLOW_MS", { {"On  (fix, 25 ms)", ""}, {"Never", "0"} }, 0);
    // VKQueryPool.cpp allocate_query, R3_QUERY_FRESH (port of R2_QUERY_FRESH)
    add_option(SEC_PC, "t_query_fresh", "Flicker fix: fresh visibility-check slots",
               "The graphics code reused a visibility-check slot without clearing it, so a check could read the old "
               "result of another object: lens flares and objects could flash or vanish for a frame. On: a slot is "
               "only reused after it was cleared. Off: the old behaviour.",
               "R3_QUERY_FRESH", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // spu_channels.c semfix_wait_cap_us, R3_SEMFIX_CIRC_SEED
    add_option(SEC_PC, "t_semfixseed", "Aim blur freeze, first of the session",
               "When you aim down the sights, the graphics chip waits for the aim-blur job, and sometimes that job only "
               "runs after the graphics chip moves on: the first time in a session this froze the game for about 0.2 s "
               "(seen on the boat), later times were short. On: the short wait is used from the start, once a few aims "
               "worked normally. Off: the old way (learned only after the first freeze).",
               "R3_SEMFIX_CIRC_SEED", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // VKRenderTargets.cpp render_target::memory_barrier / can_collapse_surface (issue #50)
    add_option(SEC_PC, "t_inheritcycle", "Overlapping render targets crash  (#50)",
               "Two overlapping graphics images could each wait for a copy from the other, and preparing one then "
               "looped between the two until the game crashed (stack overflow). On: that loop is broken and the copy "
               "that waits on itself is skipped. Off: the old code.",
               "RSX_INHERIT_CYCLE_GUARD", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp load_program_env: no #43 nearer window for redraws of cut-out (alpha-tested) depth passes
    add_option(SEC_PC, "t_eqcutout", "Flat grass drawn as blocks fix",
               "Ground grass and other cut-out cards near the camera showed as solid squares. The game draws them "
               "first with the see-through parts cut away, then paints them again only where that first pass left "
               "its depth. The character-neck fix (#43) also let that second pass paint pixels slightly nearer than "
               "the stored depth, and a card lying just above the ground then painted its whole square. On: cut-out "
               "surfaces are repainted exactly where the first pass drew them. Off: the old way.",
               "RSX_EQ_SKIN_CUTOUT", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKGSRender.cpp r3_cut_loose_key: the cut-out fix above also recognises repaints whose buffers moved
    add_option(SEC_PC, "t_eqcutloose", "Grass blocks fix  (moved buffers)",
               "The grass-blocks fix above only recognised a repaint when it used the very same vertex and index "
               "buffers as the first pass, but the game rebuilds grass in a ring buffer between the two passes, so "
               "near grass still showed as squares. On: a repaint with the same shape of geometry also counts. "
               "Off: exact buffers only (needs the fix above On).",
               "RSX_EQ_CUTOUT_LOOSE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // GLSLCommon.cpp insert_rop / VKFragmentProgram.cpp owner buffer: the 5% window only over skinned pre-pass depth
    add_option(SEC_PC, "t_eqnearowned", "Grass blocks fix  (owner check)",
               "Near grass cards were painted as solid squares: the 5% 'nearer' depth window for animated meshes also "
               "let a grass card's see-through part paint over the ground right behind it. On: the window only applies "
               "where the stored depth was written by an animated mesh's first pass (the ground never is). "
               "Off: old behaviour.",
               "RSX_EQ_NEAR_OWNED", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXFIFO.cpp: idle-puller / JUMP GET stores drain the R3_RSX_MT texture jobs like publish_get does
    add_option(SEC_PC, "t_mtdrainidle", "Texture copy finish before idle  (threaded RSX)",
               "With the threaded graphics thread on, big texture copies (the sharpest mip level) run on a helper "
               "thread. When the graphics thread went idle by two side paths, it told the game it was done before "
               "those copies had read the texture, so the game could reuse that memory and the copy took wrong "
               "pixels (squares or hard-edged sprites up close). On: those paths wait for the copies first. Off: old.",
               "RSX_MT_DRAIN_IDLE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXOffload.cpp: Offloader idle poll only after real jobs; 30 us below 8 logical CPUs (#33)
    add_option(SEC_PC, "t_offloadspin", "Less idle spinning on 4-core CPUs  (frame rate)",
               "A renderer helper thread kept a CPU core busy while it waited for work: 200 microseconds after each "
               "job, and again every millisecond with no work at all. On a 4-core CPU that took up to half a core "
               "from the graphics thread and the game. On: it only waits busily right after real work, and only "
               "30 microseconds on CPUs with fewer than 8 threads. Off: old behaviour.",
               "R3_OFFLOAD_SPINFIX", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp: om_classify per-candidate work cached once per frame (R2_OBJMV_CACHE), identical results
    add_option(SEC_PC, "t_objmv_cache", "Faster DLSS motion analysis  (frame rate)",
               "With DLSS / FSR the renderer works out which objects moved by comparing each draw with last frame's "
               "copies of the same object. It recomputed every copy's screen position and looked it up again for every "
               "comparison. On: each copy's screen position and the list of copies are worked out once per frame. "
               "Exactly the same results, less renderer-helper time in busy scenes. Off: old behaviour.",
               "R2_OBJMV_CACHE", { {"On  (faster)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2FrameGen.cpp fg_decide: R3_DLSS_FG_SCENE_HOLD (pfg_scene_hold_step, ported from R2)
    add_option(SEC_PC, "t_fgscenehold", "Frame Generation: no stutter when a frame loses its 3D scene",
               "When the upscaler has to skip a frame (the game replaced its scene images first, which happens in in-engine "
               "cutscenes and level transitions), DLSS Frame Generation was switched off and on again, which drops "
               "presents and shows as a hitch with repeated frames. On: up to 30 such frames right after generated ones keep "
               "Frame Generation on as reset frames (the whole game image, no generated motion across the gap); menus, movies "
               "and loading screens still pause it. DLSS-G only (FSR 3 already has its own hold). Off: old behaviour.",
               "R3_DLSS_FG_SCENE_HOLD", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2FrameGen.cpp r2fg_cut_reset: R3_DLSS_FG_CUT_RESET default 2 (as R2)
    add_option(SEC_PC, "t_fgcutreset", "Frame Generation: reset on every held camera cut",
               "When the camera cuts but the upscaler keeps its history for a few frames (it only resets after checking "
               "depth), Frame Generation could still blend the frames before and after the cut into a double image. "
               "On: Frame Generation resets at once on every such cut (as in Resistance 2). Off: only on cuts whose "
               "camera motion could not be measured (old).",
               "R3_DLSS_FG_CUT_RESET", { {"On  (fix)", ""}, {"Off  (old)", "1"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp: R2 0.3.1.1 door / foliage motion-vector fixes ported (RSX_DLSS_OBJMV_COND, _DEFER_HOLD_HIST,
    // _DEFORM_WARM, 3072 slots)
    add_option(SEC_PC, "t_fgdoorcond", "Frame Generation: own motion for doors (occlusion-tested objects)",
               "Moving objects the game draws only if they pass its visibility check (doors, props) got the camera's motion "
               "instead of their own, so Frame Generation and DLSS ghosted them (Resistance 2 fix). Needs Object motion "
               "vectors on. Off: old behaviour.",
               "RSX_DLSS_OBJMV_COND", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_fgholdhist", "Frame Generation: own motion for objects moving every other frame",
               "Objects the game animates at 30 Hz (doors, machinery) lost their motion history on their still frames, so "
               "each move got the camera's motion and ghosted (Resistance 2 fix; now also with RSX_AA_OBJMV_DEFER=0). Needs Object "
               "motion vectors on. Off: old behaviour.",
               "RSX_AA_OBJMV_DEFER_HOLD_HIST", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_fgdeformwarm", "Frame Generation: own motion for swaying foliage",
               "Foliage whose shape the game rewrites only now and then had no previous copy when it started to sway, so it "
               "got the camera's motion and smeared (Resistance 2 fix). Needs Object motion vectors on. Off: old behaviour.",
               "RSX_DLSS_OBJMV_DEFORM_WARM", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp om_classify (indexed branch): RSX_DLSS_OBJMV_SKIN_XFORM (ported from R2 46b55c2)
    add_option(SEC_PC, "t_objmv_skin_xform", "Frame generation: weapon / character ghosting fix  (own motion)",
               "The first-person weapon and arms (bob, sway, aim) and characters moved without a new pose that frame got "
               "the camera's motion, so frame generation left ghosts around them (Resistance 2 fix). On: their own motion. "
               "Off: old behaviour. The picture itself is the same.",
               "RSX_DLSS_OBJMV_SKIN_XFORM", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp om_nearest_xform: RSX_DLSS_OBJMV_NEAREST_PAIR (ported from R2 ff6c29b / df5a6eb)
    add_option(SEC_PC, "t_objmv_nearest_pair", "Frame generation: same-type enemy ghosting fix  (nearest copy)",
               "Enemies of the same type were matched with last frame by the order the game drew them, so one could "
               "take another's motion. On: each is matched with last frame's copy at its own position when that is "
               "unambiguous (Resistance 2 fix). Off: old behaviour. The picture itself is the same.",
               "RSX_DLSS_OBJMV_NEAREST_PAIR", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp om1_make_vs: restore the output registers between the two vertex-program runs (ported from R2 2c670f2)
    add_option(SEC_PC, "t_objmv_vs_reset", "Moving-object motion fix  (clean second shader run)",
               "With DLSS / FSR object motion, moving and bending objects (grass, characters) are drawn with a copy of "
               "their shader that also works out where they were last frame. The real run started with leftovers from "
               "last frame's run, so values the shader writes only sometimes could be last frame's. On: the real run "
               "starts clean, as on PS3 (Resistance 2 fix). Off: the old copy.",
               "R3_OBJMV_VS_RESET", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2FrameGen.cpp fg_decide / VKR2FrameGenLogic.h pfg_base_step (ported from R2 0b608c7)
    add_option(SEC_PC, "t_fg_base_gate", "Frame Generation: wait for a steady frame rate after loading",
               "Right after a checkpoint loads the game runs slowly and hitches for a few seconds. Frame Generation "
               "made in-between frames from real frames far apart in time, and far-away characters and objects "
               "could vanish for a moment. On: after a loading screen, Frame Generation waits until the frame rate "
               "is steady (or 3 seconds without big hitches), and never blends across a long hitch "
               "(it starts fresh instead), as NVIDIA's guide asks. Off: the old behaviour.",
               "R3_DLSS_FG_BASE_GATE", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2FrameGen.cpp r2fg_copy_pass flags 1/32: RSX_DLSS_MV_DILATE (ported from R2 ddbc08c / e52d136 / 33bf243)
    add_option(SEC_PC, "t_fg_mvdilate", "Frame Generation: grass and thin edges ghosting fix  (dilated motion)",
               "Thin grass blades, branches and object outlines got the motion of the ground or wall behind them at their "
               "edges, so DLSS Frame Generation smeared them. On: at depth edges the motion of the nearest pixel around is "
               "used, as NVIDIA's guide recommends (Resistance 2 fix). Every pixel: the same everywhere. Off: old behaviour. "
               "FSR 3 is not affected. The picture itself is the same.",
               "RSX_DLSS_MV_DILATE", { {"On  (fix)", ""}, {"Every pixel", "2"}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2FrameGen.cpp fg_decide: FG_LOWBASE_NOTICE (pfg_lowbase_step)
    add_option(SEC_PC, "t_fg_lowbase_notice", "Frame Generation: tip when the real frame rate is too low",
               "Frame generation looks worse and adds more lag when the game itself renders under about 45 fps. "
               "On: if the real (rendered) frame rate stays under 45 fps for about 3 seconds with frame generation "
               "on, one short on-screen tip suggests a lower preset (at most once every 5 minutes; frame "
               "generation is never turned off for you). Off: no tip.",
               "FG_LOWBASE_NOTICE", { {"On", ""}, {"Off", "0"} }, 0, {}, "rpcs3");
    // VKR2FrameGen.cpp fg_create_swapchain / fg_destroy_swapchain: R3_DLSS_FG_RECREATE_OFF (R2 parity)
    add_option(SEC_PC, "t_fg_recreate_off", "Frame Generation: off while the window or display mode changes",
               "NVIDIA's DLSS Frame Generation guide asks games to switch it off before the swapchain is rebuilt "
               "(window resize, fullscreen or HDR switch); it was left on. On: DLSS Frame Generation is switched off "
               "for the rebuild and back on with the next frame. Off: the old behaviour.",
               "R3_DLSS_FG_RECREATE_OFF", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2FrameGen.cpp fg_create_swapchain / fg_present + VKPresent.cpp port_subopt_rebuild: R3_DLSS_FG_VSYNC_RECHECK (R2 parity)
    add_option(SEC_PC, "t_fg_vsync_recheck", "Frame Generation: keep V-Sync when the driver reports it late",
               "DLSS Frame Generation asked once, at start-up, whether it can run with V-Sync; the driver can answer "
               "'no' that early, and V-Sync was then replaced by tearing for the whole session. On: it asks again when "
               "the swapchain is made and once Frame Generation runs, and restores V-Sync if it is available (Resistance 2 fix). "
               "Off: the old behaviour. FSR 3 is not affected.",
               "R3_DLSS_FG_VSYNC_RECHECK", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // port_display_sync.h pds_below_min_real: refresh / k within 2% of the 30 fps minimum (PORT_PACING_REFRESH_TOL)
    add_option(SEC_PC, "t_pacing_tol", "Steady 30 fps step-down on 60 Hz screens",
               "On a screen without working G-Sync / FreeSync, a PC that can't hold 60 fps is stepped down to a steady "
               "30 (each frame two refreshes). The screen's measured refresh rate wanders a little (59.9 instead of 60), "
               "so 30 came out a hair under 30 and was refused: the game flipped back to 60 after each step-down, "
               "switching between 60 and 30 every few seconds (uneven game steps). On: a "
               "refresh within 2% counts. Off: the old check.",
               "PORT_PACING_REFRESH_TOL", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // cellAudio.c / audio_limit.h: the output limiter's gain stays continuous (AUDIO_LIMIT_SMOOTH)
    add_option(SEC_PC, "t_audio_limit_smooth", "Audio crackle fix: smooth loudness limiter",
               "In loud scenes (explosions, a movie's bass, surround sound folded into stereo) the volume limiter "
               "turned the sound down in a jump at the start of each 5 ms block, again and again while it was "
               "working: a train of clicks that sounds like crackle. On: the volume glides down and up smoothly "
               "(one short step only where a loud sound starts suddenly) and nothing clips. Off: the old jumps.",
               "AUDIO_LIMIT_SMOOTH", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // cpu_profile.inc PORT_MAIN_PRIO: the main guest thread at the RSX thread's priority (>= 8 logical CPUs)
    // VKR2Upscaler.cpp om_lane_kick: RSX_LANE_PRIO (the objmv helper lane raised to rsx::thread's priority while it has work)
    add_option(SEC_PC, "t_laneprio", "Faster busy scenes: graphics helper priority  (performance)",
               "The graphics thread hands each object's motion-vector work to a helper thread and waits for it. The helper "
               "ran at normal priority, below the game's own threads, so in busy scenes (thousands of draws a frame) "
               "it could be pushed off its core while the graphics thread sat waiting for it. On: the helper is "
               "raised to the graphics thread's priority (above normal) while it has work, on processors with 8 or more threads. Off: normal priority, as before.",
               "RSX_LANE_PRIO", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Upscaler.cpp om_lane_join_slow: RSX_LANE_STEAL (a join runs a lane job the helper has not started)
    add_option(SEC_PC, "t_lanesteal", "Faster busy scenes: no waiting for an idle helper  (performance)",
               "Before each draw the graphics thread waits for the helper thread's motion-vector work on it. When the "
               "helper had not even started (asleep, waking up, or pushed off its core), the graphics thread spun "
               "until it did. On: it does the work itself in that case (the same work, the same result). Off: it "
               "always waits, as before.",
               "RSX_LANE_STEAL", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_mainprio", "Main game thread priority  (performance)",
               "On processors with 8 or more threads the graphics thread and the game's helper threads already run "
               "at a raised Windows priority, but the main game thread, which every frame waits on, did not, so "
               "on 8 to 12 thread processors it could lose its core to the helpers for a moment. On: the main "
               "thread gets the same raised priority as the graphics thread (never above it), and while it waits "
               "for a helper it still lets that helper run. Off: normal priority, as before.",
               "PORT_MAIN_PRIO", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0);
    // rsx_null_backend.c / rsx_d3d12_backend.c: SetThreadExecutionState keep-awake request (PORT_KEEP_AWAKE)
    add_option(SEC_PC, "t_keepawake", "Keep the PC awake while playing",
               "Windows is told the game is in use, so the PC does not go to sleep and the screen does not turn off during cutscenes or while playing with a controller only. Cleared when the game closes. Off: Windows' own sleep and screen timers apply while the game runs.",
               "PORT_KEEP_AWAKE", { {"On", ""}, {"Off", "0"} }, 0);
    // VKDraw.cpp RSX_TEX_RT_REUSE self-check: compare clamp bounds only when clamping is on
    add_option(SEC_PC, "t_rtrcmpexact", "Render-target reuse check fix",
               "The self-check of 'Reuse render-target textures between draws' compared two unused, never-written numbers and could "
               "report a false MISMATCH, turning the speed-up off for the rest of the session. On: only the numbers "
               "that are used are compared. Off: old check.",
               "RSX_TEX_RT_REUSE_CMP_EXACT", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXFIFO.cpp return capture: a JUMP/CALL-looking word only counts as a re-link when its target is near PUT
    add_option(SEC_PC, "t_fiforelink", "Explosion black block fix  (command buffer)",
               "A data word in the graphics command buffer was taken for a jump to another command list; the graphics "
               "thread then read garbage, gave up and skipped a whole block of commands (a black rectangle in an "
               "explosion in Haven). On: such a word only counts as a jump when it points near the commands the game "
               "is writing. Off: the old way.",
               "RSX_FIFO_RELINK_NEAR", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Gfx.cpp r2gx_bind: shadow-map overlap guard for half-size effect and 4-sample targets too (shared with R2)
    add_option(SEC_PC, "t_fxsmapall", "Effects over shadow-map memory fix",
               "The game reuses the memory of its shadow maps for effect pictures. Only the quarter-size ones were kept "
               "at normal size there; enlarged half-size effect and anti-aliased pictures could cover a shadow map and "
               "show as black blocks (explosions, dark patches). On: those keep the normal size too. Off: the old way.",
               "RSX_FX_SMAP_ALL", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKR2Gfx.cpp RSX_FX_SMAP_SURF: every scaled surface of a half-size / 4-sample bind checked (issue #41, shared with R2)
    add_option(SEC_PC, "t_fxsmapsurf", "Dark bodies fix 2  (all surfaces)",
               "Dead bodies or the gun still nearly black with the two fixes above on. They only checked the first colour "
               "image of an enlarged effect or anti-aliased pass for shared shadow-map memory. On: the pass's depth "
               "buffer and every colour image are checked too. Off: the old check.",
               "RSX_FX_SMAP_SURF", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_a2csoft", "Grass squares fix  (soft see-through edges)",
               "Ground grass and plant cards were drawn as solid squares with their background showing. On: their "
               "see-through part uses a fine pattern that sticks to the surface (the upscaler smooths it), like the "
               "PS3's anti-aliased cut-out, instead of a hard half-way cut. Off: the old hard cut.",
               "RSX_AA_A2C_SOFT", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // RSXZCULL.cpp / VKShaderInterpreter.cpp / FragmentInterpreter.glsl (patch): RSX_ZCULL_20198 (RPCS3 PR #20198)
    add_option(SEC_PC, "t_zcull20198", "Visibility check and shader interpreter fixes  (RPCS3 #20198)",
               "Two fixes from RPCS3. Visibility checks: when the game reads a result that is still on its way, the "
               "renderer's count of results it must wait for could drop below zero, and from then on it kept stopping "
               "to wait for nothing (lower frame rate). Shader interpreter (only with Shader interpreter while "
               "compiling): shaders with if/else blocks or loops took the wrong branch or ran the wrong number of "
               "times until the real shader was ready. On: both fixed. Off: the old way.",
               "RSX_ZCULL_20198", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // VKTextureCache.h (patch): RSX_DEPTH_DMA_20181 (RPCS3 PR #20181)
    add_option(SEC_PC, "t_depthdma20181", "Depth copy-back format fix  (RPCS3 #20181)",
               "A fix from RPCS3. When a depth buffer is copied back to the game's memory (a GPU copy into a depth "
               "buffer, or with Write Depth Buffer on in rpcs3_config.yml), the renderer mixed up its two depth "
               "formats: 16-bit depth was handled as 32-bit and 32-bit as 16-bit, so that copy could have the wrong "
               "size or a scrambled layout. On: fixed. Off: the old way.",
               "RSX_DEPTH_DMA_20181", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // ProgramStateCache.cpp / ProgramStateCache512.h / RSXGraphEngine.cpp (patch): RSX_FP_FLOWCTRL_20173 (RPCS3 PR #20173)
    add_option(SEC_PC, "t_fpflowctrl20173", "Shader flow-control fix  (RPCS3 #20173)",
               "A fix from RPCS3. For pixel shaders with if/else blocks or loops, the renderer could mistake an if/else "
               "or loop instruction for one followed by a constant and skip the next instruction when it measured, "
               "identified and compared the shader: a wrong shader or wrong constants could be used, or the same shader "
               "built again and again. Also lets Shader interpreter while compiling run the game's if/else blocks "
               "(before, the interpreter ran them as a multiply). On: fixed. Off: the old way.",
               "RSX_FP_FLOWCTRL_20173", { {"On  (fix)", ""}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");
    // texture_cache.h (patch): R3_TEX_UN3D_DEPTH (RPCS3 PR #19779)
    add_option(SEC_PC, "t_texun3d", "3D texture scale fix  (RPCS3 #19779)",
               "A fix from RPCS3 (not merged there yet). Textures the game reads by pixel position instead of 0 to 1 "
               "were scaled wrongly: for a 3D texture every point read the same layer (in Resistance 2 and Killzone 3 "
               "the water lost its ripples). On: RPCS3's current fix; also leaves cube maps read this way alone, and "
               "flat textures read this way with a row length of 0 now get their width scaled (before it stayed at "
               "1). Earlier fix: the port's first version "
               "(3D depth only). Off: the old way. No visible change is known in Resistance 3 yet.",
               "R3_TEX_UN3D_DEPTH", { {"On  (fix)", ""}, {"Earlier fix", "2"}, {"Off  (old)", "0"} }, 0, {}, "rpcs3");

    // diagnostics (all off by default; they write to logs\)
    add_option(SEC_PC, "t_frametime", "Frame-time report",
               "Writes logs\\frametimes_<date>.txt when the game closes: average fps, 1% lows and the worst spikes. "
               "Scroll Lock marks a moment. Turn on to measure smoothness; Off: no report.",
               "PORT_FRAMETIME", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "t_hitchlog", "Hitch log",
               "Writes a [hitch] line to logs\\run.log for every slow frame (and a summary every 5 s), saying where "
               "the time went; frames over 100 ms are always listed. Turn on when you see stutter; Off: nothing is logged.",
               "PORT_HITCH_LOG", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "t_perf_diag", "Performance diagnostic run (one switch)",
               "Turns on all the logs needed for a performance report at once: hitch and spike lines with where the "
               "game waited, SPU job timing, the renderer profiler, GPU time and the frame-time report. Play 3-5 "
               "minutes in a busy spot, then send logs\\run.log and the frametimes file. Costs a little speed. "
               "Off: no extra logs.",
               "PORT_PERF_DIAG", { {"Off", ""}, {"On  (writes to the log)", "1"} }, 0);
    add_option(SEC_PC, "t_lbubdiag", "Frame-fence wait log",
               "Writes a [lbub] line to logs\\run.log every 5 s: while the game waits for the graphics chip at the end of "
               "a frame, what the graphics thread was doing (running, waiting on a label, idle with nothing queued or with "
               "a label held for the GPU), how each idle gap ended and who moved the command pointer. Nothing in the game "
               "changes. Off: nothing is logged.",
               "R3_LABEL_BUBBLE_DIAG", { {"Off", ""}, {"On  (writes to the log)", "1"} }, 0);
    add_option(SEC_PC, "t_fgdiag", "Frame generation log",
               "Records every presented frame to logs\\fgdiag.txt; press Pause in game to mark a moment with ghosting. "
               "Turn on to report frame-generation ghosting; Off: nothing is recorded.",
               "R3_FG_DIAG", { {"Off", ""}, {"On  (full, level 3)", "3"} }, 0);
    add_option(SEC_PC, "t_probediag", "Lens flare log",
               "Logs each kind of hidden visibility test the game draws (the lens flare / light flicker check) to "
               "logs\\run.log. Turn on for the flare-flicker test; Off: nothing is logged.",
               "RSX_AA_PROBE_DIAG", { {"Off", ""}, {"On", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_animlog", "Fight crash fix log",
               "Logs each time the fight crash fix (animation tree) steps in. Off: nothing is logged.",
               "R3_ANIM_BLEND_LOG", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "t_j403log", "Ladder / Haven freeze fix log",
               "Logs a [spu] job 403 pop line each time the ladder / Haven freeze fix prevents a double-processed item. "
               "Off: nothing is logged.",
               "SPU_J403_POP_LOG", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "t_njstats", "Native jobs counters",
               "Prints how often each native PC job ran and how its self-checks went to logs\\run.log. "
               "Off: nothing is logged.",
               "R3_NATIVE_JOBS_STATS", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "t_waitstat", "Processor job wait counters",
               "Writes [spu-waitstat] lines to logs\\run.log every 10 seconds: how long each processor job spent "
               "waiting, and how often the faster hand-off caught the other job. Off: nothing is logged.",
               "PORT_SPU_WAIT_STATS", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_PC, "t_vramlog", "Video memory log",
               "Writes an [rsx] VRAM line to logs\\run.log every 5 seconds: video memory in use and what holds it, "
               "to see whether it still grows. Off: nothing is logged.",
               "RSX_VRAM_LOG", { {"Off", ""}, {"On", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_gpupass", "GPU time per render pass (writes to the log)",
               "Measures how long the graphics card spends in each render pass and writes a [gpu-pass] line to "
               "logs\\run.log every 5 seconds with the most expensive passes, to find what keeps the graphics card "
               "busy. Changes nothing in the game. Off: not measured.",
               "RSX_GPU_PASS_TS", { {"Off", ""}, {"On  (writes to the log)", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_vrambudget", "Video memory budget log",
               "Writes a [vram] line to logs\\run.log every 5 seconds: video memory in use against the budget "
               "Windows gives the game, flagged OVER BUDGET when Windows has to move video memory to system memory "
               "(which slows the graphics card a lot). Changes nothing in the game. Off: nothing is logged.",
               "RSX_VRAM_BUDGET_LOG", { {"Off", ""}, {"On", "1"} }, 0, {}, "rpcs3");
    add_option(SEC_PC, "t_levelend", "Level-end freeze log (Mississippi)",
               "For the freeze at the end of the Mississippi chapter: logs a [levelend] line to logs\\run.log each "
               "time the game waits more than 5 seconds for the level to finish. Off: nothing is logged.",
               "R3_LEVELEND_DIAG", { {"Off", ""}, {"On", "1"} }, 0);
    // r3_fifodiff.cpp: FIFO-diff capture for the native-renderer research (tmp NATIVE_RE.md §14)
    add_option(SEC_PC, "fifodiff", "FIFO-diff capture  (renderer research)",
               "For one research run only, then turn it Off again. Press the Pause key in the game (for example in a "
               "big fight) and the next 3 frames are recorded to logs\\fifodiff: the graphics commands each part of "
               "the scene drawing wrote, next to the game data they came from (20-100 MB per frame). The game "
               "stutters for a moment while a frame is written. Send the whole logs\\fifodiff folder (zipped) and "
               "logs\\run.log. Changes nothing on screen. Off: nothing recorded.",
               "R3_FIFO_DIFF", { {"Off", ""}, {"On  (Pause key records 3 frames)", "1"} }, 0);
    // r3_native.cpp: native renderer, Sprint 1 (tmp NATIVE_RE.md §14)
    add_option(SEC_PC, "native_r", "Native renderer  (experimental, in development)",
               "Work in progress on a faster native graphics path. Nothing is drawn natively yet. \"Markers\" only "
               "tags the game's scene drawing. Changes nothing on screen. Off: the normal renderer, nothing changed.",
               "R3_NATIVE", { {"Off", ""}, {"Markers", "1"} }, 0);
}
// Controls page
static void register_input_options()
{
    add_option(SEC_INPUT, "msensy", "Vertical mouse sensitivity",
               "Vertical mouse speed compared to horizontal.",
               "PAD_MOUSE_SENS_Y", { {"Same as horizontal", ""}, {"50%", "0.5"}, {"75%", "0.75"}, {"125%", "1.25"},
                                     {"150%", "1.5"}, {"200%", "2"} }, 0);
    add_option(SEC_INPUT, "adssens", "Aiming sensitivity",
               "Mouse speed while aiming down the sights, compared to normal.",
               "R2_ADS_SENS", { {"Game default", ""}, {"50%", "0.5"}, {"75%", "0.75"}, {"125%", "1.25"}, {"150%", "1.5"} }, 0);
    add_option(SEC_INPUT, "aimtoggle", "Aim mode",
               "Hold: aim while the button is held. Toggle: press once to aim, again to stop.",
               "PAD_AIM_TOGGLE", { {"Hold", ""}, {"Toggle", "1"} }, 0);
    add_option(SEC_INPUT, "aimassist", "Aim assist",
               "Slows and pulls your aim toward enemies. Auto: on with a controller, off with a mouse.",
               "PORT_AIM_ASSIST", { {"Auto (off with mouse, on with controller)", ""}, {"On", "on"}, {"Off", "off"} }, 0);
    add_option(SEC_INPUT, "deadzone", "Stick deadzone",
               "How far a stick must move before it counts. Larger hides stick drift.",
               "PAD_DEADZONE", { {"Default", ""}, {"Small  (8%)", "0.08"}, {"Medium  (15%)", "0.15"},
                                 {"Large  (25%)", "0.25"}, {"Very large  (35%)", "0.35"} }, 0);
    add_option(SEC_INPUT, "curve", "Stick response curve",
               "How stick movement turns into speed. Precise is slower near the centre for fine aim.",
               "PAD_CURVE", { {"Default", ""}, {"Linear", "1"}, {"Precise", "1.6"}, {"Very precise", "2.2"}, {"Fast", "0.7"} }, 0);
    // ps3emu/port_pc_extras.h (cellPad.c): stick / trigger extras, turn boost, hold / toggle, rumble, focus
    add_option(SEC_INPUT, "outerdz", "Stick outer deadzone",
               "Lets worn sticks reach full speed before the very edge.",
               "PAD_OUTER_DEADZONE", { {"Off", ""}, {"5%", "5"}, {"10%", "10"}, {"15%", "15"} }, 0);
    add_option(SEC_INPUT, "antidz", "Stick anti-deadzone",
               "Makes small stick movements register sooner. Too much can make the view creep.",
               "PAD_ANTI_DEADZONE", { {"Off", ""}, {"10%", "10"}, {"20%", "20"}, {"30%", "30"} }, 0);
    add_option(SEC_INPUT, "trigdz", "Trigger deadzone",
               "How far a trigger must be pulled before it counts.",
               "PAD_TRIGGER_DEADZONE", { {"Off", ""}, {"10%", "10"}, {"20%", "20"}, {"30%", "30"} }, 0);
    add_option(SEC_INPUT, "turnboost", "Turn boost",
               "Holding the right stick at its edge turns faster after a moment, for quick 180s.",
               "PAD_TURN_BOOST", { {"Off", ""}, {"90 deg/s", "90"}, {"180 deg/s", "180"}, {"270 deg/s", "270"} }, 0);
    add_option(SEC_INPUT, "modernaim", "Modern aiming",
               "Smooth, round right-stick aiming, like modern shooters. Diagonals turn as fast as straight "
               "lines.",
               "PORT_PAD_MODERN_AIM", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_INPUT, "moderncurve", "Modern aiming curve",
               "With Modern aiming: higher values give finer control near the centre.",
               "PORT_PAD_MODERN_CURVE", { {"Linear  (as the game)", ""}, {"1.5", "1.5"}, {"2", "2"}, {"3", "3"} }, 0);
    add_option(SEC_INPUT, "moderndz", "Modern aiming deadzone",
               "With Modern aiming: how far the right stick must move before the view turns. Smaller is more "
               "responsive.",
               "PORT_PAD_MODERN_DZ", { {"24%  (default)", ""}, {"5%", "5"}, {"10%", "10"}, {"15%", "15"} }, 0);
    add_option(SEC_INPUT, "crouchmode", "Crouch button  (experimental)",
               "Controller crouch button: as the game, toggle, or hold.",
               "PAD_CROUCH_MODE", { {"As the game", ""}, {"Toggle", "toggle"}, {"Hold", "hold"} }, 0);
    add_option(SEC_INPUT, "sprintmode", "Sprint button  (experimental)",
               "Controller sprint button: as the game, toggle, or hold.",
               "PAD_SPRINT_MODE", { {"As the game", ""}, {"Toggle", "toggle"}, {"Hold", "hold"} }, 0);
    add_option(SEC_INPUT, "rumble", "Vibration",
               "Controller vibration strength. Also in game with F9.",
               "PAD_RUMBLE", { {"100%", ""}, {"75%", "75"}, {"50%", "50"}, {"25%", "25"}, {"Off", "0"} }, 0);
    add_option(SEC_INPUT, "enterbtn", "Confirm button",
               "Which button confirms in menus. Cross is the Western layout; Circle is the Japanese layout.",
               "PS3_ENTER_BUTTON", { {"Cross", ""}, {"Circle", "circle"} }, 0);
    add_option(SEC_INPUT, "padbg", "Controller in the background",
               "Whether the controller still works while another window is in front. Auto follows the "
               "background setting.",
               "PAD_BACKGROUND_INPUT", { {"Auto", ""}, {"On", "1"}, {"Off", "0"} }, 0);
    // SDL3 controllers, gyro aiming, light bar (ps3recomp/libs/input/cellPad.c, pad_sdl3.c)
    add_option(SEC_INPUT, "padbackend", "Controller support",
               "SDL3 supports PlayStation, Switch and Xbox controllers directly. Use XInput only if your "
               "controller has problems.",
               "PAD_BACKEND", { {"SDL3", ""}, {"XInput", "xinput"} }, 0);
    add_option(SEC_INPUT, "gyro", "Gyro aiming",
               "Aim by tilting a PlayStation or Switch controller. Keep it still for a second after "
               "connecting.",
               "PAD_GYRO", { {"Off", ""}, {"On", "1"}, {"While aiming", "aim"} }, 0);
    add_option(SEC_INPUT, "gyrosens", "Gyro sensitivity",
               "How far the view turns when you turn the controller.",
               "PAD_GYRO_SENS", { {"Default  (2x)", ""}, {"0.5x", "0.5"}, {"1x", "1"}, {"1.5x", "1.5"}, {"3x", "3"},
                                  {"4x", "4"}, {"6x", "6"} }, 0);
    add_option(SEC_INPUT, "gyroinvy", "Gyro vertical",
               "Inverts up and down for gyro aiming.",
               "PAD_GYRO_INVERT_Y", { {"Normal", ""}, {"Inverted", "1"} }, 0);
    add_option(SEC_INPUT, "gyrospace", "Gyro turning axis",
               "Player makes gyro turning work the same whether the controller is flat or upright.",
               "PAD_GYRO_SPACE", { {"Controller", ""}, {"Player", "player"} }, 0);
    add_option(SEC_INPUT, "gyrocal", "Gyro calibration",
               "Corrects gyro drift when a controller connects. Keep it still for a second.",
               "PAD_GYRO_CALIBRATE", { {"On connect", ""}, {"Off", "0"} }, 0);
    add_option(SEC_INPUT, "sixaxis", "Sixaxis motion (tilt / shake prompts)",
               "Uses your controller's motion sensors for the game's tilt and shake prompts.",
               "PAD_SIXAXIS", { {"Off", ""}, {"On", "1"} }, 0);
    // r3_weaponkeys.cpp: keys 1-9 ask the game's own switch (func_0015C240); cellPad.c drops 1-9 from controls.txt
    add_option(SEC_INPUT, "wkeys", "Number keys pick weapons",
               "Keyboard: 1 picks the first weapon you carry, 2 the second and so on, in the order Switch weapon "
               "goes through them. Whatever controls.txt puts on 1-9 (by default 1 / 2 = grenade type) is not used "
               "while this is on.",
               "PORT_WEAPON_KEYS", { {"Off", ""}, {"On", "1"} }, 0);
    add_option(SEC_INPUT, "lightbar", "Light bar",
               "Lights the PlayStation controller's light bar in the player's colour.",
               "PAD_LIGHTBAR", { {"Player colour", ""}, {"Off", "0"} }, 0);
    add_option(SEC_INPUT, "nswap", "Nintendo button layout",
               "Switch controllers: By position confirms with B as on PlayStation; Nintendo style confirms "
               "with A.",
               "PAD_NINTENDO_SWAP", { {"By position", ""}, {"Nintendo style (A confirms)", "1"} }, 0);
    // Local co-op (split-screen): which controller is which player (ps3recomp/libs/input/cellPad.c)
    add_option(SEC_INPUT, "coop", "Local co-op  (split-screen)",
               "Lets a second controller join as player 2 by pressing START. See the README.",
               "PAD_COOP", { {"Off", "0"}, {"On", "1"} }, 0);
    add_option(SEC_INPUT, "p1pad", "Player 1 controller",
               "Which controller is player 1. Automatic uses the one you used last.",
               "PAD_P1_CONTROLLER", { {"Automatic", ""}, {"Controller 1", "1"}, {"Controller 2", "2"},
                                      {"Controller 3", "3"}, {"Controller 4", "4"}, {"Controller 5", "5"},
                                      {"Controller 6", "6"}, {"Controller 7", "7"}, {"Controller 8", "8"} }, 0);
    add_option(SEC_INPUT, "p2pad", "Player 2 controller",
               "Which controller is player 2 in local co-op.",
               "PAD_P2_CONTROLLER", { {"Automatic", ""}, {"Controller 1", "1"}, {"Controller 2", "2"},
                                      {"Controller 3", "3"}, {"Controller 4", "4"}, {"Controller 5", "5"},
                                      {"Controller 6", "6"}, {"Controller 7", "7"}, {"Controller 8", "8"} }, 0);
    add_option(SEC_INPUT, "p2kb", "Player 2 uses keyboard and mouse",
               "In local co-op, player 2 uses the keyboard and mouse and player 1 the controller.",
               "PAD_P2_KEYBOARD", { {"Off", ""}, {"On", "1"} }, 0);
    // Online (ps3recomp/libs/network/port_online.c): RPCN sign-in and DNS override from online.ini
    add_option(SEC_INPUT, "online", "Online  (experimental)",
               "Signs in to an RPCN server with the account in online.ini (copy online.ini.example) and sends the "
               "game's server lookups to its dns= server. Unfinished: see the README, \"Online\". Off never touches the network.",
               "PORT_ONLINE", { {"Off", ""}, {"On", "1"} }, 0);
}

static char g_dir[MAX_PATH];
static std::string g_hw_desc = "default settings";   // the detected hardware
static std::string g_rec_desc;                       // what was recommended for it
static r2ac::Hardware g_hwi;
static r2ac::Settings g_rec;
static bool g_detected = false;

// Test hooks (--detect / --table): override what detect() found.
static void apply_sim(r2ac::Hardware& h, const char* cmd)
{
    if (!cmd) return;
    auto arg = [&](const char* k) -> const char* { const char* p = strstr(cmd, k); return p ? p + strlen(k) : nullptr; };
    if (const char* p = arg("--sim-gpu ")) {
        char b[128] = {}; const char* e;
        if (*p == '"') { p++; e = strchr(p, '"'); } else e = strchr(p, ' ');
        size_t n = e ? (size_t)(e - p) : strlen(p); if (n >= sizeof b) n = sizeof b - 1;
        memcpy(b, p, n); strcpy_s(h.gpu, b);
        h.vendor = r2ac::has(b, "NVIDIA") || r2ac::has(b, "GeForce") ? 0x10DE : r2ac::has(b, "AMD") || r2ac::has(b, "Radeon") ? 0x1002
                 : r2ac::has(b, "Intel") ? 0x8086 : 0;
    }
    if (const char* p = arg("--sim-vram ")) h.vram_gb = atof(p);
    if (const char* p = arg("--sim-cores ")) { h.cores = atoi(p); h.pcores = h.ecores = 0; if (h.threads < h.cores) h.threads = h.cores; }
    if (const char* p = arg("--sim-threads ")) h.threads = atoi(p);
    if (const char* p = arg("--sim-screen ")) { h.screen_w = atoi(p); if (const char* x = strchr(p, 'x')) h.screen_h = atoi(x + 1); }
    if (const char* p = arg("--sim-hz ")) h.refresh = atoi(p);
}

static void pick(int s, const char* v)
{
    for (size_t i = 0; i < g_set[s].choices.size(); i++) if (!strcmp(g_set[s].choices[i].value, v)) g_set[s].def = (int)i;
}

// Recommended defaults from the hardware (project/r2_autoconfig.h, shared with the game's R2_PRESET):
// the GPU the renderer will use (discrete before integrated), the CPU's cores and threads, and the
// primary screen's resolution and refresh rate. Sets each Setting's def.
static bool g_force_deck = false;      // the "Preset: Steam Deck" button: recommend as for a Deck
static void detect_hardware(const char* sim = nullptr)
{
    g_hwi = r2ac::Hardware();
    r2ac::detect(g_hwi);
    if (g_force_deck) { g_hwi.deck = true; g_hwi.integrated = true; }
    if (sim && strstr(sim, "--sim-")) { apply_sim(g_hwi, sim); r2ac::classify(g_hwi); }
    g_rec = r2ac::recommend(g_hwi);
    pick(S_DISPLAY, "borderless");
    pick(S_WINDOW, g_rec.window);
    pick(S_FPS, g_rec.fps);
    pick(S_VSYNC, g_rec.vsync);
    pick(S_RES, g_rec.res);
    pick(S_FSR, g_rec.fsr);
    pick(S_UPSCALE, !strcmp(g_rec.fsr, "0") ? "1" : g_rec.upscale);
    pick(S_ANISO, g_rec.aniso);
    pick(S_FILTER, g_rec.filter);
    pick(S_SHARPEN, g_rec.sharpen);
    pick(S_RENDERER, "rpcs3");         // Native Vulkan stays opt-in (experimental)
    pick(S_CPU, g_rec.cpu);
    pick(S_SHADER, g_rec.shader);
    for (size_t i = S_COUNT; i < g_set.size(); i++)
        if (const char* v = g_set[i].tier_val[g_rec.tier]) pick((int)i, v);
    char b[512];
    r2ac::describe_hw(g_hwi, b, sizeof b); g_hw_desc = b;
    r2ac::describe(g_rec, b, sizeof b); g_rec_desc = b;
    g_detected = true;
}

static std::string path_of(const char* name) { return std::string(g_dir) + "\\" + name; }

// Game files folder (Saves & tools page; port_gamefiles.h): settings.ini gamefiles=, settings.bat PORT_GAMEFILES.
// Empty = <port>\gamefiles. Required files: tools\installer\game_profile.psd1 Required (TitleId, AltTitleIds).
static std::string g_gamefiles;
static const char* const k_gf_required[] = { "PS3_GAME/PARAM.SFO", "PS3_GAME/USRDIR/EBOOT.BIN",
                                             "PS3_GAME/USRDIR/packed/game/game.psarc", nullptr };
static const char* const k_gf_title_ids[] = { "BCUS98176", "BCES01118", nullptr };
static std::string gf_dir(int* source = nullptr) { return port_gamefiles_effective(g_dir, g_gamefiles, source); }
static std::string gf_path(const char* rel) { return gf_dir() + "\\" + rel; }

static void load_settings()
{
    for (auto& s : g_set) s.sel = s.def;
    g_gamefiles.clear();
    FILE* f = fopen(path_of("settings.ini").c_str(), "r");
    if (!f) return;
    std::vector<std::string> lines;
    char line[1024];
    while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; lines.push_back(line); }
    fclose(f);
    // renamed keys (port_ini_migrate.h): copied to the new name and written back; the old line stays as a fallback
    if (port_ini_migrate_lines(lines) > 0)
        if (FILE* w = fopen(path_of("settings.ini").c_str(), "w")) {
            for (auto& l : lines) fprintf(w, "%s\n", l.c_str());
            fclose(w);
        }
    // Shader compilation became Synchronous by default: an "async" saved before that (written by every launcher, so
    // almost always the old default) is dropped once; files written since carry shaders_default=sync and keep it.
    bool shaders_rev = false;
    for (auto& l : lines) if (!strncmp(l.c_str(), "shaders_default=", 16)) shaders_rev = true;
    // R3_SPU_FAST made t_mtseed / t_jobfill on by default (On = "", Off = "0"). In a file from before it
    // (no spufast_default=), t_mtseed= was a chosen Off (the old default wrote 1) and stays Off; a saved 1 is On.
    // t_jobfill= was the old default and takes the new one.
    bool spufast_rev = false;
    for (auto& l : lines) if (!strncmp(l.c_str(), "spufast_default=", 16)) spufast_rev = true;
    // t_labelkick became On="" / Off="0" (default on): in a file without labelkick_default= the old values were
    // Off="" (the old default, written by every launcher) and On="1"; both now load as the new default On.
    bool labelkick_rev = false;
    for (auto& l : lines) if (!strncmp(l.c_str(), "labelkick_default=", 18)) labelkick_rev = true;
    // t_framelabelfast became On="" / Safe="2" / Off="0" (default on): in a file without framelabel_default= the old
    // Off="" (the old default) and On="1" both load as the new default On; a chosen Safe ("2") is kept.
    bool framelabel_rev = false;
    for (auto& l : lines) if (!strncmp(l.c_str(), "framelabel_default=", 19)) framelabel_rev = true;
    for (auto& l : lines) {
        snprintf(line, sizeof line, "%s", l.c_str());
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char* v = eq + 1;
        if (!strcmp(line, "shaders") && !shaders_rev && !strcmp(v, "async")) continue;
        if (!spufast_rev && !strcmp(line, "t_mtseed")) v = (char*)(*v ? "" : "0");
        if (!spufast_rev && !strcmp(line, "t_jobfill") && !strcmp(v, "1")) v = (char*)"";
        if (!strcmp(line, "t_labelkick") && !labelkick_rev) continue;
        if (!strcmp(line, "t_framelabelfast") && !framelabel_rev && strcmp(v, "2")) continue;
        if (!strcmp(line, "precompile")) {   // old values: R2_PRELOAD_BOOT -1 / RSX_PSO_PRECOMPILE 1 = On, empty = Off
            v = (char*)(*v && strcmp(v, "0") ? "1" : "0");
        }
        if (!strcmp(line, "fx_dof") && !strcmp(v, "aim")) {   // old "Depth of field: Off while aiming" = DOF on + ADS blur off
            strcpy(line, "fx_ads_blur");
            v = (char*)"0";
        }
        if (!strcmp(line, "gamefiles")) g_gamefiles = port_gamefiles_path_problem(v).empty() ? port_gamefiles_clean(v) : "";
        for (auto& s : g_set)
            if (!s.hidden && !strcmp(s.key, line))
                for (size_t i = 0; i < s.choices.size(); i++)
                    if (!strcmp(s.choices[i].value, v)) s.sel = (int)i;
    }
}
static const char* val(int i) { return g_set[i].choices[g_set[i].sel].value; }

static void write_env(FILE* f);
static bool save_settings()
{
    FILE* f = fopen(path_of("settings.ini").c_str(), "w");
    if (!f) return false;
    for (auto& s : g_set) fprintf(f, "%s=%s\n", s.key, s.choices[s.sel].value);
    fprintf(f, "shaders_default=sync\n");   // see load_settings
    fprintf(f, "spufast_default=1\n");      // see load_settings
    fprintf(f, "labelkick_default=1\n");    // see load_settings
    fprintf(f, "framelabel_default=1\n");   // see load_settings
    fprintf(f, "gamefiles=%s\n", g_gamefiles.c_str());
    fclose(f);
    f = fopen(path_of("settings.bat").c_str(), "w");
    if (!f) return false;
    fprintf(f, "@echo off\nrem Written by Launcher.exe -- change these in the launcher.\n");
    fprintf(f, "set \"PORT_GAMEFILES=%s\"\n", g_gamefiles.c_str());
    write_env(f);
    fclose(f);
    return true;
}

// ---- update check, Wine / Steam Deck extras (launcher_dist.inc) ----
#define DIST_REPO "miroslavdanutalexandru-alt/Resistance3Port"
#define DIST_USER_DIR "Resistance 3"   // settings backup: Saved Games\<this>\config
#define DIST_ADD_OPTION
#include "launcher_dist.inc"
#include "port_report.cpp"                  // "Report a problem" zip + "the game crashed last time" prompt

// RSX_RES_SCALE: "auto" = the largest step not above the output (fullscreen: the screen, Windowed: the window),
// so DLSS/FSR never upscale beyond what is shown and get scaled back down.
// detect_hardware() runs before every mode (--play included), so the screen height is known; 1080 is only the
// fallback when detection fails. In Windowed mode auto follows the window size (S_WINDOW), so a 1920x1080 or
// 1280x720 window caps the resolution at that height on any monitor -- that is the "1080p/720p under --play"
// report. R3_RES_AUTO_MONITOR=1 (opt-in): Windowed also uses the screen instead of the window (for a window
// that is maximised later).
static const char* res_value()
{
    if (strcmp(val(S_RES), "auto")) return val(S_RES);
    const int sh = g_hwi.screen_h;
    int oh = sh > 0 ? sh : 1080;
    const char* wm = getenv("R3_RES_AUTO_MONITOR");
    if (!strcmp(val(S_DISPLAY), "windowed") && !(wm && *wm == '1'))
        if (const char* x = strchr(val(S_WINDOW), 'x')) oh = atoi(x + 1);
    return r2ac::res_for_height(oh);
}

// the settings.bat lines for the current selection
static void write_env(FILE* f)
{
    fprintf(f, "set \"R2_RSX=%s\"\n", val(S_RENDERER));
    fprintf(f, "set \"RSX_DISPLAY=%s\"\n", val(S_DISPLAY));
    fprintf(f, "set \"RSX_WINDOW=%s\"\n", val(S_WINDOW));
    fprintf(f, "set \"RSX_RES_SCALE=%s\"\n", res_value());
    fprintf(f, "set \"RSX_VSYNC=%s\"\n", val(S_VSYNC));
    fprintf(f, "set \"R2_FPS=%s\"\n", val(S_FPS));
    fprintf(f, "set \"PORT_CPU_PROFILE=%s\"\n", val(S_CPU));
    fprintf(f, "set \"RSX_ANISO=%s\"\n", val(S_ANISO));
    fprintf(f, "set \"RSX_FILTER=%s\"\n", val(S_FILTER));
    fprintf(f, "set \"RSX_SHARPEN=%s\"\n", val(S_SHARPEN));
    // AMD FSR 3.1 is RSX_FSR=1 on the RPCS3 renderer and RSX_FSR=3 on the native Vulkan one (1 = FSR1 there).
    // XeSS (4) only exists on the RPCS3 renderer; on the native one it falls back to FSR 3.1 as well.
    // Direct3D 12 (experimental) has all three: 3 = FSR 3.1, 4 = XeSS, 2 = DLSS (1 would be FSR1 there).
    const bool fsr3_native = (!strcmp(val(S_RENDERER), "vulkan") &&
                              (!strcmp(val(S_FSR), "1") || !strcmp(val(S_FSR), "4"))) ||
                             (!strcmp(val(S_RENDERER), "d3d12") && !strcmp(val(S_FSR), "1"));
    fprintf(f, "set \"RSX_FSR=%s\"\n", fsr3_native ? "3" : val(S_FSR));
    fprintf(f, "set \"RSX_UPSCALE=%s\"\n", g_set[S_FSR].sel ? val(S_UPSCALE) : "1");
    fprintf(f, "set \"R2_SHADER_MODE=%s\"\n", val(S_SHADER));
    for (size_t i = S_COUNT; i < g_set.size(); i++) {
        const Setting& s = g_set[i];
        if (!s.env) continue;
        const char* v = s.hidden ? s.choices[s.def].value : val((int)i);
        if (s.hidden && env_is_debug(s.env)) continue;      // logs / diagnostics / profiling: never from the launcher
        if (*v) fprintf(f, "set \"%s=%s\"\n", s.env, v);
    }
}

// ===========================================================================
// Keyboard & mouse controls (controls.txt, read by libs/input/cellPad.c)
// ===========================================================================
// Resistance 3's default PS3 layout: L1 aim, R1 fire, R2 secondary fire, L2 grenade,
// L3 sprint, R3 melee, Cross jump, Circle crouch, Square reload / use (hold),
// Triangle switch weapon (hold for the weapon wheel), d-pad left/right grenade type,
// d-pad up/down scope zoom. Several rows may press the same button; controls.txt
// keeps which row a key belongs to in its comment. In game the keys follow the
// controller preset / custom layout chosen in the game's options (cellPad.c
// kbm_translate), so each row keeps its action whatever the layout.
struct Act { const char* name; const char* pad; const char* group; const char* help; bool hidden; };
static const Act g_acts[] = {
    { "Move forward",        "LS_UP",      "Movement", "", false },
    { "Move back",           "LS_DOWN",    "Movement", "", false },
    { "Move left",           "LS_LEFT",    "Movement", "", false },
    { "Move right",          "LS_RIGHT",   "Movement", "", false },
    { "Jump",                "CROSS",      "Movement", "", false },
    { "Crouch",              "CIRCLE",     "Movement", "Tap to crouch or stand up.", false },
    { "Sprint",              "L3",         "Movement", "Press while moving (the left stick click).", false },
    { "Fire",                "R1",         "Combat", "", false },
    { "Aim / zoom",          "L1",         "Combat", "Aims down the sights or through the scope.", false },
    { "Secondary fire",      "R2",         "Combat", "Each weapon's secondary mode (Bullseye tag, Magnum detonate, "
                                                      "Auger shield...).", false },
    { "Reload",              "SQUARE",     "Combat", "Same PS3 button as Use (Square): a tap reloads.", false },
    { "Melee",               "R3",         "Combat", "", false },
    { "Switch weapon",       "TRIANGLE",   "Combat", "Tap to swap to the previous weapon, hold for the weapon wheel.", false },
    { "Next weapon (wheel)", "TRIANGLE",   "Combat", "Each notch of the mouse wheel swaps weapon (a tap of Triangle).", false },
    { "Throw grenade",       "L2",         "Combat", "", false },
    { "Previous grenade type", "DPAD_LEFT", "Combat", "", false },
    { "Next grenade type",   "DPAD_RIGHT", "Combat", "", false },
    { "Use / interact",      "INTERACT",   "Actions", "Doors, switches, ammo boxes, reviving a team-mate (hold). The game's "
                                                       "Square button: a tap also reloads.", false },
    { "D-pad up (scope zoom in)", "DPAD_UP", "Actions", "Changes the Deadeye scope's magnification.", false },
    { "D-pad down (scope zoom out / co-op partner)", "DPAD_DOWN", "Actions", "Scope magnification; calls your "
                                                       "partner in co-op.", false },
    { "Pause menu",          "START",      "Menus", "", false },
    { "Scoreboard / objectives", "SELECT", "Menus", "", false },
    { "Menu confirm",        "CROSS",      "Menus", "The Cross button: selects in menus (Jump does the same).", false },
    { "Menu back",           "CIRCLE",     "Menus", "The Circle button: goes back in menus (Crouch does the same).", false },
    { "Look up",             "RS_UP",      "Look with keys", "Optional: turn the camera with keys as well as the mouse.", false },
    { "Look down",           "RS_DOWN",    "Look with keys", "Optional: turn the camera with keys as well as the mouse.", false },
    { "Look left",           "RS_LEFT",    "Look with keys", "Optional: turn the camera with keys as well as the mouse.", false },
    { "Look right",          "RS_RIGHT",   "Look with keys", "Optional: turn the camera with keys as well as the mouse.", false },
    // r3_weaponkeys.cpp: the Nth weapon carried, in Switch weapon order (no default keys)
    { "Weapon 1",            "WEAPON1",    "Weapon keys", "Optional: picks the 1st weapon you carry (Number keys pick weapons does 1-9).", false },
    { "Weapon 2",            "WEAPON2",    "Weapon keys", "Optional: picks the 2nd weapon you carry.", false },
    { "Weapon 3",            "WEAPON3",    "Weapon keys", "Optional: picks the 3rd weapon you carry.", false },
    { "Weapon 4",            "WEAPON4",    "Weapon keys", "Optional: picks the 4th weapon you carry.", false },
    { "Weapon 5",            "WEAPON5",    "Weapon keys", "Optional: picks the 5th weapon you carry.", false },
    { "Weapon 6",            "WEAPON6",    "Weapon keys", "Optional: picks the 6th weapon you carry.", false },
    { "Weapon 7",            "WEAPON7",    "Weapon keys", "Optional: picks the 7th weapon you carry.", false },
    { "Weapon 8",            "WEAPON8",    "Weapon keys", "Optional: picks the 8th weapon you carry.", false },
    { "Weapon 9",            "WEAPON9",    "Weapon keys", "Optional: picks the 9th weapon you carry.", false },
    { "Last weapon",         "WEAPON_LAST", "Weapon keys", "Optional: goes back to the weapon you held before.", false },
};
static const int NACT = sizeof g_acts / sizeof g_acts[0];
static const int NSLOT = 3;            // the file may hold 3; the page shows 2 (a 3rd is kept)
static const int NSHOW = 2;
static std::string g_bind[NACT][NSLOT];
static double g_msens = 1.0; static int g_minv = 0, g_mdirect = 1;
static std::string g_mrelease = "F8";
static double g_mdeg = 0.05, g_mdz = 0.28, g_msmooth = 0.03;
static const char* g_padint_opts[][2] = {
    {"NONE","Same as Reload  (as on PS3)"},{"SQUARE","Square"},{"CIRCLE","Circle"},{"CROSS","Cross"},
    {"TRIANGLE","Triangle"},{"L1","L1"},{"R1","R1"},{"L2","L2"},{"R2","R2"},{"L3","L3  (left stick click)"},
    {"R3","R3  (right stick click)"},{"DPAD_UP","D-pad up"},{"DPAD_DOWN","D-pad down"},{"DPAD_LEFT","D-pad left"},
    {"DPAD_RIGHT","D-pad right"},
};
static const int NPADINT = sizeof g_padint_opts / sizeof g_padint_opts[0];
static int g_padint = 0;

// the defaults that ship in controls.txt: { key, row name } (the row gives the button)
static const char* g_default_binds[][2] = {
    {"W","Move forward"},{"S","Move back"},{"A","Move left"},{"D","Move right"},
    {"SPACE","Jump"},{"C","Crouch"},{"CTRL","Crouch"},{"SHIFT","Sprint"},
    {"MOUSE1","Fire"},{"MOUSE2","Aim / zoom"},{"MOUSE3","Secondary fire"},{"F","Secondary fire"},
    {"R","Reload"},{"V","Melee"},{"MOUSE4","Melee"},
    {"Q","Switch weapon"},{"WHEELUP","Next weapon (wheel)"},{"WHEELDOWN","Next weapon (wheel)"},
    {"G","Throw grenade"},{"MOUSE5","Throw grenade"},{"1","Previous grenade type"},{"2","Next grenade type"},
    {"E","Use / interact"},{"T","D-pad up (scope zoom in)"},{"B","D-pad down (scope zoom out / co-op partner)"},
    {"ESC","Pause menu"},{"TAB","Scoreboard / objectives"},{"ENTER","Pause menu"},{"BACKSPACE","Menu back"},
    {"UP","Look up"},{"DOWN","Look down"},{"LEFT","Look left"},{"RIGHT","Look right"},
};

static int act_of(const char* pad)
{
    for (int i = 0; i < NACT; i++) if (!_stricmp(g_acts[i].pad, pad)) return i;
    return -1;
}
static int act_named(const char* name)
{
    for (int i = 0; i < NACT; i++) if (!_stricmp(g_acts[i].name, name)) return i;
    return -1;
}
static void bind_add(int a, const char* key)
{
    for (int k = 0; k < NSLOT; k++) if (!_stricmp(g_bind[a][k].c_str(), key)) return;
    for (int k = 0; k < NSLOT; k++) if (g_bind[a][k].empty()) { g_bind[a][k] = key; return; }
}
// the row for a controls.txt line: the one its comment names, else the first row for
// that button with a free visible box, else the first row for that button
static int act_for_line(const char* pad, const char* comment)
{
    const int named = act_named(comment);
    if (named >= 0 && !_stricmp(g_acts[named].pad, pad)) return named;
    for (int i = 0; i < NACT; i++)
        if (!_stricmp(g_acts[i].pad, pad))
            for (int k = 0; k < NSHOW; k++) if (g_bind[i][k].empty()) return i;
    return act_of(pad);
}
// keys fill the boxes from the left (a cleared first key lets the second move up)
static void ctl_compact()
{
    for (int a = 0; a < NACT; a++) {
        std::string keep[NSLOT]; int n = 0;
        for (int k = 0; k < NSLOT; k++) if (!g_bind[a][k].empty()) keep[n++] = g_bind[a][k];
        for (int k = 0; k < NSLOT; k++) g_bind[a][k] = k < n ? keep[k] : std::string();
    }
}
static void ctl_defaults()
{
    for (auto& r : g_bind) for (auto& k : r) k.clear();
    for (auto& d : g_default_binds) { int a = act_named(d[1]); if (a >= 0) bind_add(a, d[0]); }
    g_msens = 1.0; g_minv = 0; g_mdirect = 1; g_mrelease = "F8"; g_mdeg = 0.05; g_mdz = 0.28; g_msmooth = 0.03;
    g_padint = 0;
}
// rows no other row stands in for: their last key can't be cleared
static bool act_required(int a)
{
    if (!_strnicmp(g_acts[a].pad, "RS_", 3)) return false;
    static const char* const opt[] = { "Next weapon (wheel)", "Menu confirm", "Menu back" };
    for (const char* o : opt) if (!_stricmp(g_acts[a].name, o)) return false;
    return true;
}
static int act_keys(int a)
{
    int n = 0;
    for (int k = 0; k < NSLOT; k++) if (!g_bind[a][k].empty()) n++;
    return n;
}
// a row's default keys back, those no other row uses now; returns how many
static int act_restore(int a)
{
    int n = 0;
    for (auto& d : g_default_binds) {
        if (_stricmp(d[1], g_acts[a].name)) continue;
        bool used = false;
        for (int b = 0; b < NACT; b++) for (int k = 0; k < NSLOT; k++)
            if (!_stricmp(g_bind[b][k].c_str(), d[0])) used = true;
        if (!used) { bind_add(a, d[0]); n++; }
    }
    return n;
}
static void ctl_load()
{
    FILE* f = fopen(path_of("controls.txt").c_str(), "r");
    if (!f) { ctl_defaults(); return; }
    for (auto& r : g_bind) for (auto& k : r) k.clear();
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char cmt[128] = "";
        if (char* h = strchr(line, '#')) {
            *h = 0; h++;
            while (*h == ' ' || *h == '\t') h++;
            snprintf(cmt, sizeof cmt, "%s", h);
            for (size_t n = strlen(cmt); n && (cmt[n - 1] == '\n' || cmt[n - 1] == '\r' || cmt[n - 1] == ' '); n--) cmt[n - 1] = 0;
        }
        char* eq = strchr(line, '='); if (!eq) continue;
        *eq = 0;
        char k[64] = "", v[64] = "";
        if (sscanf(line, " %63s", k) != 1 || sscanf(eq + 1, " %63s", v) != 1) continue;
        if (!_stricmp(k, "mouse_sensitivity")) { g_msens = atof(v); continue; }
        if (!_stricmp(k, "mouse_invert_y")) { g_minv = atoi(v); continue; }
        if (!_stricmp(k, "mouse_look")) { g_mdirect = _stricmp(v, "stick") ? 1 : 0; continue; }
        if (!_stricmp(k, "mouse_release_key")) { g_mrelease = v; continue; }
        if (!_stricmp(k, "mouse_degrees_per_count")) { g_mdeg = atof(v); continue; }
        if (!_stricmp(k, "mouse_deadzone")) { g_mdz = atof(v); continue; }
        if (!_stricmp(k, "mouse_smoothing")) { g_msmooth = atof(v); continue; }
        if (!_stricmp(k, "pad_interact")) {
            g_padint = 0;
            for (int i = 0; i < NPADINT; i++) if (!_stricmp(v, g_padint_opts[i][0])) g_padint = i;
            continue; }
        const int a = act_for_line(v, cmt);
        if (a >= 0) { for (char* p = k; *p; p++) *p = (char)toupper((unsigned char)*p); bind_add(a, k); }
    }
    fclose(f);
    if (g_msens < 0.1) g_msens = 0.1; if (g_msens > 4.0) g_msens = 4.0;
}
static bool ctl_save()
{
    ctl_compact();
    FILE* f = fopen(path_of("controls.txt").c_str(), "w");
    if (!f) return false;
    fprintf(f, "# Resistance 3 PC port -- keyboard & mouse controls.\n"
               "# Edit these in Launcher.exe -> Controls, or by hand: KEY = ACTION, one per line.\n"
               "# KEYS:    A-Z 0-9 F1-F12 SPACE SHIFT CTRL ALT TAB ENTER ESC BACKSPACE UP DOWN LEFT RIGHT\n"
               "#          CAPSLOCK INSERT DELETE HOME END PGUP PGDN NUM0-NUM9\n"
               "#          GRAVE MINUS EQUALS LBRACKET RBRACKET BACKSLASH SEMICOLON APOSTROPHE COMMA PERIOD SLASH\n"
               "#          MOUSE1 (left) MOUSE2 (right) MOUSE3 (middle) MOUSE4 MOUSE5 WHEELUP WHEELDOWN\n"
               "# ACTIONS: LS_UP LS_DOWN LS_LEFT LS_RIGHT (move)  RS_UP RS_DOWN RS_LEFT RS_RIGHT (look)\n"
               "#          CROSS CIRCLE SQUARE TRIANGLE L1 R1 L2 R2 L3 R3 START SELECT\n"
               "#          DPAD_UP DPAD_DOWN DPAD_LEFT DPAD_RIGHT\n"
               "#          INTERACT (presses Square; on-screen prompts to use something show this key)\n"
               "# A key may be listed more than once to press several things. The comment after a\n"
               "# binding is the launcher row it belongs to (and picks the key shown in prompts).\n\n");
    for (int a = 0; a < NACT; a++)
        for (int k = 0; k < NSLOT; k++)
            if (!g_bind[a][k].empty())
                fprintf(f, "%-10s = %-10s # %s\n", g_bind[a][k].c_str(), g_acts[a].pad, g_acts[a].name);
    fprintf(f, "\n# Mouse\n");
    fprintf(f, "mouse_sensitivity = %.2f\n", g_msens);
    fprintf(f, "mouse_invert_y = %d\n", g_minv);
    fprintf(f, "mouse_look = %s        # direct: the mouse turns the camera 1:1 on foot; stick: old stick emulation\n", g_mdirect ? "direct" : "stick");
    fprintf(f, "mouse_degrees_per_count = %.3f   # direct look speed (x mouse_sensitivity, x the game's Look Sensitivity)\n", g_mdeg);
    fprintf(f, "mouse_deadzone = %.2f      # stick emulation only\n", g_mdz);
    fprintf(f, "mouse_smoothing = %.2f     # stick emulation only, seconds\n", g_msmooth);
    fprintf(f, "mouse_release_key = %s     # free / recapture the mouse cursor\n", g_mrelease.c_str());
    fclose(f);
    return true;
}

// key name for a captured input (names the game's controls.txt reader knows)
static const char* vk_name(int vk)
{
    static char one[2];
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { one[0] = (char)vk; one[1] = 0; return one; }
    if (vk >= VK_F1 && vk <= VK_F12) { static char fn[4]; snprintf(fn, sizeof fn, "F%d", vk - VK_F1 + 1); return fn; }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { static char nn[5]; snprintf(nn, sizeof nn, "NUM%d", vk - VK_NUMPAD0); return nn; }
    switch (vk) {
    case VK_SPACE: return "SPACE"; case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return "SHIFT";
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return "CTRL"; case VK_MENU: case VK_LMENU: case VK_RMENU: return "ALT";
    case VK_TAB: return "TAB"; case VK_RETURN: return "ENTER"; case VK_ESCAPE: return "ESC"; case VK_BACK: return "BACKSPACE";
    case VK_UP: return "UP"; case VK_DOWN: return "DOWN"; case VK_LEFT: return "LEFT"; case VK_RIGHT: return "RIGHT";
    case VK_CAPITAL: return "CAPSLOCK"; case VK_INSERT: return "INSERT"; case VK_DELETE: return "DELETE";
    case VK_HOME: return "HOME"; case VK_END: return "END"; case VK_PRIOR: return "PGUP"; case VK_NEXT: return "PGDN";
    case VK_OEM_3: return "GRAVE"; case VK_OEM_MINUS: return "MINUS"; case VK_OEM_PLUS: return "EQUALS";
    case VK_OEM_4: return "LBRACKET"; case VK_OEM_6: return "RBRACKET"; case VK_OEM_5: return "BACKSLASH";
    case VK_OEM_1: return "SEMICOLON"; case VK_OEM_7: return "APOSTROPHE"; case VK_OEM_COMMA: return "COMMA";
    case VK_OEM_PERIOD: return "PERIOD"; case VK_OEM_2: return "SLASH";
    }
    return NULL;
}
static std::string pretty(const std::string& k)
{
    static const struct { const char* n; const char* p; } t[] = {
        {"MOUSE1","Left mouse"},{"MOUSE2","Right mouse"},{"MOUSE3","Middle mouse"},{"MOUSE4","Mouse 4"},{"MOUSE5","Mouse 5"},
        {"WHEELUP","Wheel up"},{"WHEELDOWN","Wheel down"},{"SPACE","Space"},{"SHIFT","Shift"},{"CTRL","Ctrl"},{"ALT","Alt"},
        {"TAB","Tab"},{"ENTER","Enter"},{"ESC","Esc"},{"BACKSPACE","Backspace"},{"UP","Up arrow"},{"DOWN","Down arrow"},
        {"LEFT","Left arrow"},{"RIGHT","Right arrow"},{"CAPSLOCK","Caps Lock"},{"INSERT","Insert"},{"DELETE","Delete"},
        {"HOME","Home"},{"END","End"},{"PGUP","Page Up"},{"PGDN","Page Down"},
        {"GRAVE","`"},{"MINUS","-"},{"EQUALS","="},
        {"LBRACKET","["},{"RBRACKET","]"},{"BACKSLASH","\\"},{"SEMICOLON",";"},{"APOSTROPHE","'"},{"COMMA",","},{"PERIOD","."},{"SLASH","/"},
    };
    for (auto& e : t) if (!_stricmp(k.c_str(), e.n)) return e.p;
    if (k.size() == 4 && !_strnicmp(k.c_str(), "NUM", 3)) return std::string("Numpad ") + k[3];
    return k;
}

// ===========================================================================
// Drawing: palette, DPI, fonts
// ===========================================================================
static const Color C_SIDEBAR(255, 14, 17, 21), C_BG(255, 20, 24, 28), C_PANEL(255, 27, 32, 37),
    C_CTL(255, 35, 42, 48), C_CTL_HOT(255, 46, 56, 63), C_BORDER(255, 52, 63, 71),
    C_TEXT(255, 236, 236, 236), C_DIM(255, 150, 156, 164), C_FAINT(255, 104, 110, 118),
    C_ACCENT(255, 92, 214, 226), C_ACCENT_HOT(255, 140, 234, 242), C_ACCENT_DIM(255, 30, 78, 86),
    C_ON_ACCENT(255, 8, 22, 26), C_WARN(255, 236, 160, 90);

static double g_s = 1.0;                 // DPI scale
static int S(double v) { return (int)lround(v * g_s); }
static float SF(double v) { return (float)(v * g_s); }

static ULONG_PTR g_gdip;
static Font *f_title, *f_sub, *f_tiny, *f_h1, *f_h2, *f_body, *f_small, *f_btn, *f_play, *f_nav;
static Font *f_hero, *f_hero_sub, *f_hero_play, *f_status;
static std::wstring g_fam_ui = L"Segoe UI", g_fam_ui_semi = L"Segoe UI Semibold", g_fam_title = L"Segoe UI Semibold";

static bool family_ok(const wchar_t* n) { FontFamily ff(n); return ff.IsAvailable() != FALSE; }
static Font* mkfont(const std::wstring& fam, double px, int style)
{
    FontFamily ff(fam.c_str());
    if (!ff.IsAvailable()) { FontFamily gf(L"Tahoma"); return new Font(&gf, SF(px), style, UnitPixel); }
    return new Font(&ff, SF(px), style, UnitPixel);
}
static void make_fonts()
{
    Font* all[] = { f_title, f_sub, f_tiny, f_h1, f_h2, f_body, f_small, f_btn, f_play, f_nav, f_hero, f_hero_sub, f_hero_play, f_status };
    for (Font* f : all) delete f;
    if (!family_ok(L"Segoe UI")) { g_fam_ui = L"Tahoma"; }
    if (family_ok(L"Segoe UI Semibold")) g_fam_ui_semi = L"Segoe UI Semibold"; else g_fam_ui_semi = g_fam_ui;
    // R3's look: the wide, squared Bahnschrift (R2's launcher uses the condensed cut)
    if (family_ok(L"Bahnschrift SemiBold")) g_fam_title = L"Bahnschrift SemiBold";
    else if (family_ok(L"Bahnschrift")) g_fam_title = L"Bahnschrift";
    else g_fam_title = g_fam_ui_semi;
    const bool semi = g_fam_ui_semi != g_fam_ui;
    f_title = mkfont(g_fam_title, 34, FontStyleBold * (g_fam_title == g_fam_ui));
    f_sub   = mkfont(g_fam_title, 15, FontStyleRegular);
    f_tiny  = mkfont(g_fam_ui, 11, FontStyleRegular);
    f_h1    = mkfont(g_fam_ui_semi, 24, semi ? FontStyleRegular : FontStyleBold);
    f_h2    = mkfont(g_fam_ui_semi, 13, semi ? FontStyleRegular : FontStyleBold);
    f_body  = mkfont(g_fam_ui, 14.5, FontStyleRegular);
    f_small = mkfont(g_fam_ui, 12.5, FontStyleRegular);
    f_btn   = mkfont(g_fam_ui_semi, 14, semi ? FontStyleRegular : FontStyleBold);
    f_play  = mkfont(g_fam_title, 24, FontStyleRegular);
    f_nav   = mkfont(g_fam_ui, 15, FontStyleRegular);
    f_hero      = mkfont(g_fam_title, 60, FontStyleBold * (g_fam_title == g_fam_ui));
    f_hero_sub  = mkfont(g_fam_title, 18, FontStyleRegular);
    f_hero_play = mkfont(g_fam_title, 30, FontStyleRegular);
    f_status    = mkfont(g_fam_ui_semi, 17, semi ? FontStyleRegular : FontStyleBold);
}

static void round_rect(GraphicsPath& p, RectF r, float rad)
{
    const float d = rad * 2;
    if (rad <= 0.5f) { p.AddRectangle(r); return; }
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}
static void fill_rr(Graphics& g, RectF r, float rad, const Color& c)
{
    GraphicsPath p; round_rect(p, r, rad); SolidBrush b(c); g.FillPath(&b, &p);
}
static void stroke_rr(Graphics& g, RectF r, float rad, const Color& c, float w)
{
    GraphicsPath p; round_rect(p, r, rad); Pen pen(c, w); g.DrawPath(&pen, &p);
}
static std::wstring W(const std::string& s)
{
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w;
}
enum { AL_L = 0, AL_C = 1, AL_R = 2 };
static void text(Graphics& g, const std::wstring& t, Font* f, const Color& c, RectF r, int h = AL_L, bool vcenter = true,
                 bool wrap = false)
{
    StringFormat sf;
    sf.SetAlignment(h == AL_C ? StringAlignmentCenter : h == AL_R ? StringAlignmentFar : StringAlignmentNear);
    sf.SetLineAlignment(vcenter ? StringAlignmentCenter : StringAlignmentNear);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    if (!wrap) sf.SetFormatFlags(StringFormatFlagsNoWrap);
    SolidBrush b(c);
    g.DrawString(t.c_str(), -1, f, r, &sf, &b);
}
static float text_h(Graphics& g, const std::wstring& t, Font* f, float w)
{
    RectF out; g.MeasureString(t.c_str(), -1, f, RectF(0, 0, w, 10000), &out);
    return out.Height;
}

// ===========================================================================
// Widgets: rebuilt by layout() for the current page, then painted / hit-tested
// ===========================================================================
enum WType { W_NAV, W_PLAY, W_BUTTON, W_DROP, W_SLIDER, W_TOGGLE, W_KEY, W_KEYX, W_ROW };
struct Widget {
    WType t; RectF r; int id = 0, sub = 0;
    bool scroll = true;          // lives in the scrolling content area
    std::string title, help;     // for the help strip
    bool disabled = false;
};
// --page N opens page N (the order below; README "Launcher"; 11 = Home). launcher_cats.inc places the options on the
// pages. Home is listed first in the sidebar (g_nav_order) but numbered last, so the older page numbers still work.
enum Page { P_DISPLAY, P_GRAPHICS, P_UPSCALE, P_PERF, P_CONTROLS, P_AUDIO, P_UI, P_ADVANCED, P_TROPHIES, P_TOOLS,
            P_ABOUT, P_HOME, P_EXTRAS, P_COUNT };
static const char* g_page_name[P_COUNT] = { "Display", "Graphics", "Upscaling & Frame Gen", "Performance", "Controls",
                                            "Audio", "Interface & Notifications", "Advanced", "Trophies",
                                            "Saves & tools", "About", "Home", "Extras" };
static const int g_nav_order[P_COUNT] = { P_HOME, P_DISPLAY, P_GRAPHICS, P_UPSCALE, P_PERF, P_CONTROLS, P_AUDIO, P_UI,
                                          P_ADVANCED, P_TROPHIES, P_TOOLS, P_EXTRAS, P_ABOUT };
static int g_page = P_HOME;
static float g_nav_end = 0;              // bottom of the last sidebar item (the art starts below it)
static std::vector<Widget> g_w;
static float g_scroll[P_COUNT], g_content_h = 0;
static int g_hot = -1, g_press = -1;
static RectF g_view;                     // content viewport (client coordinates)
static HWND g_hw;

// dropdown overlay
enum { DD_SETTING = 1, DD_PADINT, DD_MLOOK };
static struct { bool open = false; int kind = 0, idx = 0, hot = -1; RectF anchor, list; float item_h = 0; } g_dd;
// sliders
enum { SL_FOV = 1, SL_SENS };
static int g_drag = 0;                   // slider being dragged
// toggles
enum { TG_INVERT = 1 };
// buttons
enum { BT_RESET_CTL = 1, BT_RESET_GFX, BT_FOLDER, BT_LOGS, BT_WEB, BT_CONTROLS_TXT, BT_SAVES, BT_SHOTS, BT_RESET_ALL, BT_REBUILD_SHADERS, BT_REPORT, BT_DECK, BT_HANDHELD, BT_COMPENDIUM, BT_ADD_STEAM, BT_SHARE_COPY, BT_SHARE_PASTE,
       BT_HOME_PLAY = 60, BT_HOME_UPDATE, BT_HOME_SETTINGS };
// key capture
static int g_cap_a = -1, g_cap_k = -1;   // action/slot being captured (-2 = mouse release key)
static std::wstring g_toast; static DWORD g_toast_until = 0;

static void toast(const std::string& s) { g_toast = W(s); g_toast_until = GetTickCount() + 5000; SetTimer(g_hw, 1, 5100, NULL); }

// ---- offline shader scan state (see the shaderscan block above click()) ----
enum { WM_SCAN_PROGRESS = WM_APP + 0x53, WM_SCAN_DONE };
static SRWLOCK g_scan_lock = SRWLOCK_INIT;
static struct {
    bool active = false, checked = false, quit = false;
    HANDLE thread = NULL, proc = NULL;    // proc: guarded by g_scan_lock
    bool cancel = false;                  // guarded by g_scan_lock
    bool ran = false;                     // the scan itself started (not only --check); guarded
    std::string phase, error;             // guarded
    unsigned done = 0, total = 0;         // guarded
    int exit_code = 0;
    DWORD t0 = 0;
    RectF skip_btn;
    int kind = 0;                         // SCAN_SHADERS / SCAN_HDUI / SCAN_HDUI_REMOVE (no Cancel)
    std::string summary;                  // guarded; HD UI: the helper's "@summary" line
    unsigned eta = 0;                     // guarded; HD UI: seconds left ("@eta"), 0 = not known yet
} g_scan;
enum { SCAN_SHADERS, SCAN_HDUI, SCAN_HDUI_REMOVE };
static bool shc_game_running();
static void hdui_start();
static void hdui_remove();
static bool hdui_have_pack();

static int dd_count(int kind, int idx)
{
    if (kind == DD_SETTING) return (int)g_set[idx].choices.size();
    if (kind == DD_PADINT) return NPADINT;
    return 2;
}
static std::string dd_label(int kind, int idx, int i)
{
    if (kind == DD_SETTING) return g_set[idx].choices[i].label;
    if (kind == DD_PADINT) return g_padint_opts[i][1];
    return i == 0 ? "Direct  (recommended)" : "Classic  (stick emulation)";
}
static int dd_sel(int kind, int idx)
{
    if (kind == DD_SETTING) return g_set[idx].sel;
    if (kind == DD_PADINT) return g_padint;
    return g_mdirect ? 0 : 1;
}
// the choice detect_hardware() recommends for this PC
static bool dd_recommended(int kind, int idx, int i) { return kind == DD_SETTING && g_detected && i == g_set[idx].def; }
static void dd_set(int kind, int idx, int i)
{
    if (kind == DD_SETTING) { g_set[idx].sel = i; save_settings(); }
    else if (kind == DD_PADINT) { g_padint = i; ctl_save(); }
    else { g_mdirect = i == 0; ctl_save(); }
}

// ---- layout ---------------------------------------------------------------
static const float SIDEBAR = 236, PAD = 40, FOOT = 76, ROWH = 52, CTLW = 340;

static Widget& add(WType t, RectF r, int id = 0, int sub = 0, bool scroll = true)
{
    g_w.push_back(Widget()); Widget& w = g_w.back(); w.t = t; w.r = r; w.id = id; w.sub = sub; w.scroll = scroll; return w;
}
struct Lay { float x, y, w; };          // content coordinates (unscrolled), unscaled-logical * s


struct Deco { int kind; RectF r; std::string s; };      // labels and headings (painted, not hit)
static std::vector<Deco> g_deco;
enum { D_H1, D_INTRO, D_H2, D_LABEL, D_LABEL_DIM, D_GROUP, D_NOTE, D_ABOUT_TITLE, D_ABOUT_TEXT, D_KEYCOL, D_PANEL, D_REC, D_TROPHY,
       D_BANNER, D_HERO, D_HERO_SUB, D_STATUS, D_STATUS_WARN, D_BULLET };

static void deco(int kind, RectF r, const std::string& s) { g_deco.push_back({ kind, r, s }); }

// only_renderer may list several renderers: "rpcs3|d3d12"
static bool renderer_in(const char* list, const char* r)
{
    const size_t n = strlen(r);
    for (const char* p = list; *p;) {
        const char* e = strchr(p, '|');
        const size_t k = e ? (size_t)(e - p) : strlen(p);
        if (k == n && !strncmp(p, r, n)) return true;
        if (!e) break;
        p = e + 1;
    }
    return false;
}

static void layout_setting_row(float x, float& y, float w, int si)
{
    Setting& s = g_set[si];
    const bool dis = (si == S_WINDOW && strcmp(val(S_DISPLAY), "windowed") != 0) ||
                     (si == S_UPSCALE && g_set[S_FSR].sel == 0) ||
                     (si == S_SHADER && strcmp(val(S_RENDERER), "rpcs3") != 0) ||
                     (s.only_renderer && !renderer_in(s.only_renderer, val(S_RENDERER)));
    Widget& row = add(W_ROW, RectF(x - SF(12), y, w + SF(24), SF(ROWH)), si);
    row.title = s.title; row.help = s.help; row.disabled = dis;
    deco(dis ? D_LABEL_DIM : D_LABEL, RectF(x, y, w - SF(CTLW) - SF(16), SF(ROWH)), s.title);
    Widget& d = add(W_DROP, RectF(x + w - SF(CTLW), y + SF(9), SF(CTLW), SF(ROWH - 18)), DD_SETTING, si);
    d.title = s.title; d.help = s.help; d.disabled = dis;
    y += SF(ROWH);
}

// differs from the recommendation (the window size and display mode are personal taste)
static bool differs_from_recommended()
{
    for (size_t i = 0; i < g_set.size(); i++)
        if (i != S_DISPLAY && i != S_WINDOW && g_set[i].section < SEC_PC && g_set[i].sel != g_set[i].def) return true;
    return false;
}

// "Recommended for your PC": what was detected, what it recommends, and the button that applies it
static void layout_recommend_panel(float x, float& y, float w)
{
    const float top = y;
    deco(D_PANEL, RectF(x - SF(12), top, w + SF(24), SF(150)), "");
    y += SF(12);
    deco(D_H2, RectF(x, y, w, SF(22)), "RECOMMENDED FOR YOUR PC"); y += SF(26);
    deco(D_REC, RectF(x, y, w, SF(24)), g_rec_desc); y += SF(26);
    deco(D_NOTE, RectF(x, y, w, SF(36)), g_hw_desc); y += SF(40);
    Widget& b = add(W_BUTTON, RectF(x, y, SF(250), SF(36)), BT_RESET_GFX);
    b.title = "Auto-detect (recommended)";
    b.help = "Detects your PC again and applies the recommended settings. Keys and mouse settings are not changed.";
    Widget& bd = add(W_BUTTON, RectF(x + SF(262), y, SF(190), SF(36)), BT_DECK);
    bd.title = "Preset: Steam Deck";
    bd.help = "Battery-friendly Steam Deck settings: 1280 x 800 at 40 fps (set the screen to 40 Hz). Picked automatically on a Deck.";
    deco(D_LABEL_DIM, RectF(x + SF(468), y, w - SF(468), SF(36)),
         differs_from_recommended() ? "Custom settings" : "Using recommended");
    y = top + SF(150) + SF(22);
}

// Graphics > PC REMASTER (launcher_cats.inc): the handheld preset button under the remaster rows
static void layout_remaster_graphics_buttons(float x, float& y, float w)
{
    (void)w;
    Widget& bh = add(W_BUTTON, RectF(x, y, SF(250), SF(36)), BT_HANDHELD);
    bh.title = "Preset: Handheld 800p";
    bh.help = "Settings for handheld PCs (Steam Deck, ROG Ally, Legion Go): 1280 x 800 with FSR 3.1, larger UI, "
              "60 or 40 fps. Auto-detect undoes it.";
    y += SF(44);
}

// ---- Trophies page (launcher_trophies.inc): the game's trophy list and icons (its TROPHY.TRP, from gamefiles) and
// the unlocks the game recorded (gamedata\\trophies\\<id>.json and Saved Games\\Resistance 3\\trophies.json). Read-only.
#define LT_GAME "Resistance 3"
#include "launcher_trophies.inc"

static void play();
#define LX_ENV(x) "R3_" x
#define LX_TAG "R3"
#define LX_USER_DIR "Resistance 3"            // Saved Games\<this> (Save location)
#define LX_TITLE_IDS "BCUS98176", "BCES01118", "BCJS37010", "BCAS20215", "BCKS10229"   // this build first (RPCS3 import)
#define LX_HAS_FX 0                         // R2's toggles (screen blur, shake, letterbox) do not exist in Resistance 3
#define LX_HAS_PFX 1                        // Resistance 3: film grain / depth of field / motion blur (r3_pcextra.cpp)
#include "launcher_extra.inc"               // PC extras options, Saves & tools page, benchmark
#include "launcher_cats.inc"                // which options each page lists
#include "launcher_steam.inc"               // Extras: Add to Steam
#include "launcher_taskbar.inc"                // shader scan / HD UI pack progress on the taskbar button
#define SHARE_GAME_TAG "R3"
#include "launcher_share.inc"               // Extras: settings share code

// ---- Home page: key art banner, title, version, Play, status, what's new, this PC ----------------------------
#define PORT_RELEASE_VERSION "0.4.3-beta"
// the version shown in the launcher: this build's release, or the VERSION file when an update made it newer
static const std::string& port_version()
{
    static std::string v;
    if (v.empty()) {
        const std::string f = dist_read_line(path_of("VERSION"));
        v = (!f.empty() && dist_newer(f.c_str(), PORT_RELEASE_VERSION)) ? f : PORT_RELEASE_VERSION;
    }
    return v;
}
static const char* const g_whats_new[] = {
    "No more magenta flashes or jumping frames (#33).",
    "Aim blur fast while moving and scoping (#61).",
    "River boat crash at high resolution fixed (#62).",
    "Fewer shader hitches: shared list 1782.",
};
static std::string game_files_missing();
static const std::string& home_missing()     // game_files_missing(), re-checked at most every 2 s (layout runs often)
{
    static std::string m; static DWORD t = 0; static bool have = false;
    if (!have || GetTickCount() - t > 2000) { m = game_files_missing(); t = GetTickCount(); have = true; }
    return m;
}
// the update check (launcher_dist.inc) for the line next to the version; "" = no check runs (no VERSION file)
static std::string home_update_state()
{
    if (!g_dist_checking) return dist_updates_on() ? "" : "Update check off";
    if (g_dist_upd_done != 2) return "Checking for updates...";
    if (g_dist_upd_tag[0]) return std::string("Update available: ") + g_dist_upd_tag;
    if (g_dist_upd_fail) return "Could not check for updates";
    return "Up to date";
}
static float measure_h(const std::string& s, Font* f, float w)
{
    HDC dc = GetDC(g_hw);
    float h;
    { Graphics g(dc); h = text_h(g, W(s), f, w); }
    ReleaseDC(g_hw, dc);
    return h;
}
static void layout_home(float cw, float ch, float& y)
{
    const float bx = SF(SIDEBAR), bw = cw - bx;
    const float bh = std::max(SF(250), std::min(SF(460), ch * 0.46f));
    deco(D_BANNER, RectF(bx, 0, bw, bh), "");
    const float x = bx + SF(48), w = std::min(bw - SF(96), SF(980));
    deco(D_HERO, RectF(x, bh - SF(118), w, SF(70)), "RESISTANCE 3");
    { std::string v = port_version(); for (auto& c : v) c = (char)toupper((unsigned char)c);
      deco(D_HERO_SUB, RectF(x + SF(3), bh - SF(50), w, SF(24)), "PC PORT  \xC2\xB7  " + v + "\t" + home_update_state()); }
    y = bh + SF(22);

    Widget& pb = add(W_BUTTON, RectF(x, y, SF(220), SF(58)), BT_HOME_PLAY);
    pb.title = "Play"; pb.help = "Saves your settings and starts the game.";
    const bool update = g_dist_upd_done == 2 && g_dist_upd_tag[0];
    const std::string& missing = home_missing();
    float sw = w - SF(244);
    if (update) {
        Widget& ub = add(W_BUTTON, RectF(x + w - SF(170), y + SF(11), SF(170), SF(36)), BT_HOME_UPDATE);
        ub.title = "Update"; ub.help = "Shows what is new and installs the update. Your settings and saves are kept.";
        sw -= SF(186);
    }
    std::string s1, s2;
    if (!missing.empty()) {
        s1 = "Setup needed";
        size_t e = std::min(missing.find(". "), missing.find('\n'));
        if (e != std::string::npos && missing[e] == '.') e++;
        s2 = missing.substr(0, e);
    } else if (update) {
        s1 = std::string("Update available: ") + g_dist_upd_tag;
        s2 = "You have " + port_version() + ".";
    } else {
        s1 = "Ready to play";
        s2 = differs_from_recommended() ? "Custom settings (Auto-detect restores the recommended ones)."
                                        : "Recommended settings for your PC.";
    }
    deco(missing.empty() ? D_STATUS : D_STATUS_WARN, RectF(x + SF(244), y + SF(4), sw, SF(26)), s1);
    deco(D_LABEL_DIM, RectF(x + SF(244), y + SF(30), sw, SF(24)), s2);
    y += SF(58) + SF(28);

    // what's new (left) and this PC (right; below it in a narrow window)
    const bool cols = w >= SF(640);
    const float pad = SF(20), gap = SF(20);
    const float pw2 = cols ? SF(290) : w, pw1 = cols ? w - pw2 - gap : w;
    float h1 = pad + SF(30);
    std::vector<float> bh1;
    for (const char* l : g_whats_new) { bh1.push_back(measure_h(l, f_body, pw1 - 2 * pad - SF(18))); h1 += bh1.back() + SF(8); }
    h1 += pad - SF(8);
    const std::string rec = "Recommended: " + g_rec_desc;
    const float hw_h = measure_h(g_hw_desc, f_small, pw2 - 2 * pad), rec_h = measure_h(rec, f_small, pw2 - 2 * pad);
    float h2 = pad + SF(30) + hw_h + SF(6) + rec_h + SF(14) + SF(36) + pad;
    if (cols) h1 = h2 = std::max(h1, h2);

    deco(D_PANEL, RectF(x, y, pw1, h1), "");
    float ty = y + pad;
    std::string head = "WHAT'S NEW IN " PORT_RELEASE_VERSION;
    for (auto& c : head) c = (char)toupper((unsigned char)c);
    deco(D_H2, RectF(x + pad, ty, pw1 - 2 * pad, SF(22)), head);
    ty += SF(30);
    for (size_t i = 0; i < bh1.size(); i++) {
        deco(D_BULLET, RectF(x + pad, ty, pw1 - 2 * pad, bh1[i]), g_whats_new[i]);
        ty += bh1[i] + SF(8);
    }
    const float x2 = cols ? x + pw1 + gap : x, y2 = cols ? y : y + h1 + gap;
    deco(D_PANEL, RectF(x2, y2, pw2, h2), "");
    ty = y2 + pad;
    deco(D_H2, RectF(x2 + pad, ty, pw2 - 2 * pad, SF(22)), "YOUR PC"); ty += SF(30);
    deco(D_NOTE, RectF(x2 + pad, ty, pw2 - 2 * pad, hw_h + SF(2)), g_hw_desc); ty += hw_h + SF(6);
    deco(D_NOTE, RectF(x2 + pad, ty, pw2 - 2 * pad, rec_h + SF(2)), rec); ty += rec_h + SF(14);
    Widget& ad = add(W_BUTTON, RectF(x2 + pad, ty, std::min(SF(200), pw2 - 2 * pad), SF(36)), BT_RESET_GFX);
    ad.title = "Auto-detect";
    ad.help = "Sets every graphics option to the recommendation for this PC. Keys and mouse settings are not changed.";
    y = y2 + h2;
}

// Render resolution labels: the output size and, in brackets, the 3D scene's size, which depends on Full-width 3D
// picture (t_scenefit, R3_RES_SCENE_FIT: scale x 1280/960 rounded up to 25%, r2rsx_bridge.cpp)
static void res_labels_sync()
{
    static const char* const old_l[] = { "1920 x 1080  (3D 1440 x 1056)", "2560 x 1440  (3D 1920 x 1408)",
                                         "3200 x 1800  (3D 2400 x 1760)", "3840 x 2160  (3D 2880 x 2112)" };
    static const char* const fit_l[] = { "1920 x 1080  (3D 1920 x 1408)", "2560 x 1440  (3D 2640 x 1936)",
                                         "3200 x 1800  (3D 3360 x 2464)", "3840 x 2160  (3D 3840 x 2816)" };
    bool fit = false;
    for (int i = S_COUNT; i < (int)g_set.size(); i++)
        if (!strcmp(g_set[i].key, "t_scenefit")) { fit = strcmp(val(i), "0") != 0; break; }
    auto& c = g_set[S_RES].choices;
    for (size_t i = 1; i <= 4 && i < c.size(); i++) c[i].label = (fit ? fit_l : old_l)[i - 1];
}

static void layout()
{
    res_labels_sync();
    lx_sync_root();                         // launcher_extra.inc: PS3_GAMEDATA_ROOT follows Save location
    { static bool once = false; if (!once) { once = true; lx_import_recover(); } }   // finish an RPCS3 import a crash cut short
    g_w.clear(); g_deco.clear();
    RECT cr; GetClientRect(g_hw, &cr);
    const float cw = (float)cr.right, ch = (float)cr.bottom;
    // sidebar: the items share the height between the title and the Play button
    const float nav0 = SF(126);
    const float step = std::max(SF(30), std::min(SF(46), (ch - SF(108) - nav0) / P_COUNT));
    float ny = nav0;
    for (int p : g_nav_order) {
        Widget& n = add(W_NAV, RectF(SF(14), ny, SF(SIDEBAR - 28), step - SF(4)), p, 0, false);
        n.title = g_page_name[p]; ny += step;
    }
    g_nav_end = ny;
    if (g_page != P_HOME) {                 // Home has its own big Play button
        Widget& play = add(W_PLAY, RectF(SF(20), ch - SF(96), SF(SIDEBAR - 40), SF(58)), 0, 0, false);
        play.title = "Play"; play.help = "Saves your settings and starts the game.";
    }

    g_view = RectF(SF(SIDEBAR), 0, cw - SF(SIDEBAR), ch - (g_page == P_HOME ? 0 : SF(FOOT)));
    const float x = SF(SIDEBAR + PAD), w = std::min(cw - SF(SIDEBAR + 2 * PAD) - SF(10), SF(720));
    float y = SF(34);
    if (g_page == P_HOME) {
        layout_home(cw, ch, y);
    } else if (g_page == P_DISPLAY || g_page == P_GRAPHICS || g_page == P_UPSCALE || g_page == P_PERF || g_page == P_AUDIO ||
        g_page == P_UI || g_page == P_ADVANCED) {
        deco(D_H1, RectF(x, y, w, SF(34)), g_page_title[g_page]); y += SF(36);
        deco(D_INTRO, RectF(x, y, w, SF(20)), g_page_intro[g_page]);
        y += SF(40);
        if (g_page == P_DISPLAY || g_page == P_GRAPHICS || g_page == P_UPSCALE) layout_recommend_panel(x, y, w);
        layout_cat_groups(x, y, w, g_page);
        if (g_page == P_PERF) {
            y += SF(10);
            Widget& rb = add(W_BUTTON, RectF(x, y, SF(250), SF(36)), BT_REBUILD_SHADERS);
            rb.title = "Rebuild shader cache";
            rb.help = "Deletes the compiled shaders so the next start builds them again. Try it if graphics look corrupted.";
            y += SF(36) + SF(8);
        }
    } else if (g_page == P_CONTROLS) {
        deco(D_H1, RectF(x, y, w, SF(34)), "Controls"); y += SF(36);
        deco(D_INTRO, RectF(x, y, w, SF(20)), "Click a key box, then press the key or mouse button you want. "
                                             "Right-click a box to clear it, or an empty row's box to restore it.");
        y += SF(40);
        const float kw = SF(150), gap = SF(10);
        const float kx0 = x + w - 2 * kw - gap;
        deco(D_KEYCOL, RectF(kx0, y, kw, SF(20)), "KEY");
        deco(D_KEYCOL, RectF(kx0 + kw + gap, y, kw, SF(20)), "ALTERNATE");
        const char* grp = "";
        for (int a = 0; a < NACT; a++) {
            if (g_acts[a].hidden) continue;
            if (strcmp(grp, g_acts[a].group)) {
                grp = g_acts[a].group;
                if (a) y += SF(16);
                deco(D_H2, RectF(x, y, w - 2 * kw - gap, SF(22)), grp);
                std::string up = grp; for (auto& c : up) c = (char)toupper((unsigned char)c);
                g_deco.back().s = up;
                y += SF(28);
            }
            Widget& row = add(W_ROW, RectF(x - SF(12), y, w + SF(24), SF(40)), -100 - a);
            row.title = g_acts[a].name; row.help = g_acts[a].help;
            deco(D_LABEL, RectF(x, y, w - 2 * kw - gap - SF(10), SF(40)), g_acts[a].name);
            for (int k = 0; k < NSHOW; k++) {
                Widget& kb = add(W_KEY, RectF(kx0 + k * (kw + gap), y + SF(5), kw, SF(30)), a, k);
                kb.title = g_acts[a].name; kb.help = g_acts[a].help;
            }
            y += SF(40);
        }
        // mouse
        y += SF(30);
        deco(D_H2, RectF(x, y, w, SF(22)), "MOUSE"); y += SF(28);
        {
            Widget& row = add(W_ROW, RectF(x - SF(12), y, w + SF(24), SF(ROWH)), -2);
            row.title = "Mouse sensitivity";
            row.help = "How fast the camera turns with the mouse. Works on top of the game's own Look Sensitivity.";
            deco(D_LABEL, RectF(x, y, w - SF(CTLW) - SF(16), SF(ROWH)), "Sensitivity");
            Widget& sl = add(W_SLIDER, RectF(x + w - SF(CTLW), y + SF(12), SF(CTLW), SF(ROWH - 24)), SL_SENS);
            sl.title = row.title; sl.help = row.help; y += SF(ROWH);
        }
        {
            Widget& row = add(W_ROW, RectF(x - SF(12), y, w + SF(24), SF(ROWH)), -3);
            row.title = "Invert vertical look";
            row.help = "Moving the mouse forward looks down. Works on top of the game's own Invert option.";
            deco(D_LABEL, RectF(x, y, w - SF(CTLW) - SF(16), SF(ROWH)), "Invert vertical look");
            Widget& tg = add(W_TOGGLE, RectF(x + w - SF(48), y + SF(14), SF(48), SF(24)), TG_INVERT);
            tg.title = row.title; tg.help = row.help; y += SF(ROWH);
        }
        {
            Widget& row = add(W_ROW, RectF(x - SF(12), y, w + SF(24), SF(ROWH)), -4);
            row.title = "Mouse aiming";
            row.help = "Direct: 1:1 mouse aiming like a PC shooter. Classic: the mouse acts like the right stick.";
            deco(D_LABEL, RectF(x, y, w - SF(CTLW) - SF(16), SF(ROWH)), "Mouse aiming");
            Widget& d = add(W_DROP, RectF(x + w - SF(CTLW), y + SF(9), SF(CTLW), SF(ROWH - 18)), DD_MLOOK);
            d.title = row.title; d.help = row.help; y += SF(ROWH);
        }
        {
            Widget& row = add(W_ROW, RectF(x - SF(12), y, w + SF(24), SF(ROWH)), -5);
            row.title = "Free the mouse cursor";
            row.help = "Press in game to release the mouse cursor; press again to capture it.";
            deco(D_LABEL, RectF(x, y, w - SF(CTLW) - SF(16), SF(ROWH)), "Free the mouse cursor");
            Widget& kb = add(W_KEY, RectF(x + w - kw, y + SF(11), kw, SF(30)), -2, 0);
            kb.title = row.title; kb.help = row.help; y += SF(ROWH);
        }
        // controller
        y += SF(30);
        deco(D_H2, RectF(x, y, w, SF(22)), "CONTROLLER"); y += SF(28);
        deco(D_NOTE, RectF(x, y, w, SF(40)), "Controllers work automatically. Their buttons are set in the game's "
                                             "own Options \xE2\x80\xBA Controls screen.");
        y += SF(44);
        layout_cat_groups(x, y, w, P_CONTROLS, false);
        y += SF(26);
        Widget& b = add(W_BUTTON, RectF(x, y, SF(210), SF(38)), BT_RESET_CTL);
        b.title = "Restore default controls"; b.help = "Puts every key, mouse and controller option back to its default.";
        Widget& b2 = add(W_BUTTON, RectF(x + SF(222), y, SF(190), SF(38)), BT_CONTROLS_TXT);
        b2.title = "Edit controls.txt"; b2.help = "Opens the controls file in Notepad for advanced key setups.";
        y += SF(38);
    } else if (g_page == P_TROPHIES) {
        lt_layout(x, y, w);
    } else if (g_page == P_TOOLS) {
        extra_layout_tools(x, y, w);
    } else if (g_page == P_EXTRAS) {
        deco(D_H1, RectF(x, y, w, SF(34)), "Extras"); y += SF(44);
        deco(D_H2, RectF(x, y, w, SF(22)), "COMPENDIUM"); y += SF(30);
        deco(D_ABOUT_TEXT, RectF(x, y, w, SF(66)),
             "Weapons, enemies, documents, audio logs and journal entries, with their pictures and stats. Setup reads them from your own copy of the game and makes a "
             "page on your PC; nothing is downloaded. It opens in your web browser and has a search box.");
        y += SF(76);
        Widget& bc = add(W_BUTTON, RectF(x, y, SF(210), SF(38)), BT_COMPENDIUM);
        bc.title = "Open the Compendium";
        bc.help = "Opens the Compendium in your web browser. If it is missing, run Setup again to make it.";
        y += SF(38);
        y += SF(30);
        deco(D_H2, RectF(x, y, w, SF(22)), "STEAM"); y += SF(30);
        deco(D_ABOUT_TEXT, RectF(x, y, w, SF(48)),
             "Adds the game to your Steam library as a non-Steam game, with the game's own artwork, so you can start it from Steam, "
             "Big Picture or a Steam Deck. Close Steam first.");
        y += SF(58);
        Widget& bs = add(W_BUTTON, RectF(x, y, SF(210), SF(38)), BT_ADD_STEAM);
        bs.title = "Add to Steam";
        bs.help = "Adds this launcher to Steam (all Steam users on this PC). Steam's list is backed up first (shortcuts.vdf.bak_port).";
        y += SF(38);
        y += SF(30);
        deco(D_H2, RectF(x, y, w, SF(22)), "SHARE YOUR SETTINGS"); y += SF(30);
        deco(D_ABOUT_TEXT, RectF(x, y, w, SF(48)),
             "Copies every option you changed as one line of text, to post for others or to use on another PC. "
             "Your monitor, language, save and game folders are not included.");
        y += SF(58);
        Widget& sc = add(W_BUTTON, RectF(x, y, SF(210), SF(38)), BT_SHARE_COPY);
        sc.title = "Copy settings code";
        sc.help = "Puts a settings code (it starts with R3-SET1:) on the clipboard.";
        Widget& sp = add(W_BUTTON, RectF(x + SF(222), y, SF(210), SF(38)), BT_SHARE_PASTE);
        sp.title = "Paste settings code";
        sp.help = "Uses the settings code on the clipboard. Only the options in the code change; settings.ini is backed up first.";
        y += SF(38);
    } else {
        deco(D_H1, RectF(x, y, w, SF(34)), "About"); y += SF(44);
        deco(D_ABOUT_TITLE, RectF(x, y, w, SF(24)), "Resistance 3 \xE2\x80\x94 native PC port"); y += SF(30);
        deco(D_ABOUT_TEXT, RectF(x, y, w, SF(48)),
             "A static recompilation of the PS3 game: its code was translated to run natively on Windows, with a "
             "Vulkan renderer (RPCS3's RSX core) and keyboard & mouse controls.");
        y += SF(58);
        deco(D_ABOUT_TEXT, RectF(x, y, w, SF(24)),
             "Version " + port_version() + ". This is a beta: please report any problem you find.");
        y += SF(30);
        deco(D_ABOUT_TEXT, RectF(x, y, w, SF(44)),
             "This port uses NVIDIA DLSS. NVIDIA, GeForce RTX and NVIDIA DLSS are trademarks of NVIDIA Corporation. "
             "Third-party licences: THIRD_PARTY_NOTICES.md.");
        y += SF(54);
        deco(D_H2, RectF(x, y, w, SF(22)), "IN-GAME KEYS"); y += SF(30);
        static const char* keys[][2] = {
            { "Alt + Enter", "Switch between windowed and fullscreen" },
            { "F8", "Free / capture the mouse cursor (changeable on the Controls page)" },
            { "F10", "Quit to desktop (asks first; waits for a save in progress)" },
            { "F3", "Show / hide the performance overlay" },
            { "View + Menu", "Hold 1.5 s on a controller: quit to desktop (asks first)" },
            { "F12 / PrtScn", "Screenshot (PNG in the screenshots folder)" },
            { "F9", "More PC options: colour filter, HDR and controller layout" },
            { "F7", "Photo mode: pause and hide the overlays for a clean F12 screenshot" },
            { "Hold Space / A", "Hold 1 s during a movie to skip it" },
        };
        for (auto& k : keys) {
            deco(D_LABEL, RectF(x, y, SF(130), SF(30)), k[0]);
            deco(D_LABEL_DIM, RectF(x + SF(140), y, w - SF(140), SF(30)), k[1]);
            y += SF(32);
        }
        y += SF(24);
        deco(D_H2, RectF(x, y, w, SF(22)), "FOLDERS"); y += SF(30);
        Widget& b1 = add(W_BUTTON, RectF(x, y, SF(170), SF(38)), BT_FOLDER);
        b1.title = "Open game folder"; b1.help = "Opens the folder the game is installed in.";
        Widget& b2 = add(W_BUTTON, RectF(x + SF(182), y, SF(150), SF(38)), BT_LOGS);
        b2.title = "Open logs"; b2.help = "Opens the log files from the last run.";
        y += SF(50);
        Widget& b3 = add(W_BUTTON, RectF(x, y, SF(170), SF(38)), BT_SAVES);
        b3.title = "Open save folder";
        b3.help = "Opens the folder with your saved games.";
        Widget& b4 = add(W_BUTTON, RectF(x + SF(182), y, SF(190), SF(38)), BT_SHOTS);
        b4.title = "Open screenshots"; b4.help = "Screenshots taken with F12 / PrtScn in game.";
        Widget& br = add(W_BUTTON, RectF(x + SF(384), y, SF(190), SF(38)), BT_REPORT);
        br.title = "Report a problem";
        br.help = "Creates a zip on your Desktop with the logs and PC info to attach to a bug report.";
        y += SF(38);
        y += SF(30);
        deco(D_H2, RectF(x, y, w, SF(22)), "RESET"); y += SF(30);
        Widget& b5 = add(W_BUTTON, RectF(x, y, SF(210), SF(38)), BT_RESET_ALL);
        b5.title = "Reset all to defaults";
        b5.help = "Puts every setting, key and mouse option back to its default. Saved games are not touched.";
        y += SF(38);
    }
    g_content_h = y + SF(40);
    const float maxs = std::max(0.0f, g_content_h - g_view.Height);
    g_scroll[g_page] = std::max(0.0f, std::min(g_scroll[g_page], maxs));
}

// widget rect in client coordinates
static RectF wr(const Widget& w)
{
    RectF r = w.r;
    if (w.scroll) r.Y -= g_scroll[g_page];
    return r;
}
static bool visible(const Widget& w)
{
    if (!w.scroll) return true;
    RectF r = wr(w);
    return r.Y + r.Height > g_view.Y && r.Y < g_view.Y + g_view.Height;
}
static int hit(float x, float y)
{
    for (int i = (int)g_w.size() - 1; i >= 0; i--) {
        const Widget& w = g_w[i];
        if (w.scroll && (y < g_view.Y || y >= g_view.Y + g_view.Height)) continue;
        RectF r = wr(w);
        if (x >= r.X && x < r.X + r.Width && y >= r.Y && y < r.Y + r.Height) return i;
    }
    return -1;
}

// ---- painting -------------------------------------------------------------
// The sidebar art (g_side_art): an original picture (a ruined town at dusk under an alien spire's beam), drawn by
// tools/art/make_r3_art.py and embedded as RCDATA 2 in launcher.rc. Nothing from the game is shipped; it is also
// the Home banner when the game's own key art (g_art, the player's PS3_GAME\\PIC1.PNG) is not there yet.
// The scaled, faded picture is kept between paints and redone when the size changes.
static Bitmap* g_art;
static Bitmap* g_art_scaled;
static Bitmap* g_side_art;
static Bitmap* g_banner_scaled;
static bool g_no_key_art = false;        // test hook --sim-noart: draw the Home banner from the built-in art
static Bitmap* load_png_resource(int id)
{
    HRSRC rs = FindResourceA(NULL, MAKEINTRESOURCEA(id), (LPCSTR)RT_RCDATA);
    HGLOBAL hg = rs ? LoadResource(NULL, rs) : NULL;
    const void* data = hg ? LockResource(hg) : nullptr;
    const DWORD n = rs ? SizeofResource(NULL, rs) : 0;
    if (!data || !n) return nullptr;
    IStream* st = SHCreateMemStream((const BYTE*)data, n);
    if (!st) return nullptr;
    Bitmap* out = nullptr;
    if (Bitmap* b = Bitmap::FromStream(st)) {
        if (b->GetLastStatus() == Ok) {     // copied, so the stream can go
            out = new Bitmap(b->GetWidth(), b->GetHeight(), PixelFormat32bppPARGB);
            Graphics g(out); g.DrawImage(b, 0, 0, b->GetWidth(), b->GetHeight());
        }
        delete b;
    }
    st->Release();
    return out;
}
static void load_art()
{
    if (!g_side_art) g_side_art = load_png_resource(2);
    if (g_no_key_art) return;
    const std::string p = gf_path("PS3_GAME\\PIC1.PNG");
    Bitmap* b = Bitmap::FromFile(W(p).c_str());
    if (b && b->GetLastStatus() == Ok && b->GetWidth() >= 1280 && b->GetHeight() >= 720) g_art = b;
    else delete b;
}
static void reload_art()   // the Game files folder changed (launcher_extra.inc)
{
    delete g_art_scaled; g_art_scaled = nullptr;
    delete g_banner_scaled; g_banner_scaled = nullptr;
    delete g_art; g_art = nullptr;
    load_art();
}
static void draw_sidebar_art(Graphics& g, float sw, float ch)
{
    if (!g_side_art) return;
    const float top = std::max(SF(285), g_nav_end - SF(40));
    const int aw = (int)sw, ah = (int)(ch - top);
    if (aw < 16 || ah < 16) return;
    if (!g_art_scaled || (int)g_art_scaled->GetWidth() != aw || (int)g_art_scaled->GetHeight() != ah) {
        delete g_art_scaled;
        g_art_scaled = new Bitmap(aw, ah, PixelFormat32bppPARGB);
        Graphics cg(g_art_scaled);
        cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        cg.SetPixelOffsetMode(PixelOffsetModeHalf);
        // the spire and the town (in 480x1000 picture units), cropped to fill the area around the spire
        // (x = 307), centred between the beam and the rooftops; a taller window shows more of both
        const float kx = g_side_art->GetWidth() / 480.f, ky = g_side_art->GetHeight() / 1000.f;
        float cw = 480, chh = cw * ah / aw;
        if (chh > 1000) { chh = 1000; cw = chh * aw / ah; }
        const float cx = std::min(480.f - cw, std::max(0.f, 307 - cw / 2)), cy = (1000 - chh) * 0.55f;
        ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY);   // no dark fringe at the edges
        cg.DrawImage(g_side_art, RectF(0, 0, (REAL)aw, (REAL)ah), cx * kx, cy * ky, cw * kx, chh * ky, UnitPixel, &ia);
        // darkened, and faded in from the sidebar's color under the menu
        const float fade = SF(140), dark = 0.15f;
        for (int y = 0; y < ah; y++) {
            float a = std::min(1.f, y / fade);
            a = a * a * (3 - 2 * a);
            SolidBrush b(Color((BYTE)(255 * (1 - a * (1 - dark))), C_SIDEBAR.GetR(), C_SIDEBAR.GetG(), C_SIDEBAR.GetB()));
            cg.FillRectangle(&b, 0, y, aw, 1);
        }
    }
    g.DrawImage(g_art_scaled, 0.f, top);
}

// The Home banner: the key art filling the area (the soldier's eye right of centre), or the built-in art on the
// right; darkened towards the left for the title and faded into the page at the bottom. Cached per size.
static void draw_banner(Graphics& g, RectF r)
{
    const int bw = (int)r.Width, bh = (int)r.Height;
    if (bw < 16 || bh < 16) return;
    if (!g_banner_scaled || (int)g_banner_scaled->GetWidth() != bw || (int)g_banner_scaled->GetHeight() != bh) {
        delete g_banner_scaled;
        g_banner_scaled = new Bitmap(bw, bh, PixelFormat32bppPARGB);
        Graphics cg(g_banner_scaled);
        cg.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        cg.SetPixelOffsetMode(PixelOffsetModeHalf);
        { SolidBrush b(C_BG); cg.FillRectangle(&b, 0, 0, bw, bh); }
        ImageAttributes ia; ia.SetWrapMode(WrapModeTileFlipXY);
        if (g_art) {
            // PIC1 has a dark painted frame: use the inner 92 %
            const float fx = g_art->GetWidth() * 0.04f, fy = g_art->GetHeight() * 0.05f;
            const float iw = g_art->GetWidth() - 2 * fx, ih = g_art->GetHeight() - 2 * fy;
            const float s = std::max(bw / iw, bh / ih), vw = bw / s, vh = bh / s;
            const float sx = fx + std::max(0.f, std::min(iw - vw, iw * 0.64f - vw * 0.62f));
            const float sy = fy + std::max(0.f, std::min(ih - vh, ih * 0.02f));
            cg.DrawImage(g_art, RectF(0, 0, (REAL)bw, (REAL)bh), sx, sy, vw, vh, UnitPixel, &ia);
        } else if (g_side_art) {
            const float iw = (float)g_side_art->GetWidth(), ih = (float)g_side_art->GetHeight();
            const float dw = std::min((float)bw, std::max(bw * 0.58f, bh * iw / ih)), s = dw / iw, vh = std::min(ih, bh / s);
            const float sy = std::max(0.f, std::min(ih - vh, ih * 0.36f - vh / 2));
            cg.DrawImage(g_side_art, RectF(bw - dw, 0, dw, std::min((float)bh, ih * s)), 0, sy, iw, vh, UnitPixel, &ia);
        }
        {   // left: dark for the title
            LinearGradientBrush lb(PointF(-1, 0), PointF(bw * 0.62f, 0), Color(235, C_BG.GetR(), C_BG.GetG(), C_BG.GetB()),
                                   Color(0, C_BG.GetR(), C_BG.GetG(), C_BG.GetB()));
            cg.FillRectangle(&lb, 0, 0, (int)(bw * 0.62f), bh);
        }
        {   // bottom: into the page
            const float y0 = bh * 0.45f;
            LinearGradientBrush bb(PointF(0, y0 - 1), PointF(0, (REAL)bh), Color(0, C_BG.GetR(), C_BG.GetG(), C_BG.GetB()), C_BG);
            cg.FillRectangle(&bb, 0.f, y0, (REAL)bw, bh - y0);
        }
    }
    g.DrawImage(g_banner_scaled, r.X, r.Y);
}

static void draw_chevron(Graphics& g, float cx, float cy, float sz, const Color& c, bool up = false)
{
    Pen p(c, SF(1.8)); p.SetLineJoin(LineJoinRound); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    PointF pts[3] = { PointF(cx - sz, cy + (up ? sz / 2 : -sz / 2)), PointF(cx, cy + (up ? -sz / 2 : sz / 2)),
                      PointF(cx + sz, cy + (up ? sz / 2 : -sz / 2)) };
    g.DrawLines(&p, pts, 3);
}
static float slider_frac(int) { return (float)((g_msens - 0.1) / (4.0 - 0.1)); }
static std::wstring slider_text(int)
{
    wchar_t b[64];
    swprintf(b, 64, L"%.2fx", g_msens);
    return b;
}
static std::string key_text(int a, int k)
{
    if (a == -2) return g_mrelease.empty() ? "" : pretty(g_mrelease);
    return g_bind[a][k].empty() ? "" : pretty(g_bind[a][k]);
}

// The frame is drawn into a cached 32-bit DIB section and copied to the window with BitBlt. Graphics::DrawImage of a
// GDI+ bitmap onto the window DC took 10-15 ms per repaint (most of the paint time: hovering and scrolling felt
// sluggish). Every pixel is opaque (paint fills the background first), so BitBlt gives the same picture.
// LAUNCHER_FAST_PAINT=0: the old GDI+ copy.
static bool g_fast_paint = !getenv("LAUNCHER_FAST_PAINT") || strcmp(getenv("LAUNCHER_FAST_PAINT"), "0") != 0;
static HDC g_bb_dc = NULL; static HBITMAP g_bb_dib = NULL, g_bb_old = NULL; static Bitmap* g_bb = nullptr; static int g_bb_w = 0, g_bb_h = 0;
static Bitmap& backbuf(int w, int h)
{
    w = std::max(w, 1); h = std::max(h, 1);
    if (g_bb && g_bb_w == w && g_bb_h == h) return *g_bb;
    delete g_bb; g_bb = nullptr;
    if (g_bb_dc) { SelectObject(g_bb_dc, g_bb_old); DeleteObject(g_bb_dib); DeleteDC(g_bb_dc); g_bb_dc = NULL; g_bb_dib = NULL; }
    g_bb_w = w; g_bb_h = h;
    if (g_fast_paint) {
        BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        g_bb_dib = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (g_bb_dib && bits && (g_bb_dc = CreateCompatibleDC(NULL)) != NULL) {
            g_bb_old = (HBITMAP)SelectObject(g_bb_dc, g_bb_dib);
            g_bb = new Bitmap(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)bits);
            return *g_bb;
        }
        if (g_bb_dib) DeleteObject(g_bb_dib);
        g_bb_dib = NULL;
    }
    g_bb = new Bitmap(w, h, PixelFormat32bppPARGB);
    return *g_bb;
}
static void present_backbuf(HDC hdc, Graphics& g, Bitmap& bmp)
{
    if (g_bb_dc) { g.Flush(FlushIntentionSync); BitBlt(hdc, 0, 0, g_bb_w, g_bb_h, g_bb_dc, 0, 0, SRCCOPY); return; }
    Graphics screen(hdc);
    screen.DrawImage(&bmp, 0, 0);
}

static void paint(HDC hdc)
{
    RECT cr; GetClientRect(g_hw, &cr);
    Bitmap& bmp = backbuf(cr.right, cr.bottom);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    layout();
    const float cw = (float)cr.right, ch = (float)cr.bottom;
    { SolidBrush b(C_BG); g.FillRectangle(&b, 0.f, 0.f, cw, ch); }

    // ---- content (clipped to the viewport) ----
    g.SetClip(g_view);
    const float sc = g_scroll[g_page];
    for (int i = 0; i < (int)g_w.size(); i++) {      // row highlights under the labels
        const Widget& w = g_w[i];
        if (w.t != W_ROW || !visible(w)) continue;
        RectF r = wr(w);
        bool lit = i == g_hot && !w.disabled;
        if (!lit && g_hot >= 0 && g_w[g_hot].scroll && g_w[g_hot].t != W_ROW && !g_w[g_hot].disabled) {
            RectF h = wr(g_w[g_hot]);
            lit = h.Y >= r.Y && h.Y + h.Height <= r.Y + r.Height + 0.5f && h.X >= r.X;
        }
        if (lit) fill_rr(g, r, SF(8), Color(255, 31, 33, 37));
    }
    for (const Deco& d : g_deco) {
        RectF r = d.r; r.Y -= sc;
        if (r.Y + r.Height < g_view.Y || r.Y > g_view.Y + g_view.Height) continue;
        switch (d.kind) {
        case D_H1: text(g, W(d.s), f_h1, C_TEXT, r); break;
        case D_INTRO: text(g, W(d.s), f_small, C_DIM, r); break;
        case D_H2: {
            text(g, W(d.s), f_h2, C_ACCENT, r);
            break; }
        case D_KEYCOL: text(g, W(d.s), f_tiny, C_FAINT, r, AL_C); break;
        case D_LABEL: text(g, W(d.s), f_body, C_TEXT, r); break;
        case D_LABEL_DIM: text(g, W(d.s), f_body, C_FAINT, r); break;
        case D_NOTE: text(g, W(d.s), f_small, C_DIM, r, AL_L, false, true); break;
        case D_ABOUT_TITLE: text(g, W(d.s), f_btn, C_TEXT, r); break;
        case D_ABOUT_TEXT: text(g, W(d.s), f_body, C_DIM, r, AL_L, false, true); break;
        case D_PANEL: fill_rr(g, r, SF(8), C_PANEL); break;
        case D_REC: text(g, W(d.s), f_body, C_TEXT, r, AL_L, true, false); break;
        case D_TROPHY: lt_paint(g, d.s, r); break;
        case D_BANNER: draw_banner(g, r); break;
        case D_HERO: {
            RectF sh = r; sh.X += SF(2); sh.Y += SF(3);
            text(g, W(d.s), f_hero, Color(150, 0, 0, 0), sh, AL_L, false);
            text(g, W(d.s), f_hero, C_TEXT, r, AL_L, false);
            break; }
        case D_HERO_SUB: {   // "PC PORT · VERSION<tab>update state"
            const size_t tab = d.s.find('\t');
            const std::wstring a = W(d.s.substr(0, tab)), b = tab == std::string::npos ? L"" : W(d.s.substr(tab + 1));
            text(g, a, f_hero_sub, C_ACCENT, r);
            if (!b.empty()) {
                RectF m; g.MeasureString(a.c_str(), -1, f_hero_sub, PointF(0, 0), &m);
                const bool avail = d.s.find("available") != std::string::npos;
                RectF tm; g.MeasureString(b.c_str(), -1, f_small, PointF(0, 0), &tm);
                RectF chip(r.X + m.Width + SF(14), r.Y + (r.Height - SF(22)) / 2, tm.Width + SF(18), SF(22));
                fill_rr(g, chip, SF(11), avail ? C_ACCENT_DIM : Color(200, 40, 43, 48));
                text(g, b, f_small, avail ? C_ACCENT_HOT : C_DIM, chip, AL_C);
            }
            break; }
        case D_STATUS: text(g, W(d.s), f_status, C_TEXT, r); break;
        case D_STATUS_WARN: text(g, W(d.s), f_status, C_WARN, r); break;
        case D_BULLET: {
            SolidBrush dot(C_ACCENT);
            g.FillEllipse(&dot, r.X + SF(1), r.Y + SF(8), SF(6), SF(6));
            text(g, W(d.s), f_body, Color(255, 206, 209, 214), RectF(r.X + SF(18), r.Y, r.Width - SF(18), r.Height + SF(4)),
                 AL_L, false, true);
            break; }
        }
    }
    for (int i = 0; i < (int)g_w.size(); i++) {
        const Widget& w = g_w[i];
        if (!w.scroll || !visible(w)) continue;
        RectF r = wr(w);
        const bool hot = i == g_hot && !w.disabled;
        switch (w.t) {
        case W_ROW: break;
        case W_DROP: {
            const bool open = g_dd.open && g_dd.kind == w.id && (w.id != DD_SETTING || g_dd.idx == w.sub);
            fill_rr(g, r, SF(6), w.disabled ? C_PANEL : (hot || open) ? C_CTL_HOT : C_CTL);
            if (open) stroke_rr(g, r, SF(6), C_ACCENT, SF(1.2));
            const int cur = dd_sel(w.id, w.sub);
            const std::string lab = dd_label(w.id, w.sub, cur);
            const bool rec = dd_recommended(w.id, w.sub, cur);
            const float tagw = rec ? SF(96) : 0;
            text(g, W(lab), f_body, w.disabled ? C_FAINT : C_TEXT, RectF(r.X + SF(14), r.Y, r.Width - SF(44) - tagw, r.Height));
            if (rec) text(g, L"recommended", f_tiny, w.disabled ? C_FAINT : C_ACCENT, RectF(r.X + r.Width - SF(36) - tagw, r.Y, tagw, r.Height), AL_R);
            draw_chevron(g, r.X + r.Width - SF(20), r.Y + r.Height / 2, SF(5), w.disabled ? C_FAINT : C_DIM, open);
            break; }
        case W_SLIDER: {
            const float f = slider_frac(w.id);
            const float tx = r.X + SF(8), tw = r.Width - SF(100), ty = r.Y + r.Height / 2;
            fill_rr(g, RectF(tx, ty - SF(2), tw, SF(4)), SF(2), C_CTL_HOT);
            fill_rr(g, RectF(tx, ty - SF(2), tw * f, SF(4)), SF(2), C_ACCENT);
            const float kr = (hot || g_drag == w.id) ? SF(9) : SF(8);
            SolidBrush kb(g_drag == w.id ? C_ACCENT_HOT : C_TEXT);
            g.FillEllipse(&kb, tx + tw * f - kr, ty - kr, 2 * kr, 2 * kr);
            text(g, slider_text(w.id), f_body, C_TEXT, RectF(r.X + r.Width - SF(84), r.Y, SF(84), r.Height), AL_R);
            break; }
        case W_TOGGLE: {
            const bool on = w.id == TG_INVERT ? g_minv != 0 : false;
            fill_rr(g, r, r.Height / 2, on ? C_ACCENT : (hot ? C_CTL_HOT : C_CTL));
            if (!on) stroke_rr(g, r, r.Height / 2, C_BORDER, SF(1));
            const float d = r.Height - SF(8);
            SolidBrush kb(on ? C_ON_ACCENT : C_DIM);
            g.FillEllipse(&kb, on ? r.X + r.Width - d - SF(4) : r.X + SF(4), r.Y + SF(4), d, d);
            break; }
        case W_KEY: {
            const bool cap = (w.id == g_cap_a && w.sub == g_cap_k);
            const std::string t = key_text(w.id, w.sub);
            if (cap) fill_rr(g, r, SF(6), C_ACCENT_DIM);
            else if (t.empty()) { if (hot) fill_rr(g, r, SF(6), C_CTL); stroke_rr(g, r, SF(6), hot ? C_BORDER : Color(255, 44, 47, 52), SF(1)); }
            else fill_rr(g, r, SF(6), hot ? C_CTL_HOT : C_CTL);
            if (cap) stroke_rr(g, r, SF(6), C_ACCENT, SF(1.4));
            if (cap) text(g, L"Press a key\x2026", f_small, C_ACCENT_HOT, r, AL_C);
            else if (t.empty()) text(g, L"\x2014", f_body, C_FAINT, r, AL_C);
            else text(g, W(t), f_body, C_TEXT, r, AL_C);
            break; }
        case W_BUTTON: {
            if (w.id == BT_HOME_PLAY) {
                const bool down = i == g_press;
                fill_rr(g, r, SF(8), down ? C_ACCENT : hot ? C_ACCENT_HOT : C_ACCENT);
                text(g, L"PLAY", f_hero_play, C_ON_ACCENT, r, AL_C);
                break;
            }
            if (w.id == BT_HOME_UPDATE) {
                fill_rr(g, r, SF(6), hot ? C_ACCENT_HOT : C_ACCENT_DIM);
                text(g, W(w.title), f_btn, hot ? C_ON_ACCENT : C_TEXT, r, AL_C);
                break;
            }
            fill_rr(g, r, SF(6), hot ? C_CTL_HOT : C_CTL);
            stroke_rr(g, r, SF(6), C_BORDER, SF(1));
            text(g, W(w.title), f_btn, C_TEXT, r, AL_C);
            break; }
        default: break;
        }
    }
    g.ResetClip();

    // scrollbar
    if (g_content_h > g_view.Height + 1) {
        const float trackH = g_view.Height - SF(16);
        const float th = std::max(SF(40), trackH * g_view.Height / g_content_h);
        const float ty = g_view.Y + SF(8) + (trackH - th) * (g_scroll[g_page] / (g_content_h - g_view.Height));
        fill_rr(g, RectF(cw - SF(10), ty, SF(5), th), SF(2.5), Color(140, 120, 126, 134));
    }

    // ---- help strip (not on Home) ----
    if (g_page != P_HOME) {
        RectF fr(SF(SIDEBAR), ch - SF(FOOT), cw - SF(SIDEBAR), SF(FOOT));
        SolidBrush b(C_PANEL); g.FillRectangle(&b, fr);
        Pen ln(Color(255, 44, 47, 52), SF(1)); g.DrawLine(&ln, fr.X, fr.Y, fr.X + fr.Width, fr.Y);
        const float x = SF(SIDEBAR + PAD), w = fr.Width - SF(2 * PAD);
        std::wstring t1, t2;
        Color c1 = C_TEXT;
        if (g_cap_a != -1) {
            t1 = L"Press the key or mouse button to use";
            t2 = L"Any key works, including Esc. Click anywhere else to cancel.";
            c1 = C_ACCENT_HOT;
        } else if (!g_toast.empty() && GetTickCount() < g_toast_until) {
            t1 = g_toast; c1 = C_WARN;
        } else if (g_hot >= 0 && !g_w[g_hot].help.empty() && g_w[g_hot].t != W_NAV) {
            t1 = W(g_w[g_hot].title); t2 = W(g_w[g_hot].help);
        } else if (g_hot >= 0 && g_w[g_hot].t == W_KEY) {
            t1 = W(g_w[g_hot].title); t2 = L"Click to change. Right-click to clear (an empty row: to restore it).";
        } else {
            t2 = g_page == P_CONTROLS ? L"Hover over anything to see what it does. Changes are saved automatically."
               : L"Hover over a setting to see what it does. Changes are saved automatically and apply the next "
                 L"time the game starts.";
        }
        if (!t1.empty()) text(g, t1, f_btn, c1, RectF(x, fr.Y + SF(12), w, SF(22)));
        if (!t2.empty()) text(g, t2, f_small, C_DIM, RectF(x, fr.Y + (t1.empty() ? SF(14) : SF(36)), w, SF(36)),
                              AL_L, false, true);
    }

    // ---- sidebar ----
    {
        SolidBrush b(C_SIDEBAR); g.FillRectangle(&b, 0.f, 0.f, SF(SIDEBAR), ch);
        if (g_page != P_HOME) draw_sidebar_art(g, SF(SIDEBAR), ch);
        {   // the title, shrunk if the font is wider than the sidebar
            const float avail = SF(SIDEBAR - 46);
            RectF m; g.MeasureString(L"RESISTANCE", -1, f_title, PointF(0, 0), &m);
            if (m.Width > avail) {
                FontFamily ff; f_title->GetFamily(&ff);
                Font fsmall(&ff, f_title->GetSize() * avail / m.Width, f_title->GetStyle(), UnitPixel);
                text(g, L"RESISTANCE", &fsmall, C_TEXT, RectF(SF(24), SF(34), SF(SIDEBAR - 30), SF(44)));
            } else text(g, L"RESISTANCE", f_title, C_TEXT, RectF(SF(24), SF(34), SF(SIDEBAR - 30), SF(44)));
        }
        {   // a cyan rule with the "3" set into it
            SolidBrush rb(C_ACCENT_DIM); g.FillRectangle(&rb, SF(26), SF(86), SF(SIDEBAR - 56), SF(1.5));
            SolidBrush cb(C_SIDEBAR); g.FillRectangle(&cb, SF(22), SF(74), SF(30), SF(24));
            text(g, L"3", f_h1, C_ACCENT, RectF(SF(25), SF(72), SF(30), SF(28)), AL_L, true);
        }
        text(g, L"PC Port \x00B7 " + W(port_version()), f_tiny, C_FAINT, RectF(SF(26), SF(98), SF(SIDEBAR - 30), SF(18)));
        for (int i = 0; i < (int)g_w.size(); i++) {
            const Widget& w = g_w[i];
            if (w.t == W_NAV) {
                const bool sel = w.id == g_page, hot = i == g_hot;
                if (sel) fill_rr(g, w.r, SF(8), Color(255, 28, 38, 44));
                else if (hot) fill_rr(g, w.r, SF(8), Color(255, 22, 29, 34));
                if (sel) fill_rr(g, RectF(w.r.X, w.r.Y + SF(10), SF(3), w.r.Height - SF(20)), SF(1.5), C_ACCENT);
                text(g, W(w.title), f_nav, sel ? C_TEXT : hot ? Color(255, 205, 208, 212) : C_DIM,
                     RectF(w.r.X + SF(18), w.r.Y, w.r.Width - SF(18), w.r.Height));
            } else if (w.t == W_PLAY) {
                const bool hot = i == g_hot, down = i == g_press;
                fill_rr(g, w.r, SF(8), down ? C_ACCENT : hot ? C_ACCENT_HOT : C_ACCENT);
                text(g, L"PLAY", f_play, C_ON_ACCENT, w.r, AL_C);
            }
        }
    }

    // ---- dropdown list (on top of everything) ----
    if (g_dd.open) {
        RectF lr = g_dd.list;
        { GraphicsPath p; round_rect(p, RectF(lr.X + SF(2), lr.Y + SF(4), lr.Width, lr.Height), SF(8));
          SolidBrush sh(Color(110, 0, 0, 0)); g.FillPath(&sh, &p); }
        fill_rr(g, lr, SF(8), Color(255, 44, 47, 53));
        stroke_rr(g, lr, SF(8), C_BORDER, SF(1));
        const int n = dd_count(g_dd.kind, g_dd.idx), cur = dd_sel(g_dd.kind, g_dd.idx);
        for (int i = 0; i < n; i++) {
            RectF ir(lr.X + SF(4), lr.Y + SF(4) + i * g_dd.item_h, lr.Width - SF(8), g_dd.item_h);
            if (i == g_dd.hot) fill_rr(g, ir, SF(5), C_CTL_HOT);
            if (i == cur) fill_rr(g, RectF(ir.X + SF(4), ir.Y + ir.Height / 2 - SF(7), SF(3), SF(14)), SF(1.5), C_ACCENT);
            const bool rec = dd_recommended(g_dd.kind, g_dd.idx, i);
            const float tagw = rec ? SF(96) : 0;
            text(g, W(dd_label(g_dd.kind, g_dd.idx, i)), f_body, i == cur ? C_TEXT : Color(255, 214, 216, 220),
                 RectF(ir.X + SF(16), ir.Y, ir.Width - SF(20) - tagw, ir.Height));
            if (rec) text(g, L"recommended", f_tiny, C_ACCENT, RectF(ir.X + ir.Width - SF(8) - tagw, ir.Y, tagw, ir.Height), AL_R);
        }
    }

    // ---- offline shader scan progress (on top of everything) ----
    if (g_scan.active) {
        std::string phase; unsigned d, t; bool ran;
        AcquireSRWLockShared(&g_scan_lock);
        phase = g_scan.phase; d = g_scan.done; t = g_scan.total; ran = g_scan.ran;
        ReleaseSRWLockShared(&g_scan_lock);
        if (ran || GetTickCount() - g_scan.t0 >= 400) {   // a quick "already done" check never flashes the panel
            SolidBrush dim(Color(175, 6, 8, 10)); g.FillRectangle(&dim, 0.f, 0.f, cw, ch);
            const float pw = std::min(cw - SF(80), SF(580)), ph = SF(196);
            RectF pr((cw - pw) / 2, (ch - ph) / 2, pw, ph);
            fill_rr(g, pr, SF(10), C_PANEL); stroke_rr(g, pr, SF(10), C_BORDER, SF(1));
            const float ix = pr.X + SF(24), iw = pr.Width - SF(48);
            const bool hd = g_scan.kind == SCAN_HDUI, rm = g_scan.kind == SCAN_HDUI_REMOVE;
            text(g, rm ? L"Removing the HD UI pack" : hd ? L"Creating the HD UI pack" : L"Preparing shaders from your game files",
                 f_h2, C_TEXT, RectF(ix, pr.Y + SF(18), iw, SF(28)));
            std::string sub = !ran ? std::string("Checking the shader cache...")
                            : t ? phase + "  " + std::to_string(std::min(d, t)) + " / " + std::to_string(t)
                                : (phase.empty() ? std::string("scan") : phase) + "...";
            if (hd) {
                unsigned eta;
                AcquireSRWLockShared(&g_scan_lock); eta = g_scan.eta; ReleaseSRWLockShared(&g_scan_lock);
                sub = phase == "upscale" && t ? "Upscaling  " + std::to_string(std::min(d, t)) + " / " + std::to_string(t)
                    : phase == "download" ? std::string("Downloading the AI model (first time only)...")
                    : phase == "gpu" ? std::string("Checking the graphics card...")
                    : phase == "check" ? std::string("Testing the AI upscaler...")
                    : std::string("Reading the menu / HUD textures from your game files...");
                if (phase == "upscale" && eta && d < t) {
                    char b[64];
                    if (eta >= 3600) snprintf(b, sizeof b, "   about %u h %02u min left", eta / 3600, eta / 60 % 60);
                    else snprintf(b, sizeof b, "   about %u min left", std::max(1u, (eta + 59) / 60));
                    sub += b;
                }
            }
            if (rm) sub = "Removing...";
            text(g, W(sub), f_body, C_DIM, RectF(ix, pr.Y + SF(52), iw, SF(22)));
            RectF br(ix, pr.Y + SF(84), iw, SF(8));
            fill_rr(g, br, SF(4), C_CTL);
            if (t) fill_rr(g, RectF(br.X, br.Y, std::max(SF(8), br.Width * std::min(d, t) / t), br.Height), SF(4), C_ACCENT);
            else {   // total not known yet: a moving segment
                const float seg = br.Width / 4, pos = (float)((GetTickCount() / 8) % 1000) / 1000.f * (br.Width + seg) - seg;
                const float l = std::max(br.X, br.X + pos), r = std::min(br.X + br.Width, br.X + pos + seg);
                if (r > l) fill_rr(g, RectF(l, br.Y, r - l, br.Height), SF(4), C_ACCENT);
            }
            text(g, rm ? L"mods\\hd_ui is deleted; the game goes back to its own menu / HUD textures. "
                         L"This cannot be cancelled and takes a moment with a large pack."
                  : hd ? L"The menu and HUD textures are upscaled 2-4x by an AI model on the graphics card (the CPU if that fails) into mods\\hd_ui. "
                         L"Cancel keeps what is done; Create HD UI pack again continues from there."
                       : L"Once per install and after Rebuild shader cache: the shaders in your game files are added to the "
                         L"shader cache, so Compile shaders before playing covers the whole game. The game starts when done.",
                 f_small, C_FAINT, RectF(ix, pr.Y + SF(102), iw, SF(40)), AL_L, false, true);
            if (rm) g_scan.skip_btn = RectF();
            else {
                g_scan.skip_btn = RectF(pr.X + pr.Width - SF(24) - SF(150), pr.Y + ph - SF(50), SF(150), SF(34));
                fill_rr(g, g_scan.skip_btn, SF(7), C_CTL); stroke_rr(g, g_scan.skip_btn, SF(7), C_BORDER, SF(1));
                text(g, hd ? L"Cancel" : L"Skip for now", f_btn, C_TEXT, g_scan.skip_btn, AL_C);
            }
        } else g_scan.skip_btn = RectF();
    }

    present_backbuf(hdc, g, bmp);
}

// ---- interaction ----------------------------------------------------------
static void invalidate() { InvalidateRect(g_hw, NULL, FALSE); }

static void open_dropdown(const Widget& w)
{
    RECT cr; GetClientRect(g_hw, &cr);
    RectF a = wr(w);
    g_dd.open = true; g_dd.kind = w.id; g_dd.idx = w.sub; g_dd.anchor = a;
    g_dd.item_h = SF(32);
    const int n = dd_count(w.id, w.sub);
    const float h = n * g_dd.item_h + SF(8);
    // over the box, with the current choice where the box is (like a Windows menu)
    const int cur = dd_sel(w.id, w.sub);
    float y = a.Y + (a.Height - g_dd.item_h) / 2 - SF(4) - cur * g_dd.item_h;
    y = std::max(SF(8), std::min(y, (float)cr.bottom - SF(8) - h));
    g_dd.list = RectF(a.X, y, a.Width, h);
    g_dd.hot = dd_sel(w.id, w.sub);
}
static void close_dropdown() { g_dd.open = false; g_dd.hot = -1; }
static int dd_hit(float x, float y)
{
    const RectF& lr = g_dd.list;
    if (x < lr.X || x >= lr.X + lr.Width || y < lr.Y + SF(4) || y >= lr.Y + lr.Height - SF(4)) return -1;
    const int i = (int)((y - lr.Y - SF(4)) / g_dd.item_h);
    return i < dd_count(g_dd.kind, g_dd.idx) ? i : -1;
}

static void slider_set(int id, float x)
{
    for (const Widget& w : g_w) if (w.t == W_SLIDER && w.id == id) {
        RectF r = wr(w);
        const float tx = r.X + SF(8), tw = r.Width - SF(100);
        float f = (x - tx) / tw; f = std::max(0.0f, std::min(1.0f, f));
        int st = (int)lround((0.1 + f * 3.9) * 20); g_msens = std::max(2, std::min(80, st)) / 20.0;
    }
}
static void slider_commit(int) { ctl_save(); }

static void capture_done(const char* key)
{
    if (g_cap_a == -1) return;
    if (key) {
        if (g_cap_a == -2) { g_mrelease = key; }
        else {
            // one key, one action: a key taken from another action moves here
            std::string from; int from_a = -1;
            for (int a = 0; a < NACT; a++) for (int k = 0; k < NSLOT; k++)
                if (!_stricmp(g_bind[a][k].c_str(), key) && !(a == g_cap_a && k == g_cap_k)) {
                    g_bind[a][k].clear(); if (!g_acts[a].hidden) { from = g_acts[a].name; from_a = a; } }
            g_bind[g_cap_a][g_cap_k] = key;
            if (!from.empty()) toast(pretty(key) + " was removed from \"" + from + "\" and now does \"" + g_acts[g_cap_a].name + "\"."
                                     + (from_a >= 0 && act_required(from_a) && !act_keys(from_a)
                                        ? " \"" + from + "\" has no key now: right-click its box to restore it." : std::string()));
            else if (!_stricmp(key, g_mrelease.c_str()))
                toast("Note: " + pretty(key) + " also frees the mouse cursor in game.");
        }
        ctl_save();
    }
    g_cap_a = g_cap_k = -1;
    invalidate();
}

static const char* g_cmd = nullptr;     // command line (the --sim-* test hooks apply to re-detection too)

// Steam Deck (r2ac::detect_platform: SteamDeck=1, the APU name or the Jupiter / Galileo board): the 40 fps and 1280 x 800
// choices, larger PC menus / overlay for the 7-inch screen and Xbox button prompts (Steam Input's controller).
// The preset also picks 40 fps (the Deck's 40 Hz mode) and 30 fps menus to save battery.
static void deck_defaults(bool preset)
{
    if (!g_hwi.deck) return;
    dist_add_choice("fps", "30", "40  (Steam Deck at 40 Hz)", "40");
    dist_add_choice("window", "1280x720", "1280 x 800  (Steam Deck)", "1280x800");
    pick(S_WINDOW, "1280x800");
    auto pick_key = [](const char* key, const char* v) { if (Setting* s = dist_setting(key)) pick((int)(s - g_set.data()), v); };
    pick_key("uiscale", "150");
    pick_key("padglyphs", "xbox");
    if (preset) { pick(S_FPS, "40"); pick_key("menufps", "30"); }
}
static void deck_preset()
{
    g_force_deck = true;
    detect_hardware(g_cmd);
    g_force_deck = false;
    deck_defaults(true);
    for (auto& s : g_set) s.sel = s.def;
    save_settings();
    toast("Steam Deck preset: " + g_rec_desc + ", 40 fps, 1280 x 800, UI 150%");
}
// Remaster: handheld preset (any handheld PC): the Deck preset's choices, then FSR 3.1 Quality at the 720p render
// resolution and 60 or 40 fps. Uses existing settings only.
static void handheld_preset()
{
    const int r = MessageBoxA(g_hw, "Handheld preset (1280 x 800, FSR 3.1 Quality).\n\nYes = 60 fps (60 Hz screen).\n"
                              "No = 40 fps (40 Hz mode, longer battery life).", "Preset: Handheld 800p",
                              MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return;
    g_force_deck = true;
    detect_hardware(g_cmd);
    g_force_deck = false;
    deck_defaults(true);
    pick(S_RES, "1"); pick(S_FSR, "1"); pick(S_UPSCALE, "0.667"); pick(S_FPS, r == IDYES ? "60" : "40");
    for (auto& s : g_set) s.sel = s.def;
    save_settings();
    toast("Handheld preset: " + g_rec_desc + ", FSR 3.1 Quality, " + (r == IDYES ? "60" : "40") +
          " fps, 1280 x 800, UI 150%");
}
static void restore_graphics()
{
    detect_hardware(g_cmd);
    deck_defaults(false);
    for (auto& s : g_set) s.sel = s.def;
    save_settings();
    toast("Recommended for your PC: " + g_rec_desc);
}

// x86-64-v3 (Haswell / Zen and newer: AVX2, FMA, BMI1/2, LZCNT, MOVBE, F16C) with OS AVX
// support -- what the shipped build needs. Without it run.bat starts
// build_baseline\Resistance3.exe when that build exists (build_cpu.bat baseline).
static bool cpu_is_x86_64_v3()
{
    int r[4];
    __cpuid(r, 0); if (r[0] < 7) return false;
    __cpuid(r, 1);
    const unsigned c1 = (unsigned)r[2];
    if (!(c1 >> 27 & 1) || !(c1 >> 28 & 1) || !(c1 >> 12 & 1) || !(c1 >> 22 & 1) || !(c1 >> 29 & 1)) return false;
    if ((_xgetbv(0) & 6) != 6) return false;
    __cpuidex(r, 7, 0);
    if (!((unsigned)r[1] >> 5 & 1) || !((unsigned)r[1] >> 8 & 1) || !((unsigned)r[1] >> 3 & 1)) return false;
    __cpuid(r, 0x80000001);
    return ((unsigned)r[2] >> 5 & 1) != 0;
}

// RSX_CLAIM_FOREGROUND=0 in the environment also stops the launcher granting the foreground (settings.bat is
// rewritten by save_settings() before each launch and never carries it, so only the environment counts). The game is a grandchild (launcher -> run.bat's cmd -> game), so its PID is not
// known here and the grant has to be ASFW_ANY; it lasts only until the next input or foreground change.
static void allow_game_foreground()
{
    char v[8] = "";
    if (GetEnvironmentVariableA("RSX_CLAIM_FOREGROUND", v, sizeof v) && v[0] == '0') return;
    AllowSetForegroundWindow(ASFW_ANY);
}

// The checks run.bat makes before it starts the game: "" when it can start, else what is missing. run.bat always
// needs build\Resistance3.exe, then runs PORT_GAME_EXE (environment; relative to the port folder) or, on a CPU
// without AVX2, build_baseline\Resistance3.exe when that exists.
static std::string game_files_missing()
{
    auto exists = [](const std::string& p) { return GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES; };
    if (!exists(path_of("build\\Resistance3.exe")))
        return "The game is not built yet (build\\Resistance3.exe is missing). Run Setup.bat first.";
    char exe[MAX_PATH] = "";
    const DWORD n = GetEnvironmentVariableA("PORT_GAME_EXE", exe, sizeof exe);
    if (n > 0 && n < sizeof exe) {
        const bool abs = (exe[0] && exe[1] == ':') || (exe[0] == '\\' && exe[1] == '\\');
        if (!exists(abs ? std::string(exe) : path_of(exe)))
            return std::string("PORT_GAME_EXE is set to ") + exe + ", which does not exist. Build it or clear PORT_GAME_EXE.";
    }
    if (!exists(path_of("game\\EBOOT.elf")))
        return "The game program game\\EBOOT.elf is missing. Run Setup.bat again to decrypt it from your copy.";
    int src = PORT_GF_DEFAULT;
    const std::string gf = gf_dir(&src), bad = port_gamefiles_problem(gf, k_gf_required);
    if (!bad.empty())
        return "Your game files were not found. " + bad + "\n\n" +
               (src == PORT_GF_ENV ? "This folder comes from the PS3_VFS_ROOT environment variable."
                : src == PORT_GF_SETTING ? "This folder is set in Saves & tools > Game files folder. Is its drive connected?"
                                         : "Run Setup.bat again, or set Saves & tools > Game files folder if you moved them.");
    return "";
}

static void play_launch()
{
    lx_auto_backup();                       // launcher_extra.inc
    SetEnvironmentVariableA("PORT_CPU_V3", cpu_is_x86_64_v3() ? "1" : "0");   // read by run.bat
    // The game window appears after this window is gone; let it take the foreground
    // (RSX_CLAIM_FOREGROUND in rsx_null_backend.c does the rest). Harmless if refused.
    allow_game_foreground();
    // run.bat runs hidden, so its own missing-file messages (and their pause) would never be seen
    const std::string missing = game_files_missing();
    if (!missing.empty()) {
        MessageBoxA(g_hw, missing.c_str(), "Launcher", MB_ICONERROR);
        return;
    }
    if ((INT_PTR)ShellExecuteA(g_hw, "open", path_of("run.bat").c_str(), NULL, g_dir, SW_HIDE) <= 32) {
        MessageBoxA(g_hw, "Could not start run.bat. Is the game built? (Run Setup.bat first.)", "Launcher", MB_ICONERROR);
        return;
    }
    DestroyWindow(g_hw);
}

// "Rebuild shader cache": deletes the driver-specific compiled caches, keeps the shader lists that say what to build
// (shadercache\rpcs3\shaders_cache\pipelines, raw, and the native renderer's variant / program lists). run.bat restores
// missing files from the %LOCALAPPDATA% backup, so the same files go there too.
#define SHC_GAME_EXE "Resistance3.exe"
#define SHC_BACKUP_DIR "Resistance3Port\\shadercache"
static const char* const g_shc_rebuild_files[] = {
    "rpcs3\\shaders_cache\\vk_pipeline_cache.bin",       // RPCS3 renderer: VkPipelineCache (driver blobs)
    "rpcs3\\shaders_cache\\vk_pipeline_cache.bin.tmp",
    "rpcs3\\shaders_cache\\r2_gpu_stamp.txt",            // which GPU / driver built it
    "rpcs3\\shaders_cache\\r2_pipelines.foz",            // Fossilize database (R2_FOSSILIZE)
    "rpcs3\\shaders_cache\\r3_pipelines.foz",
    "rpcs3\\shaders_cache\\shaderscan.stamp",         // offline shader scan done (runs again on the next Play)
    "vk_pipeline_cache.bin",                               // native Vulkan renderer: VkPipelineCache
};
static bool shc_game_running()
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe; pe.dwSize = sizeof pe;
    bool found = false;
    for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe))
        found = _wcsicmp(pe.szExeFile, L"" SHC_GAME_EXE) == 0;
    CloseHandle(snap);
    return found;
}
static void rebuild_shader_cache()
{
    if (shc_game_running()) {
        MessageBoxA(g_hw, "The game is running. Close it first, then rebuild the shader cache.", "Rebuild shader cache", MB_ICONINFORMATION);
        return;
    }
    if (MessageBoxA(g_hw, "Delete the compiled shader caches for your graphics driver?\n\n"
                    "The list of shaders the game has used is kept: the next time you play, every shader is compiled again "
                    "(with \"Compile shaders before playing\" on, before play begins - this can take a minute).\n\n"
                    "Deleted from shadercache\\ and its backup in %LOCALAPPDATA%\\" SHC_BACKUP_DIR ":\n"
                    "  rpcs3\\shaders_cache\\vk_pipeline_cache.bin, r2_gpu_stamp.txt, *.foz\n"
                    "  vk_pipeline_cache.bin (native Vulkan renderer)\n\n"
                    "With shaderscan.exe installed, the game files are also scanned for shaders again before the next start.",
                    "Rebuild shader cache", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    std::vector<std::string> roots = { path_of("shadercache") };
    char la[MAX_PATH];
    if (GetEnvironmentVariableA("LOCALAPPDATA", la, MAX_PATH)) roots.push_back(std::string(la) + "\\" SHC_BACKUP_DIR);
    int n = 0, failed = 0; unsigned long long bytes = 0;
    for (const std::string& r : roots)
        for (const char* f : g_shc_rebuild_files) {
            const std::string p = r + "\\" + f;
            WIN32_FILE_ATTRIBUTE_DATA fa;
            if (!GetFileAttributesExA(p.c_str(), GetFileExInfoStandard, &fa)) continue;
            if (DeleteFileA(p.c_str())) { n++; bytes += ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow; }
            else failed++;
        }
    char b[200];
    if (failed) snprintf(b, sizeof b, "Shader cache: %d file(s) deleted, %d could not be deleted (in use?).", n, failed);
    else if (n) snprintf(b, sizeof b, "Shader cache cleared (%d file(s), %.0f MB). Shaders are rebuilt the next time you play.", n, bytes / 1048576.0);
    else snprintf(b, sizeof b, "The shader cache was already empty. Shaders are built the next time you play.");
    toast(b);
}

// ---- offline shader scan (shaderscan.exe; contract: scratch\shaderscan_launcher_contract.md) ----
// When shaderscan.exe is next to the launcher (or in tools\), Play first lets it add the shaders found in the game
// files to shadercache\rpcs3\shaders_cache (once: it leaves shaderscan.stamp there, which Rebuild shader cache
// deletes), then starts the game, whose start-up preload ("Compile shaders before playing") compiles them. The scan
// runs on a worker thread and the window keeps pumping messages; Skip for now kills it (it runs again next time).
static std::string shaderscan_exe()
{
    for (const char* p : { "shaderscan.exe", "tools\\shaderscan.exe" })
        if (GetFileAttributesA(path_of(p).c_str()) != INVALID_FILE_ATTRIBUTES) return path_of(p);
    return {};
}
static void scan_line(const std::string& l, FILE* log)
{
    if (l.empty()) return;
    char ph[32] = ""; unsigned d = 0, t = 0;
    const bool prog = sscanf(l.c_str(), "@progress %31s %u %u", ph, &d, &t) == 3 ||
                      sscanf(l.c_str(), "[%31[^]]] %u/%u", ph, &d, &t) == 3;
    bool changed = false;
    AcquireSRWLockExclusive(&g_scan_lock);
    if (prog) { changed = g_scan.phase != ph; g_scan.phase = ph; g_scan.done = d; g_scan.total = t; }
    else if (!strncmp(l.c_str(), "@error ", 7)) g_scan.error = l.substr(7);
    else if (!strncmp(l.c_str(), "@summary ", 9)) g_scan.summary = l.substr(9);
    else if (!strncmp(l.c_str(), "@eta ", 5)) g_scan.eta = (unsigned)strtoul(l.c_str() + 5, NULL, 10);
    else if (!strncmp(l.c_str(), "shaderscan: ", 12)) g_scan.error = l.substr(12);
    ReleaseSRWLockExclusive(&g_scan_lock);
    if (log && (!prog || changed || d == t)) { fprintf(log, "%s\n", l.c_str()); fflush(log); }
    if (prog) {
        static DWORD last = 0;
        const DWORD now = GetTickCount();
        if (changed || d == t || now - last >= 50) { last = now; PostMessageA(g_hw, WM_SCAN_PROGRESS, 0, 0); }
    }
}
// Runs one shaderscan command with stdout + stderr on a pipe; returns its exit code (-1: could not run / timed out).
static int scan_exec(std::string cl, DWORD timeout_ms, FILE* log)
{
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si = {}; si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = wr;
    PROCESS_INFORMATION pi = {};
    if (log) { fprintf(log, "> %s\n", cl.c_str()); fflush(log); }
    if (!CreateProcessA(NULL, &cl[0], NULL, NULL, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, g_dir, &si, &pi)) {
        if (log) fprintf(log, "could not start it (error %lu)\n", GetLastError());
        CloseHandle(rd); CloseHandle(wr); return -1;
    }
    CloseHandle(wr); CloseHandle(pi.hThread);
    AcquireSRWLockExclusive(&g_scan_lock);
    g_scan.proc = pi.hProcess;
    if (g_scan.cancel) TerminateProcess(pi.hProcess, 1);
    ReleaseSRWLockExclusive(&g_scan_lock);
    bool timed_out = false;
    if (timeout_ms != INFINITE && WaitForSingleObject(pi.hProcess, timeout_ms) == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1); timed_out = true;
    }
    std::string line; char buf[4096]; DWORD n = 0;
    while (ReadFile(rd, buf, sizeof buf, &n, NULL) && n)
        for (DWORD i = 0; i < n; i++) {
            if (buf[i] == '\r' || buf[i] == '\n') { scan_line(line, log); line.clear(); }
            else if (line.size() < 4096) line += buf[i];
        }
    scan_line(line, log);
    CloseHandle(rd);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    AcquireSRWLockExclusive(&g_scan_lock);
    g_scan.proc = NULL;
    ReleaseSRWLockExclusive(&g_scan_lock);
    CloseHandle(pi.hProcess);
    if (log) { fprintf(log, "exit %d%s\n", (int)code, timed_out ? " (timed out)" : ""); fflush(log); }
    return timed_out ? -1 : (int)code;
}
static DWORD WINAPI scan_thread(LPVOID)
{
    const std::string exe = shaderscan_exe(), out = path_of("shadercache\\rpcs3\\shaders_cache");
    CreateDirectoryA(path_of("logs").c_str(), NULL);
    FILE* log = fopen(path_of("logs\\shaderscan.log").c_str(), "w");
    // --check: 0 = this version already seeded the cache, 1 = run it; anything else (or > 10 s) = skip this time
    int rc = scan_exec("\"" + exe + "\" --check --out \"" + out + "\"", 10000, log);
    bool cancelled;
    AcquireSRWLockShared(&g_scan_lock); cancelled = g_scan.cancel; ReleaseSRWLockShared(&g_scan_lock);
    if (rc == 1 && !cancelled) {
        AcquireSRWLockExclusive(&g_scan_lock); g_scan.ran = true; g_scan.phase = "scan"; ReleaseSRWLockExclusive(&g_scan_lock);
        PostMessageA(g_hw, WM_SCAN_PROGRESS, 0, 0);
        // a game files folder elsewhere (Saves & tools): shaderscan reads <--game>\gamefiles or <--game> itself, and the
        // program from <port>\game, given as --eboot when --game is that folder
        int gsrc = PORT_GF_DEFAULT;
        const std::string gf = gf_dir(&gsrc);
        const std::string game_arg = gsrc == PORT_GF_DEFAULT || port_gamefiles_same(gf, path_of("gamefiles"))
            ? "--game \"" + std::string(g_dir) + "\""
            : "--game \"" + gf + "\" --eboot \"" + path_of("game\\EBOOT.elf") + "\"";
        rc = scan_exec("\"" + exe + "\" " + game_arg + " --out \"" + out + "\" --progress", INFINITE, log);
    } else rc = 0;
    g_scan.exit_code = rc;
    if (log) fclose(log);
    PostMessageA(g_hw, WM_SCAN_DONE, 0, 0);
    return 0;
}
static void scan_cancel()
{
    if (g_scan.kind == SCAN_HDUI_REMOVE) return;   // never ended: after its rename the pack is gone, the rest is deleting
    AcquireSRWLockExclusive(&g_scan_lock);
    g_scan.cancel = true;
    if (g_scan.proc) TerminateProcess(g_scan.proc, 1);
    ReleaseSRWLockExclusive(&g_scan_lock);
}
static void scan_finish()
{
    if (g_scan.thread) { WaitForSingleObject(g_scan.thread, INFINITE); CloseHandle(g_scan.thread); g_scan.thread = NULL; }
    KillTimer(g_hw, 2);
    taskbar::clear(g_hw);
    g_scan.active = false;
    if (g_scan.kind == SCAN_HDUI_REMOVE) {
        const bool ok = g_scan.exit_code == 0 && !hdui_have_pack();
        for (auto& s : g_set)
            if (!strcmp(s.key, "hdui")) s.sel = 0;
        save_settings();
        if (g_scan.quit) { DestroyWindow(g_hw); return; }
        InvalidateRect(g_hw, NULL, FALSE);
        if (ok) toast("HD UI pack removed; HD UI pack is off.");
        else MessageBoxA(g_hw, ("mods\\hd_ui could not be removed:\n\n" +
                                (g_scan.error.empty() ? std::string("unknown error (exit ") + std::to_string(g_scan.exit_code) + "; is the game running?)"
                                                      : g_scan.error) +
                                "\n\nHD UI pack is off. Details: logs\\hd_ui_remove.log.").c_str(),
                         "HD UI pack", MB_OK | MB_ICONWARNING);
        return;
    }
    if (g_scan.quit) { DestroyWindow(g_hw); return; }
    if (g_scan.kind == SCAN_HDUI) {
        InvalidateRect(g_hw, NULL, FALSE);
        if (g_scan.cancel) {
            toast(hdui_have_pack() ? "Cancelled: the HD UI pack keeps what was done (Create HD UI pack continues it)."
                                   : "Cancelled.");
            return;
        }
        if (g_scan.exit_code == 0) {
            for (auto& s : g_set)
                if (!strcmp(s.key, "hdui"))
                    for (size_t i = 0; i < s.choices.size(); i++) if (!strcmp(s.choices[i].value, "1")) s.sel = (int)i;
            save_settings();
            MessageBoxA(g_hw, ((g_scan.summary.empty() ? std::string("The HD UI pack is ready.") : g_scan.summary) +
                               "\n\nHD UI pack is now on (Advanced > HD UI pack). Your own copy: don't share mods\\hd_ui.").c_str(),
                        "HD UI pack", MB_OK | MB_ICONINFORMATION);
        } else {
            MessageBoxA(g_hw, ("The HD UI pack could not be made:\n\n" +
                               (g_scan.error.empty() ? std::string("unknown error (exit ") + std::to_string(g_scan.exit_code) + ")"
                                                     : g_scan.error) +
                               "\n\nDetails: logs\\hd_ui_pack.log. The game is unchanged.").c_str(),
                        "HD UI pack", MB_OK | MB_ICONWARNING);
        }
        return;
    }
    play_launch();    // the game starts also when the scan failed or was skipped (logs\shaderscan.log has the details)
}

// ---- HD UI pack (Saves & tools > Create HD UI pack): HDUIPack.exe (project\\hd_ui_pack.cpp) reads the menu / HUD
// textures from the game's archives, upscales them with Real-ESRGAN on the graphics card, the CPU if that fails (tools\hdui_upscaler, SHA-256 checked) and
// writes mods\\hd_ui, which the renderer loads with RSX_HD_UI=1. Same progress panel as the shader scan.
static std::string hdui_exe() { return path_of("HDUIPack.exe"); }
static bool hdui_have_pack()
{
    return GetFileAttributesA(path_of("mods\\hd_ui\\pack.tsv").c_str()) != INVALID_FILE_ATTRIBUTES;
}
// "HDUIPack.exe --status" (reads two small files, starts nothing on the GPU): where the next run upscales: "gpu" (the
// graphics card; what it does not make, on the CPU) or "cpu" (an earlier run failed on the graphics card:
// tools\upscaler\gpu_fault.txt) ("" = could not ask); note: why.
static std::string hdui_gpu_status(std::string& note)
{
    note.clear();
    std::string cl = "\"" + hdui_exe() + "\" --status", out;
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 1 << 16)) return "";
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si = {}; si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = si.hStdError = wr;
    PROCESS_INFORMATION pi = {};
    const BOOL ok = CreateProcessA(NULL, &cl[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, g_dir, &si, &pi);
    CloseHandle(wr);
    if (ok) {
        if (WaitForSingleObject(pi.hProcess, 5000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
        char buf[4096]; DWORD n = 0;
        while (out.size() < 65536 && ReadFile(rd, buf, sizeof buf, &n, NULL) && n) out.append(buf, n);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    CloseHandle(rd);
    const size_t at = out.find("@gpu ");
    if (at == std::string::npos) return "";
    std::string l = out.substr(at + 5, out.find_first_of("\r\n", at) - at - 5);
    const size_t sp = l.find(' ');
    if (sp != std::string::npos) note = l.substr(sp + 1);
    return l.substr(0, sp);
}
static DWORD WINAPI hdui_thread(LPVOID)
{
    CreateDirectoryA(path_of("logs").c_str(), NULL);
    FILE* log = fopen(path_of("logs\\hd_ui_pack.log").c_str(), "w");
    AcquireSRWLockExclusive(&g_scan_lock); g_scan.ran = true; g_scan.phase = "read"; ReleaseSRWLockExclusive(&g_scan_lock);
    PostMessageA(g_hw, WM_SCAN_PROGRESS, 0, 0);
    int gsrc = PORT_GF_DEFAULT;
    const std::string gf = gf_dir(&gsrc);     // a game files folder elsewhere (Saves & tools): tell HDUIPack where
    g_scan.exit_code = scan_exec("\"" + hdui_exe() + "\"" + (gsrc == PORT_GF_DEFAULT ? std::string() : " --game \"" + gf + "\""),
                                 INFINITE, log);
    // Cancel ended it (and with it the upscaler) on purpose: its "upscaler running" marker must not read as a PC that
    // froze while upscaling once the PC restarts
    if (g_scan.cancel) DeleteFileA(path_of("tools\\upscaler\\upscaler_running.txt").c_str());
    if (log) fclose(log);
    PostMessageA(g_hw, WM_SCAN_DONE, 0, 0);
    return 0;
}
// The shared start of the progress panel's worker (shader scan, HD UI pack create / remove): nothing of an earlier
// run (a Cancel, its summary or error) carries over.
static void scan_begin(int kind, LPTHREAD_START_ROUTINE fn)
{
    g_scan.kind = kind;
    AcquireSRWLockExclusive(&g_scan_lock);
    g_scan.cancel = g_scan.ran = g_scan.quit = false;
    g_scan.phase.clear(); g_scan.error.clear(); g_scan.summary.clear(); g_scan.done = g_scan.total = g_scan.eta = 0;
    ReleaseSRWLockExclusive(&g_scan_lock);
    g_scan.exit_code = 0;
    g_scan.t0 = GetTickCount();
    g_scan.active = true;
    g_scan.thread = CreateThread(NULL, 0, fn, NULL, 0, NULL);
    if (g_scan.thread) { SetTimer(g_hw, 2, 100, NULL); InvalidateRect(g_hw, NULL, FALSE); return; }
    g_scan.active = false;
}
static void hdui_start()
{
    if (g_scan.active) return;
    if (GetFileAttributesA(hdui_exe().c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxA(g_hw, "HDUIPack.exe is missing next to the launcher (build.bat makes it).", "HD UI pack", MB_OK | MB_ICONWARNING);
        return;
    }
    // the upscaler keeps the CPU busy: never next to the game
    if (shc_game_running()) {
        MessageBoxA(g_hw, "The game is running. Close it first, then create the HD UI pack: the AI upscaler keeps the "
                          "graphics card and CPU busy.", "HD UI pack", MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::string note;
    const std::string mode = hdui_gpu_status(note);
    std::string msg = hdui_have_pack()
        ? "Update the HD UI pack?\n\nOnly textures that are not in mods\\hd_ui yet are made."
        : "Create the HD UI pack?\n\nThe menu and HUD textures in your game files are upscaled 2-4x by an AI model "
          "(Real-ESRGAN; its 45 MB download the first time) on the graphics card, usually in a few minutes, and needs several GB of disk "
          "(mods\\hd_ui). You can cancel at any time and continue later.";
    msg += mode == "cpu"
        ? "\n\nIt runs on the CPU (about 1-2 hours on a 6-core CPU), at low priority: the PC stays usable, only slower."
        : "\n\nIf the graphics card fails (a driver error or reset), the AI upscaler is stopped at once and the rest is made "
          "on the CPU (slower); later runs then use the CPU.";
    if (!note.empty()) msg += "\n\nNote: " + note;
    if (MessageBoxA(g_hw, msg.c_str(), "HD UI pack", MB_OKCANCEL | (mode == "cpu" && !note.empty() ? MB_ICONWARNING : MB_ICONINFORMATION)) != IDOK) return;
    save_settings();
    scan_begin(SCAN_HDUI, hdui_thread);
}
// Remove runs on the worker too (a multi-GB pack takes a while to delete) and has no Cancel: HDUIPack --remove first
// renames mods\hd_ui away, so ending it later would only leave files behind.
static DWORD WINAPI hdui_remove_thread(LPVOID)
{
    CreateDirectoryA(path_of("logs").c_str(), NULL);
    FILE* log = fopen(path_of("logs\\hd_ui_remove.log").c_str(), "w");
    AcquireSRWLockExclusive(&g_scan_lock); g_scan.ran = true; g_scan.phase = "remove"; ReleaseSRWLockExclusive(&g_scan_lock);
    PostMessageA(g_hw, WM_SCAN_PROGRESS, 0, 0);
    if (GetFileAttributesA(hdui_exe().c_str()) != INVALID_FILE_ATTRIBUTES)
        g_scan.exit_code = scan_exec("\"" + hdui_exe() + "\" --remove", INFINITE, log);
    else { lx_delete_tree(path_of("mods\\hd_ui")); g_scan.exit_code = 0; }
    if (log) fclose(log);
    PostMessageA(g_hw, WM_SCAN_DONE, 0, 0);
    return 0;
}
static void hdui_remove()
{
    if (g_scan.active) return;
    if (MessageBoxA(g_hw, "Remove the HD UI pack (mods\\hd_ui)?\n\nThe game goes back to its own menu / HUD textures. "
                          "Making it again takes the full time.", "HD UI pack", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    scan_begin(SCAN_HDUI_REMOVE, hdui_remove_thread);
}

static void play()
{
    if (g_scan.active) return;
    save_settings(); ctl_save();
    if (!g_scan.checked && !shaderscan_exe().empty()) {
        g_scan.checked = true;
        scan_begin(SCAN_SHADERS, scan_thread);
        if (g_scan.active) return;
    }
    play_launch();
}

static void click(int i, float x, float y)
{
    const Widget& w = g_w[i];
    if (w.disabled) return;
    switch (w.t) {
    case W_NAV: if (g_page != w.id) { g_page = w.id; close_dropdown(); } break;
    case W_PLAY: play(); return;
    case W_DROP: open_dropdown(w); break;
    case W_SLIDER: g_drag = w.id; SetCapture(g_hw); slider_set(w.id, x); break;
    case W_TOGGLE: if (w.id == TG_INVERT) { g_minv = !g_minv; ctl_save(); } break;
    case W_KEY: g_cap_a = w.id; g_cap_k = w.sub; break;
    case W_BUTTON:
        if (extra_click(w.id, w.sub)) break;    // launcher_extra.inc
        if (w.id == BT_RESET_CTL) {
            if (MessageBoxA(g_hw, "Put every key, mouse and controller option back to its default?", "Controls",
                            MB_YESNO | MB_ICONQUESTION) == IDYES) { ctl_defaults(); ctl_save(); toast("Controls restored to their defaults."); }
        } else if (w.id == BT_RESET_GFX) restore_graphics();
        else if (w.id == BT_DECK) deck_preset();
        else if (w.id == BT_HOME_PLAY) { play(); return; }
        else if (w.id == BT_HOME_UPDATE) dist_offer_update();
        else if (w.id == BT_HOME_SETTINGS) { g_page = P_DISPLAY; close_dropdown(); }
        else if (w.id == BT_HANDHELD) handheld_preset();
        else if (w.id == BT_FOLDER) ShellExecuteA(g_hw, "open", g_dir, NULL, NULL, SW_SHOWNORMAL);
        else if (w.id == BT_REPORT) port_report_ui(g_hw);
        else if (w.id == BT_SHARE_COPY) sharecode::copy_ui();
        else if (w.id == BT_SHARE_PASTE) sharecode::paste_ui();
        else if (w.id == BT_ADD_STEAM) {
            const std::string m = steamsc::add("Resistance 3");
            MessageBoxA(g_hw, m.c_str(), "Add to Steam", MB_OK | MB_ICONINFORMATION);
        }
        else if (w.id == BT_COMPENDIUM) {
            const std::string c = path_of("compendium\\index.html");
            if (GetFileAttributesA(c.c_str()) != INVALID_FILE_ATTRIBUTES) ShellExecuteA(g_hw, "open", c.c_str(), NULL, NULL, SW_SHOWNORMAL);
            else MessageBoxA(g_hw, "The Compendium is made by Setup from your own game files, after the build.\n\nRun Setup again to make it (the game is not rebuilt when nothing changed).", "Compendium", MB_OK | MB_ICONINFORMATION);
        }
        else if (w.id == BT_LOGS) { CreateDirectoryA(path_of("logs").c_str(), NULL);
                                    ShellExecuteA(g_hw, "open", path_of("logs").c_str(), NULL, NULL, SW_SHOWNORMAL); }
        else if (w.id == BT_CONTROLS_TXT) { ctl_save(); ShellExecuteA(g_hw, "open", "notepad.exe", path_of("controls.txt").c_str(), NULL, SW_SHOWNORMAL); }
        else if (w.id == BT_SAVES) {
            const char* p = getenv("PS3_GAMEDATA_ROOT");
            std::string d = (p && *p) ? std::string(p) : path_of("gamedata");
            for (const char* part : { "\\dev_hdd0", "\\home", "\\00000001", "\\savedata" }) {
                d += part; CreateDirectoryA(d.c_str(), NULL);
            }
            ShellExecuteA(g_hw, "open", d.c_str(), NULL, NULL, SW_SHOWNORMAL);
        } else if (w.id == BT_SHOTS) { CreateDirectoryA(path_of("screenshots").c_str(), NULL);
                                       ShellExecuteA(g_hw, "open", path_of("screenshots").c_str(), NULL, NULL, SW_SHOWNORMAL); }
        else if (w.id == BT_REBUILD_SHADERS) rebuild_shader_cache();
        else if (w.id == BT_RESET_ALL) {
            if (MessageBoxA(g_hw, "Put every launcher setting (display, graphics, PC options, keys and mouse) back to its "
                            "default? Saved games are not touched.", "Reset", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                ctl_defaults(); ctl_save(); restore_graphics(); toast("Everything reset to defaults.");
            }
        }
        break;
    default: break;
    }
    (void)y;
    invalidate();
}

static void set_hot(int i)
{
    if (i == g_hot) return;
    g_hot = i; invalidate();
}

static void scroll_by(float d)
{
    if (g_content_h <= g_view.Height) return;
    g_scroll[g_page] = std::max(0.0f, std::min(g_scroll[g_page] + d, g_content_h - g_view.Height));
    invalidate();
}

static void make_scale(HWND hw)
{
    UINT dpi = 96;
    typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
    static GetDpiForWindowFn fn = (GetDpiForWindowFn)(void*)GetProcAddress(GetModuleHandleA("user32.dll"), "GetDpiForWindow");
    if (fn && hw) dpi = fn(hw);
    else { HDC dc = GetDC(NULL); dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(NULL, dc); }
    g_s = dpi / 96.0;
    make_fonts();
}

static LRESULT CALLBACK wndproc(HWND hw, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_scan.active) {   // offline shader scan running: only Skip for now / closing the window
        switch (msg) {
        case WM_LBUTTONDOWN:
            if (g_scan.skip_btn.Contains((float)GET_X_LPARAM(lp), (float)GET_Y_LPARAM(lp))) scan_cancel();
            return 0;
        case WM_KEYDOWN: if (wp == VK_ESCAPE) scan_cancel(); return 0;
        case WM_MOUSEMOVE: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN: case WM_LBUTTONUP:
        case WM_MOUSEWHEEL: case WM_CHAR: return 0;
        case WM_CLOSE: g_scan.quit = true; scan_cancel(); return 0;
        case WM_QUERYENDSESSION: return TRUE;
        case WM_ENDSESSION:
            // Windows signs out / shuts down / restarts cleanly: the HD UI pack run is ended now, and its marker
            // (tools\upscaler\upscaler_running.txt) removed, so the next run does not take this for a crash
            if (wp && g_scan.kind == SCAN_HDUI) {
                scan_cancel();
                if (g_scan.thread) WaitForSingleObject(g_scan.thread, 5000);
                DeleteFileA(path_of("tools\\upscaler\\upscaler_running.txt").c_str());
            }
            return 0;
        default: break;
        }
    }
    switch (msg) {
    case WM_SCAN_PROGRESS: invalidate(); return 0;
    case WM_SCAN_DONE: scan_finish(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hw, &ps); paint(dc); EndPaint(hw, &ps); return 0; }
    case WM_SIZE: invalidate(); return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mi = (MINMAXINFO*)lp;
        mi->ptMinTrackSize.x = S(860); mi->ptMinTrackSize.y = S(600); return 0; }
    case 0x02E0: {   // WM_DPICHANGED
        g_s = HIWORD(wp) / 96.0; make_fonts();
        RECT* r = (RECT*)lp;
        SetWindowPos(hw, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        invalidate(); return 0; }
    case WM_TIMER:
        if (wp == 2) {   // shader scan progress animation, and the taskbar button's bar
            AcquireSRWLockShared(&g_scan_lock); const unsigned d = g_scan.done, t = g_scan.total; ReleaseSRWLockShared(&g_scan_lock);
            taskbar::show(hw, d, t); invalidate(); return 0; }
        KillTimer(hw, 1); g_toast.clear(); invalidate(); return 0;
    case WM_MOUSEMOVE: {
        const float x = (float)GET_X_LPARAM(lp), y = (float)GET_Y_LPARAM(lp);
        TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, hw, 0 }; TrackMouseEvent(&tme);
        if (g_drag) { slider_set(g_drag, x); invalidate(); return 0; }
        if (g_dd.open) { const int h = dd_hit(x, y); if (h != g_dd.hot) { g_dd.hot = h; invalidate(); } return 0; }
        layout(); set_hot(hit(x, y));
        return 0; }
    case WM_MOUSELEAVE: if (!g_drag) set_hot(-1); return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN: {
        const float x = (float)GET_X_LPARAM(lp), y = (float)GET_Y_LPARAM(lp);
        layout();
        if (g_cap_a != -1) {
            // a click on the box being set binds that button; a click anywhere else cancels
            int i = hit(x, y);
            const bool on_box = i >= 0 && g_w[i].t == W_KEY && g_w[i].id == g_cap_a && g_w[i].sub == g_cap_k;
            if (!on_box && msg == WM_LBUTTONDOWN) { g_cap_a = g_cap_k = -1; invalidate(); return 0; }
            capture_done(msg == WM_LBUTTONDOWN ? "MOUSE1" : msg == WM_RBUTTONDOWN ? "MOUSE2" : msg == WM_MBUTTONDOWN ? "MOUSE3"
                         : GET_XBUTTON_WPARAM(wp) == XBUTTON1 ? "MOUSE4" : "MOUSE5");
            return msg == WM_XBUTTONDOWN ? TRUE : 0;
        }
        if (g_dd.open) {
            const int h = dd_hit(x, y);
            if (h >= 0 && msg == WM_LBUTTONDOWN) dd_set(g_dd.kind, g_dd.idx, h);
            close_dropdown(); invalidate(); return 0;
        }
        const int i = hit(x, y);
        if (msg == WM_RBUTTONDOWN && i >= 0 && g_w[i].t == W_KEY) {     // right-click clears
            if (g_w[i].id == -2) { g_mrelease = "F8"; toast("The cursor key can't be empty: it's back to F8."); }
            else {
                const int a = g_w[i].id, k = g_w[i].sub;
                const std::string nm = g_acts[a].name;
                if (g_bind[a][k].empty()) {
                    if (!act_keys(a)) {
                        if (act_restore(a)) toast("\"" + nm + "\" has its default key back.");
                        else toast("\"" + nm + "\": its default key does something else now. Click the box to choose a key.");
                    }
                } else if (act_required(a) && act_keys(a) == 1)
                    toast("\"" + nm + "\" needs a key. Click the box to choose another one.");
                else g_bind[a][k].clear();
            }
            ctl_save(); invalidate(); return 0;
        }
        if (msg == WM_LBUTTONDOWN && i >= 0) {
            if (g_w[i].t == W_PLAY || (g_w[i].t == W_BUTTON && g_w[i].id == BT_HOME_PLAY)) { g_press = i; SetCapture(hw); invalidate(); return 0; }
            click(i, x, y);
        }
        return 0; }
    case WM_LBUTTONUP: {
        const float x = (float)GET_X_LPARAM(lp), y = (float)GET_Y_LPARAM(lp);
        if (g_drag) { const int d = g_drag; g_drag = 0; ReleaseCapture(); slider_commit(d); invalidate(); return 0; }
        if (g_press >= 0) {
            const int p = g_press; g_press = -1; ReleaseCapture(); layout();
            if (hit(x, y) == p) { click(p, x, y); return 0; }
            invalidate();
        }
        return 0; }
    case WM_MOUSEWHEEL: {
        const int d = GET_WHEEL_DELTA_WPARAM(wp);
        if (g_cap_a != -1) { capture_done(d > 0 ? "WHEELUP" : "WHEELDOWN"); return 0; }
        if (g_dd.open) return 0;
        scroll_by(-d / 120.0f * SF(60));
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(hw, &pt);
        layout(); set_hot(hit((float)pt.x, (float)pt.y));
        return 0; }
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        if (g_cap_a != -1) {
            const char* n = vk_name((int)wp);
            if (n) capture_done(n);
            return 0;
        }
        if (wp == VK_ESCAPE && g_dd.open) { close_dropdown(); invalidate(); return 0; }
        if (wp == VK_PRIOR) { scroll_by(-g_view.Height * 0.8f); return 0; }
        if (wp == VK_NEXT)  { scroll_by(g_view.Height * 0.8f); return 0; }
        if (wp == VK_HOME)  { scroll_by(-1e6f); return 0; }
        if (wp == VK_END)   { scroll_by(1e6f); return 0; }
        if (wp == VK_RETURN && !g_dd.open) { play(); return 0; }
        if (msg == WM_SYSKEYDOWN) break;
        return 0; }
    case WM_SYSKEYUP: case WM_SYSCHAR: if (g_cap_a != -1) return 0; break;
    case WM_SYSCOMMAND: if ((wp & 0xFFF0) == SC_KEYMENU && g_cap_a != -1) return 0; break;   // F10 / Alt while capturing
    case WM_KILLFOCUS: if (g_cap_a != -1) { g_cap_a = g_cap_k = -1; invalidate(); } if (g_dd.open) { close_dropdown(); invalidate(); } return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(hw, msg, wp, lp);
}

static void dark_titlebar(HWND hw)
{
    BOOL on = TRUE;
    if (FAILED(DwmSetWindowAttribute(hw, 20, &on, sizeof on)))   // DWMWA_USE_IMMERSIVE_DARK_MODE
        DwmSetWindowAttribute(hw, 19, &on, sizeof on);            // older Windows 10 builds
    COLORREF cap = RGB(17, 18, 20);
    DwmSetWindowAttribute(hw, 35, &cap, sizeof cap);              // DWMWA_CAPTION_COLOR (Windows 11)
}

// RecompLauncher updates replace the port's files but never run the build again, so the game stayed on the old build
// (Resistance-Fall-of-Man-Recomp#52). build.bat writes VERSION into build\built_version.txt when it succeeds; when that
// differs (or is missing), --play first runs the same rebuild as "Update now" (setup.ps1 -Unattended) with a progress window.
static std::string read_first_line(const std::string& p)
{
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return std::string();
    char b[128] = {};
    fread(b, 1, sizeof b - 1, f);
    fclose(f);
    std::string s = b;
    const size_t e = s.find_first_of("\r\n");
    if (e != std::string::npos) s.resize(e);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    return s;
}
static bool rebuild_if_stale()
{
    const std::string want = read_first_line(path_of("VERSION"));
    const std::string stamp = path_of("build\\built_version.txt");
    if (want.empty() || read_first_line(stamp) == want) return true;
    std::string cl = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"" + path_of("setup.ps1") + "\" -Unattended";
    std::string title = "Building the update to " + want + " (a few minutes; the game starts when it is done)";
    int pc = pg_console_only() ? -1 : pg_run(cl, title, "logs\\setup_script.log");   // launcher_progress.inc
    if (pc >= 0) {
        if (pc) return false;
        if (FILE* f = fopen(stamp.c_str(), "wb")) { fputs(want.c_str(), f); fclose(f); }
        return true;
    }
    STARTUPINFOA si = { sizeof si };
    si.lpTitle = &title[0];
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessA(NULL, &cl[0], NULL, NULL, FALSE, CREATE_NEW_CONSOLE, NULL, g_dir, &si, &pi)) return false;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (code) return false;
    if (FILE* f = fopen(stamp.c_str(), "wb")) { fputs(want.c_str(), f); fclose(f); }   // setup found nothing to build
    return true;
}

// "Launcher.exe --play" (RecompLauncher, recomplauncher.json): no window. Rewrites settings.bat from settings.ini (the
// RecompLauncher may have changed it), runs the shader scan, starts run.bat hidden and waits until the game has closed.
// Exit codes: 0 = played, 3 = not built yet or the game files missing (run Setup, or check the game files folder),
// 4 = run.bat could not start, 5 = rebuilding after an update failed (logs\setup_script.log).
static int play_headless()
{
    load_settings();
    save_settings();
    if (!game_files_missing().empty()) return 3;
    if (!rebuild_if_stale()) return 5;
    if (!shaderscan_exe().empty()) scan_thread(NULL);
    lx_auto_backup();
    SetEnvironmentVariableA("PORT_CPU_V3", cpu_is_x86_64_v3() ? "1" : "0");   // read by run.bat
    allow_game_foreground();   // as in play_launch: the game window may take the foreground
    SHELLEXECUTEINFOA se = { sizeof se };
    se.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    se.lpVerb = "open";
    const std::string bat = path_of("run.bat");
    se.lpFile = bat.c_str();
    se.lpDirectory = g_dir;
    se.nShow = SW_HIDE;
    if (!ShellExecuteExA(&se) || !se.hProcess) return 4;
    WaitForSingleObject(se.hProcess, INFINITE);   // run.bat waits for the game, then backs up the shader cache
    CloseHandle(se.hProcess);
    return 0;
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR cmd, int show)
{
    // per-monitor DPI awareness, so text is sharp at 125% / 150% scaling
    typedef BOOL (WINAPI *SetCtx)(HANDLE);
    if (SetCtx f = (SetCtx)(void*)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDpiAwarenessContext"))
        f((HANDLE)-4);   // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
    else SetProcessDPIAware();

    GetModuleFileNameA(NULL, g_dir, MAX_PATH);
    if (char* sl = strrchr(g_dir, '\\')) *sl = 0;
    g_cmd = cmd;
    if (cmd && strstr(cmd, "--update-progress")) return pg_update_main();   // launcher_progress.inc (a copy in %TEMP%)
    register_options();
    register_pc_options();
    register_test_options();
    register_input_options();
    register_extra_options();               // launcher_extra.inc
    dist_init();                            // launcher_dist.inc: "updates" option, Wine / Deck choices
    cat_mark_hidden();                      // launcher_cats.inc: rows on no page keep their defaults
    detect_hardware(cmd);
    deck_defaults(false);
    lx_framegen_filter();                   // launcher_extra.inc: Frame Generation choices for this GPU
    // non-interactive: "Launcher.exe --detect [--sim-gpu "name" --sim-vram GB --sim-cores N --sim-threads N
    // --sim-screen WxH --sim-hz N]" prints what was detected and recommended; "--table" prints the mapping for
    // a set of example PCs. Nothing is saved and no window opens.
    if (cmd && (strstr(cmd, "--detect") || strstr(cmd, "--table"))) {
        FILE* out = stdout;
        if (!GetStdHandle(STD_OUTPUT_HANDLE) || GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN) {
            if (AttachConsole(ATTACH_PARENT_PROCESS)) freopen_s(&out, "CONOUT$", "w", stdout);
        }
        if (strstr(cmd, "--table")) {
            struct Ex { const char* gpu; double vram; int cores, threads, w, h, hz; };
            static const Ex ex[] = {
                { "Intel(R) UHD Graphics 620", 0.5, 4, 4, 1920, 1080, 60 },
                { "Intel(R) UHD Graphics 770", 0.5, 4, 8, 1920, 1080, 60 },
                { "AMD Radeon(TM) 780M Graphics", 2, 8, 16, 1920, 1200, 120 },
                { "NVIDIA GeForce GTX 1050 Ti", 4, 4, 4, 1920, 1080, 60 },
                { "NVIDIA GeForce GTX 1650", 4, 4, 8, 1920, 1080, 60 },
                { "AMD Radeon RX 580", 8, 6, 12, 1920, 1080, 60 },
                { "NVIDIA GeForce GTX 1070", 8, 6, 12, 2560, 1440, 144 },
                { "NVIDIA GeForce RTX 3050", 8, 6, 12, 1920, 1080, 144 },
                { "NVIDIA GeForce RTX 2060", 6, 6, 12, 1920, 1080, 144 },
                { "NVIDIA GeForce RTX 3060", 12, 6, 12, 2560, 1440, 144 },
                { "NVIDIA GeForce RTX 3070", 8, 8, 16, 2560, 1440, 165 },
                { "AMD Radeon RX 6700 XT", 12, 8, 16, 2560, 1440, 144 },
                { "NVIDIA GeForce RTX 4060", 8, 8, 16, 1920, 1080, 144 },
                { "NVIDIA GeForce RTX 4070", 12, 8, 16, 1920, 1080, 144 },
                { "NVIDIA GeForce RTX 4070 SUPER", 12, 8, 16, 2560, 1440, 165 },
                { "NVIDIA GeForce RTX 4080", 16, 8, 16, 2560, 1440, 240 },
                { "NVIDIA GeForce RTX 3080", 10, 8, 16, 3840, 2160, 60 },
                { "NVIDIA GeForce RTX 4090", 24, 16, 32, 3840, 2160, 144 },
                { "AMD Radeon RX 7900 XTX", 24, 8, 16, 3840, 2160, 144 },
                { "Intel(R) Arc(TM) A770 Graphics", 16, 6, 12, 2560, 1440, 60 },
            };
            for (const Ex& e : ex) {
                r2ac::Hardware h;
                strcpy_s(h.gpu, e.gpu);
                h.vendor = r2ac::has(e.gpu, "NVIDIA") ? 0x10DE : r2ac::has(e.gpu, "AMD") ? 0x1002 : 0x8086;
                h.vram_gb = e.vram; h.cores = e.cores; h.threads = e.threads; h.ram_gb = 16;
                h.screen_w = e.w; h.screen_h = e.h; h.refresh = e.hz;
                r2ac::classify(h);
                r2ac::Settings s = r2ac::recommend(h);
                char a[512], b[512];
                r2ac::describe_hw(h, a, sizeof a); r2ac::describe(s, b, sizeof b);
                fprintf(out, "%s\n    -> %s\n    [fps=%s res=%s fsr=%s upscale=%s aniso=%s filter=%s sharpen=%s cpu=%s shader=%s]\n",
                        a, b, s.fps, s.res, s.fsr, s.upscale, s.aniso, s.filter, s.sharpen, s.cpu, s.shader);
            }
        } else {
            for (auto& s : g_set) s.sel = s.def;
            fprintf(out, "Detected:    %s\nRecommended: %s\n\nsettings.bat:\n", g_hw_desc.c_str(), g_rec_desc.c_str());
            write_env(out);
        }
        fflush(out);
        return 0;
    }
    // test hook: "Launcher.exe --resave" reads settings.ini and writes settings.ini and settings.bat again (no window)
    if (cmd && strstr(cmd, "--resave")) { load_settings(); return save_settings() ? 0 : 1; }
    if (cmd && strstr(cmd, "--play")) return play_headless();
    load_settings();
    ctl_load();

    GdiplusStartupInput gsi; GdiplusStartup(&g_gdip, &gsi, NULL);
    g_no_key_art = cmd && strstr(cmd, "--sim-noart");
    load_art();

    WNDCLASSEXA wc = { sizeof wc };
    wc.lpfnWndProc = wndproc; wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1)); if (!wc.hIcon) wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.lpszClassName = "PortLauncher3";
    RegisterClassExA(&wc);

    make_scale(NULL);
    // 940 x 640 (logical), shrunk to fit the work area
    RECT wa; SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT r = { 0, 0, S(940), S(640) };
    AdjustWindowRect(&r, style, FALSE);
    int ww = r.right - r.left, wh = r.bottom - r.top;
    ww = std::min(ww, (int)(wa.right - wa.left)); wh = std::min(wh, (int)(wa.bottom - wa.top));
    g_hw = CreateWindowExA(0, wc.lpszClassName, "Resistance 3", style,
                           wa.left + (wa.right - wa.left - ww) / 2, wa.top + (wa.bottom - wa.top - wh) / 2,
                           ww, wh, NULL, NULL, inst, NULL);
    make_scale(g_hw);
    dark_titlebar(g_hw);
    // test hook: "Launcher.exe --page N" opens on that page (used for screenshots)
    if (cmd && strstr(cmd, "--page ")) { int p = atoi(strstr(cmd, "--page ") + 7); if (p >= 0 && p < P_COUNT) g_page = p; }
    if (cmd && strstr(cmd, "--scroll ")) g_scroll[g_page] = (float)atof(strstr(cmd, "--scroll ") + 9);
    ShowWindow(g_hw, show);
    UpdateWindow(g_hw);
    dist_start(g_hw);                       // launcher_dist.inc: update check, Deck controller
    port_report_start(g_hw, g_dir);         // port_report.cpp

    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageA(&m); }
    delete g_art_scaled; delete g_art; delete g_banner_scaled; delete g_side_art;
    GdiplusShutdown(g_gdip);
    return 0;
}
