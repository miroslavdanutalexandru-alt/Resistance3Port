/* Developer fast boot for automated test runs (opt-in, default off; tools\fastboot.ps1 sets these):
 *   PORT_FAST_BOOT=1            skip the start-up logo / intro movies (SKIP_INTRO=1).
 *   PORT_FAST_BOOT_CUTSCENES=1  also skip story movies, through the port's own cutscene skip (r3_pcextra.cpp).
 *   PORT_BOOT_LEVEL=<where>     start in that level. The retail game ignores its "-level" option, so the port
 *                               drives the menus with injected pad presses (r3_pcextra.cpp fb_drive_tick):
 *                               install notice, Press START, Campaign, Load Level, the location on the map,
 *                               the checkpoint, Normal. <where> is a level name from the table below, or
 *                               <location>[:<checkpoint>] with location 1-5 (Haven, St. Louis, Mt. Pleasant,
 *                               Graterford, New York) or its name, checkpoint 1-based in the Load Level list.
 *                               Set PORT_CHEAT_UNLOCK=1 so every location is selectable (nothing is saved).
 *                               Locations / checkpoints with a known level (port_fastboot_direct_map) take a
 *                               shortcut: at the Campaign menu the port picks Continue, and its hook on the
 *                               campaign lobby start (FUN_0034cb54, r3_fb_lobby_start) sets the level /
 *                               checkpoint like Load Level does (obj+0x87/0x89/0x90/0x94), so the start no
 *                               longer depends on where the save is. That skips the map, checkpoint and
 *                               difficulty pages. Calling FUN_001bdf84 at the title does nothing: it needs the
 *                               lobby's session. Level 0 checkpoint 0 = a new campaign. Direct starts skip
 *                               story movies unless PORT_FAST_BOOT_CUTSCENES=0. lv<n>[:<c>] starts level n
 *                               (0-10) at checkpoint c (0-based) that way. Needs a save with Continue.
 *   PORT_FAST_BOOT_PLATES=0     show the boot disclaimer / install plates (fast boot skips them: hooks on the
 *                               boot screen FUN_00346f80 and its plate event FUN_00348494).
 *   PORT_FAST_BOOT_MENUS=1      always drive the menus (no direct start).
 *   PORT_BOOT_DIFFICULTY=<d>    with PORT_BOOT_LEVEL: casual / normal / hard / superhuman instead of Normal.
 * Once the player is in control, "[fastboot] gameplay ..." is printed (r3_pcextra.cpp). */
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <string>

static const char* const port_fastboot_cities[] = { "haven", "stlouis", "mtpleasant", "graterford", "newyork" };
/* level name -> Load Level entry (checked on screen) */
static const struct { const char* level; int city, cp; const char* title; } port_fastboot_levels[] = {
    { "haven_town_ridge", 1, 4, "Haven, OK - Run!" },
};

static inline int port_fastboot_env_on(const char* name)
{
    const char* e = getenv(name);
    return e && *e && *e != '0';
}

/* PORT_BOOT_DIFFICULTY=casual|normal|hard|superhuman (or 0-3): the Load Level difficulty; -1 = leave Normal */
static inline int port_fastboot_difficulty(void)
{
    const char* e = getenv("PORT_BOOT_DIFFICULTY");
    if (!e || !*e) return -1;
    static const char* const n[4] = { "casual", "normal", "hard", "superhuman" };
    std::string v(e);
    for (auto& c : v) c = (char)tolower((unsigned char)c);
    for (int i = 0; i < 4; i++) if (v == n[i]) return i;
    return (e[0] >= '0' && e[0] <= '3' && !e[1]) ? e[0] - '0' : -1;
}

/* Load Level entry (location, checkpoint row) -> the game's level index and checkpoint (traced in game) */
static const struct { int city, row, level, cp; } port_fastboot_direct_map[] = {
    { 1, 1, 0, 0 },     /* Haven - Haven Underground: haven_town_center */
    { 1, 4, 1, 0 },     /* Haven - Run!: haven_town_ridge */
};

