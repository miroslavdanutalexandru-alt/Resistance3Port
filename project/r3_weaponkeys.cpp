/* Resistance 3 PC port: "Number keys pick weapons" (PORT_WEAPON_KEYS=1, off by
 * default; launcher Controls > PC REMASTER and the F9 menu). Keys 1-9 pick the
 * 1st..9th weapon the hero carries, in the order the game's own next-weapon
 * routine cycles through them. While it is on, controls.txt bindings on the keys
 * 1-9 are dropped (cellPad.c kbm_load, logged). controls.txt may also bind any key
 * to WEAPON1..WEAPON9 (launcher Controls > Weapon keys); those work with the option off.
 * WEAPON_LAST goes back to the weapon held before (the type in hero+0x9C1), if still carried.
 *
 * The game's own switch path (BCUS98176 1.00):
 *   hero+0x990 + 4*type  inventory: one moby handle per weapon type 0..11 (type =
 *                        s16 [weapon obj+0x1C0], obj = func_00280608(moby) = [moby+0x40];
 *                        12..25 are special weapons, held in hero+0x9E0)
 *   hero+0x9C0 / +0x9C1  s8 current / previous type (-1 none), set by the equip routine
 *                        func_0015BA24, which takes and clears the pending handle +0x9C8
 *   func_001586FC(hero, type)  moby of the owned weapon of that type, 0 = not carried
 *   func_0015C240(hero, moby, 1, 1)  the switch request: checks the weapon in hand can be
 *                        put away (func_00565A04), stores [moby+0x44] in +0x9C8 and starts
 *                        the unequip (weapon vtable +0x2D0; its end, func_00576E68, calls
 *                        func_0015BA24), or equips at once with nothing in hand; sends
 *                        event 0xC9 (HUD). Nothing reads +0x9C8 per frame: only this call
 *                        starts a switch.
 *   func_0015C700(hero)  Triangle / next weapon: the type after the current one in the
 *                        table at 0x00F08694 (12 ints: 6 7 0 3 8 9 2 5 10 1 4 11) that
 *                        func_001586FC finds, then func_0015C240(hero, moby, 1, 1).
 *                        Key N = the Nth carried type in that table.
 *   func_00194FA8        the hero's per-frame weapon input (hero vtable, OPD 0x00ED7858)
 *                        only calls func_0015C700 when: hero vt+0x60() == 0, the HUD
 *                        (hero vt+0x168()) has u16 [+0x40] == 3 and byte [+0xC0] == 0 (wheel
 *                        not open), func_00167998(hero) is 0 or func_00641CBC() of it is 0,
 *                        the weapon in hand (func_00158BDC) is absent or its vt+0x3B0() and
 *                        vt+0x1BC() are both non-zero, +0x9E0 == 0, float +0x970 <= the
 *                        constant at 0x0002D30C (0.0; lfs f30 at 0x0019529C),
 *                        bytes +0x9E4 / +0x9E6 == 0, and !(hero+0x1684 & 0x80). The same
 *                        checks are made here before a request.
 * Not used: func_0015B158(hero, type, 1, 1) (the wheel's and Lua's equip-by-type)
 * creates a weapon the hero does not have.
 *
 * Runs from r3_mouselook_pre (stubs.cpp; hook 0x0017C670 in func_0017BCE8, the hero
 * update, main thread, every gameplay frame per hero) for the hero the keyboard
 * drives. Guest calls run on a copy of the context, below the caller's stack.
 *
 * PORT_WEAPON_KEYS_TEST=1 (diagnostic; also works in an R3_BENCH run): asks for
 * weapon 1, 2, 3 in turn every 4 s and logs every change of the weapon in hand;
 * PORT_WEAPON_KEYS_TEST=2 asks for weapon 1, 2, last, last instead. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ppu_recomp.h"
#ifdef _WIN32
#include <windows.h>
#endif

extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
extern "C" void ps3_indirect_call(ppu_context* ctx);
extern "C" volatile int g_port_ui_modal;                 /* cellPad.c */
extern "C" void cellpad_reload_controls(void);           /* cellPad.c */
extern "C" unsigned cellpad_weapon_keys_down(void);      /* cellPad.c: WEAPON1..9 bindings held (bit n-1) */
extern "C" int r2x_menu_open(void);                      /* r3_pcextra.cpp: F9 menu */

static int env_on(const char* n) { const char* e = getenv(n); return e && *e && strcmp(e, "0") != 0; }
extern "C" volatile int g_r3_weapon_keys = -1;           /* -1 = read PORT_WEAPON_KEYS */

static const uint64_t R3_TOC = 0x00F09D08ULL;            /* OPD 0x00ED7858 word 1 */
static const uint32_t CYCLE = 0x00F08694u;               /* func_0015C700's order table */
static uint32_t gret(ppu_context* c)
{
    while (g_trampoline_fn) { void (*tf)(void*) = g_trampoline_fn; g_trampoline_fn = 0; tf((void*)c); }
    return (uint32_t)c->gpr[3];
}
static uint32_t gcall(ppu_context* c, void (*f)(ppu_context*), uint64_t a, uint64_t b = 0, uint64_t d = 0, uint64_t e = 0)
{
    c->gpr[2] = R3_TOC;
    c->gpr[3] = a; c->gpr[4] = b; c->gpr[5] = d; c->gpr[6] = e;
    c->lr = 0x0017C670ULL;
    f(c);
    return gret(c);
}
/* obj's vtable slot (word 0 of the OPD the slot points at), as the game's bdnzctrl calls */
static uint32_t vcall(ppu_context* c, uint32_t obj, uint32_t slot)
{
    const uint32_t vt = vm_read32(obj);
    if (vt < 0x10000u) return 0;
    const uint32_t opd = vm_read32(vt + slot);
    if (opd < 0x10000u) return 0;
    c->gpr[2] = R3_TOC;
    c->gpr[3] = obj;
    c->ctr = vm_read32(opd);
    c->lr = 0x0017C670ULL;
    ps3_indirect_call(c);
    return gret(c);
}

/* F9 row / launcher: on 1 / 0; keys 1-9 go back to controls.txt when off */
extern "C" void r3_weapon_keys_set(int on)
{
    on = on ? 1 : 0;
    if (g_r3_weapon_keys == on) return;
    _putenv_s("PORT_WEAPON_KEYS", on ? "1" : "");
    g_r3_weapon_keys = on;
    cellpad_reload_controls();
    fprintf(stderr, "[wkeys] number keys pick weapons: %s\n", on ? "on (keys 1-9 = carried weapons)" : "off (keys 1-9 as in controls.txt)");
}

static int key_down(int vk)
{
#ifdef _WIN32
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
#else
    (void)vk; return 0;
#endif
}
static int focused(void)
{
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
#else
    return 0;
#endif
}
static unsigned long long now_ms(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    return 0;
#endif
}

/* the carried types in cycle order; returns how many */
static int carried(ppu_context* c, uint32_t hero, int* type, uint32_t* moby)
{
    int n = 0;
    for (int i = 0; i < 12; i++) {
        const int t = (int)vm_read32(CYCLE + 4u * (uint32_t)i);
        if (t < 0 || t >= 12) continue;
        const uint32_t m = gcall(c, func_001586FC, hero, (uint64_t)(int64_t)t);
        if (m) { type[n] = t; moby[n] = m; n++; }
    }
    return n;
}
/* func_00194FA8's conditions for a tap of next weapon; "" = allowed */
static const char* blocked(ppu_context* c, uint32_t hero)
{
    if (vm_read32(hero + 0x9C8)) return "a switch is already under way";
    if (vm_read32(hero + 0x9E0)) return "special weapon in hand";
    if (vm_read32(hero + 0x1684) & 0x80) return "weapon switching blocked by the game";
    if (vm_read8(hero + 0x9E4) || vm_read8(hero + 0x9E6)) return "busy (hero+0x9E4 / 0x9E6)";
    { const uint32_t u = vm_read32(hero + 0x970), k = vm_read32(0x0002D30Cu); float f, lim;
      memcpy(&f, &u, 4); memcpy(&lim, &k, 4);
      if (!(f <= lim)) return "busy (hero+0x970)"; }
    if (vcall(c, hero, 0x60)) return "hero not in normal play (vt+0x60)";
    const uint32_t hud = vcall(c, hero, 0x168);
    if (!hud || vm_read16(hud + 0x40) != 3) return "no weapon HUD";
    if (vm_read8(hud + 0xC0)) return "weapon wheel open";
    const uint32_t v = gcall(c, func_00167998, hero);
    if (v && gcall(c, func_00641CBC, v)) return "in a vehicle / turret";
    const uint32_t held = gcall(c, func_00158BDC, hero);
    if (held) {
        const uint32_t w = gcall(c, func_00280608, held);
        if (w && (!vcall(c, w, 0x3B0) || !vcall(c, w, 0x1BC))) return "the weapon in hand can't be put away now";
    }
    return "";
}