/* PORT_BOOT_LEVEL=lv<n>[:<c>] (raw level / checkpoint, direct start only) -> 1 */
static inline int port_fastboot_raw(int* level, int* cp)
{
    const char* e = getenv("PORT_BOOT_LEVEL");
    if (!e || tolower((unsigned char)e[0]) != 'l' || tolower((unsigned char)e[1]) != 'v' || !isdigit((unsigned char)e[2])) return 0;
    *level = atoi(e + 2); *cp = 0;
    const char* c = strchr(e, ':');
    if (c) *cp = atoi(c + 1);
    return *level >= 0 && *level <= 10 && *cp >= 0;
}

/* the direct start for PORT_BOOT_LEVEL: 1 with the game's level / checkpoint, 0 = drive the menus */
static inline int port_fastboot_direct(int city, int row, int* level, int* cp)
{
    if (port_fastboot_env_on("PORT_FAST_BOOT_MENUS")) return 0;
    if (port_fastboot_raw(level, cp)) return 1;
    for (auto& m : port_fastboot_direct_map)
        if (m.city == city && m.row == row) { *level = m.level; *cp = m.cp; return 1; }
    return 0;
}

/* PORT_BOOT_LEVEL -> location 1-5 and checkpoint 1.. (0 = none) */
static inline int port_fastboot_target(int* city, int* cp)
{
    *city = *cp = 0;
    const char* e = getenv("PORT_BOOT_LEVEL");
    if (!e || !*e) return 0;
    { int l, c; if (port_fastboot_raw(&l, &c)) { *city = 1; *cp = 1; return 1; } }
    std::string v(e);
    const size_t s = v.find_last_of("/\\");                /* "levels/haven_town_ridge" works too */
    if (s != std::string::npos) v = v.substr(s + 1);
    for (auto& c : v) c = (char)tolower((unsigned char)c);
    for (auto& l : port_fastboot_levels)
        if (v == l.level) { *city = l.city; *cp = l.cp; return 1; }
    std::string a = v, b = "1";
    const size_t k = v.find(':');
    if (k != std::string::npos) { a = v.substr(0, k); b = v.substr(k + 1); }
    std::string an; for (char c : a) if (isalnum((unsigned char)c)) an += c;
    int n = atoi(an.c_str());
    for (int i = 0; i < 5; i++) if (an == port_fastboot_cities[i]) n = i + 1;
    const int m = atoi(b.c_str());
    if (n < 1 || n > 5 || m < 1) {
        fprintf(stderr, "[fastboot] PORT_BOOT_LEVEL=%s: unknown (a level name, or <location 1-5|name>[:<checkpoint>])\n", e);
        return 0;
    }
    *city = n; *cp = m;
    return 1;
}

static inline void port_fastboot_putenv(const char* k, const char* v)
{
#ifdef _WIN32
    std::string s = std::string(k) + "=" + v;
    _putenv(s.c_str());
#else
    setenv(k, v, 1);
#endif
}

/* main(), before the guest starts */
static inline void port_fastboot_init(void)
{
    if (port_fastboot_env_on("PORT_FAST_BOOT")) {
        port_fastboot_putenv("SKIP_INTRO", "1");
        fprintf(stderr, "[fastboot] PORT_FAST_BOOT=1: intro movies skipped%s\n",
                port_fastboot_env_on("PORT_FAST_BOOT_CUTSCENES") ? ", cutscenes skipped (PORT_FAST_BOOT_CUTSCENES=1)" : "");
    }
    int city, cp;
    int lv, lc;
    if (port_fastboot_target(&city, &cp)) {
        if (port_fastboot_direct(city, cp, &lv, &lc))
            fprintf(stderr, "[fastboot] PORT_BOOT_LEVEL: direct start (Campaign > Continue), level %d checkpoint %d\n", lv, lc);
        else
            fprintf(stderr, "[fastboot] PORT_BOOT_LEVEL: the menus are driven to Load Level, %s, checkpoint %d\n",
                    port_fastboot_cities[city - 1], cp);
    }
}