extern "C" void r3_weapon_keys_hero(ppu_context* ctx, uint32_t hero, int kbm_hero)
{
    static int test = -1, nokb = -1;
    if (g_r3_weapon_keys < 0) {
        g_r3_weapon_keys = env_on("PORT_WEAPON_KEYS");
        if (g_r3_weapon_keys) fprintf(stderr, "[wkeys] number keys pick weapons: on (keys 1-9 = carried weapons)\n");
    }
    if (test < 0) { const char* te = getenv("PORT_WEAPON_KEYS_TEST"); test = te ? atoi(te) : 0; if (test < 0) test = 0;
                    nokb = env_on("PAD_NO_KEYBOARD");
                    if (test) fprintf(stderr, "[wkeys] self-test: weapon %s in turn every 4 s\n", test == 2 ? "1 / 2 / last / last" : "1 / 2 / 3"); }
    if (!hero || !kbm_hero || g_trampoline_fn) return;
    const unsigned bound = nokb ? 0u : cellpad_weapon_keys_down();
    if (!g_r3_weapon_keys && !test && !bound) return;

    static unsigned was = 0;
    unsigned down = 0;
    if (!nokb && !g_port_ui_modal && !r2x_menu_open() && focused()) {
        down = bound;
        if (g_r3_weapon_keys) for (int i = 0; i < 9; i++) if (key_down('1' + i)) down |= 1u << i;
    }
    unsigned edge = down & ~was;
    was = down;
    const unsigned long long t = now_ms();
    static unsigned long long t_test = 0;
    static int test_next = 0;
    if (test) {
        if (!t_test) t_test = t + 4000;
        else if (t >= t_test) {
            static const int seq2[4] = { 0, 1, 9, 9 };
            t_test = t + 4000;
            if (test == 2) { edge |= 1u << seq2[test_next & 3]; test_next = (test_next + 1) % 4; }
            else { edge |= 1u << test_next; test_next = (test_next + 1) % 3; }
        }
    }
    if (!edge && !test) return;

    static ppu_context c;                /* main thread only */
    c = *ctx;
    c.gpr[1] = ((ctx->gpr[1] & 0xFFFFFFFFull) - 0x400) & ~0xFull;

    static uint32_t last_hero = 0;
    static int last_type = -2;
    const int cur = (int)(int8_t)vm_read8(hero + 0x9C0);
    if (test && hero != last_hero) {
        last_hero = hero;
        int ty[12]; uint32_t mb[12];
        const int n = carried(&c, hero, ty, mb);
        char b[256]; int k = snprintf(b, sizeof b, "[wkeys] hero 0x%08X: %d weapons carried (cycle order):", hero, n);
        for (int i = 0; i < n && k < (int)sizeof b - 24; i++) k += snprintf(b + k, sizeof b - k, " %d=type %d", i + 1, ty[i]);
        fprintf(stderr, "%s; in hand type %d, 9C8 0x%08X 9E0 0x%08X\n", b, cur, vm_read32(hero + 0x9C8), vm_read32(hero + 0x9E0));
    }
    if (test && cur != last_type) {
        if (last_type != -2) fprintf(stderr, "[wkeys] weapon in hand changed: type %d -> %d (previous 9C1 = %d)\n",
                                     last_type, cur, (int)(int8_t)vm_read8(hero + 0x9C1));
        last_type = cur;
    }
    for (int i = 0; i < 10; i++) {
        if (!(edge & (1u << i))) continue;
        int ty[12]; uint32_t mb[12];
        int n = carried(&c, hero, ty, mb);
        const char* why = "";
        int ok = 0;
        if (i == 9) {                       /* WEAPON_LAST: the previous type, if still carried */
            const int prev = (int)(int8_t)vm_read8(hero + 0x9C1);
            int k = -1;
            for (int j = 0; j < n; j++) if (ty[j] == prev) k = j;
            if (k < 0) { why = "no previous weapon carried"; n = 0; }
            else { ty[9] = ty[k]; mb[9] = mb[k]; n = 10; }
        }
        if (*why) {}
        else if (i >= n) why = "not that many weapons carried";
        else if (ty[i] == cur) why = "already in hand";
        else if (*(why = blocked(&c, hero)) == 0) {
            ok = (gcall(&c, func_0015C240, hero, mb[i], 1, 1) & 0xFF) != 0;
            if (!ok) why = "the game refused the switch";
        }
        static int nlog = 0;
        char num[8];
        snprintf(num, sizeof num, i == 9 ? "last" : "%d", i + 1);
        if (test || nlog++ < 20)
            fprintf(stderr, "[wkeys] %s weapon %s (type %d): %s%s\n", test ? "test asks" : "key", num, i < n ? ty[i] : -1,
                    ok ? "switch asked" : "no switch: ", why);
    }
}
