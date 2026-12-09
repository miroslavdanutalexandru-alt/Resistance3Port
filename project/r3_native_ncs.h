/*
 * R3_NATIVE (NATIVE_RE §14): the shared model state of the R3 native-renderer families (project/r3_native_*.cpp).
 *
 * A family function gets a record run (the records the bucket dispatcher 006C28E4 hands its callback) and appends,
 * for every guest draw the callback will emit, the NV4097 state the draw needs: one register map (every word the run
 * has written so far), the transform constants, the vertex program hash, the draw range and the report events. It
 * reads guest memory only (lifted pure leaves are run on a copied context with scratch output below r1). r3_native.cpp
 * turns the result into the word-oracle text (ncs_f<frame>.txt, checked by tools\diag\word_oracle_r3.py) and, with
 * R3_NATIVE_EMIT, into r3nv_ndraw records for the RSX side.
 *
 * The R3 gcm context is [0x012B24E8]: +8 current, +0x18 enabled vertex arrays, +0x1C + 4*unit texture cache,
 * +0x5C fragment program, +0x60 vertex program (00B7DDA4 / 007E6AD8 / 00B79884 / 00B79CCC).
 */
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <array>
#include "ppu_recomp.h"
#include "r3_native_rec.h"

namespace r3nv {

enum : uint32_t {
    GCTX_PTR = 0x012B24E8u,   /* the current gcm context */
    FIFO_LIMIT = 0x012D70A4u, /* the command buffer's low-water end (FP rings are carved downward from it) */
};

inline uint32_t ld32(uint32_t ea) { const uint8_t* p = vm_base + ea; return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
inline uint16_t ld16(uint32_t ea) { const uint8_t* p = vm_base + ea; return (uint16_t)(p[0] << 8 | p[1]); }
inline uint8_t ld8(uint32_t ea) { return vm_base[ea]; }
inline bool ea_ok(uint32_t a) { return a >= 0x10000 && a < 0xF0000000u && !(a & 3); }

struct Ncs {
    struct Draw {
        std::string tok;                  /* "d K" + state + draw tokens (events are added at the end) */
        std::vector<uint32_t> clr, rep;
        bool unp = false;
    };
    std::map<uint32_t, uint32_t> reg;
    std::map<uint32_t, std::array<uint32_t, 4>> c;
    bool has_vpw = false;
    uint32_t vpw_n = 0, vpw_h = 0;
    uint32_t gctx = 0, tex[16] = {}, vp_cur = 0, fp_cur = 0;
    uint16_t va_mask = 0;
    uint32_t pl_cur = 0, pl_end = 0;      /* 007840D0's deferred-patch list [0x012B2E98] / end [0x012B2E9C] */
    bool unp = false, unsupported = false, records = false;
    std::vector<uint32_t> pend_clr;
    std::vector<Draw> draws;
    std::vector<r3nv_ndraw> nd;
    uint32_t cload = 0, pcache = ~0u;     /* the RSX's transform-constant load cursor (1EFC); 007E8A0C's packet cache */
    bool cload_ok = false;

    /* the gcm context's caches as the callback starts (it updates them; the model tracks its own copy) */
    void start()
    {
        gctx = ld32(GCTX_PTR);
        for (uint32_t u = 0; u < 16; u++) tex[u] = ld32(gctx + 0x1C + 4 * u);
        fp_cur = ld32(gctx + 0x5C);
        vp_cur = ld32(gctx + 0x60);
        va_mask = ld16(gctx + 0x18);
        pl_cur = ld32(0x012B2E98u);
        pl_end = ld32(0x012B2E9Cu);
    }
    void cst(uint32_t id, uint32_t a, uint32_t b, uint32_t x, uint32_t d) { c[id] = {a, b, x, d}; cload = id + 1; cload_ok = true; }
    void cst_ea(uint32_t id, uint32_t ea) { cst(id, ld32(ea), ld32(ea + 4), ld32(ea + 8), ld32(ea + 12)); }

    /* 00B7DDA4(gctx, unit, tex): 1A00 + 0x20 * unit (8 words) and 1840 + 4 * unit when the cache differs; not predicted */
    void texture(uint32_t unit, uint32_t t)
    {
        if (tex[unit] == t) return;
        tex[unit] = t;
        unp = true;
        for (uint32_t m = 0x1A00 + 0x20 * unit; m < 0x1A20 + 0x20 * unit; m += 4) reg.erase(m);   /* a modelled disable */
        reg.erase(0x1840 + 4 * unit);
    }

    /* 007E6AD8(gctx, tab, n, mask): 1740 + 4 * i = format for the masked entries, then 2 for ((old | 7) & ~new) */
    void formats(uint32_t tab, uint32_t n, uint32_t mask)
    {
        uint32_t now = 0;
        for (uint32_t j = 0; j < n; j++) {
            const uint32_t e = tab + 4 * j, i = ld8(e) & 0x3F;
            const uint32_t bit = i < 32 ? 1u << i : 0u;   /* slw: shift amounts 32-63 give 0 */
            if (!(mask & bit)) continue;
            now |= bit;
            reg[0x1740 + 4 * i] = (uint32_t)ld8(e + 3) << 8 | (uint32_t)ld8(e + 2) << 4 | ld8(e + 1);
        }
        uint32_t off = ((uint32_t)va_mask | 7) & ~(now & 0xFFFF);
        va_mask = (uint16_t)now;
        for (uint32_t i = 0; off; i++, off >>= 1)
            if (off & 1) reg[0x1740 + 4 * i] = 2;
    }

    /* 00B79CCC(gctx, vp): when not the cached VP: 1E9C = slot, ucode in 0B80 bursts, 1EA0 = slot, 1FF0 / 1FF4, 1EF8,
       then the program's constants */
    void vp(uint32_t p)
    {
        if (p == vp_cur) return;
        vp_cur = p;
        const uint32_t ni = ld16(p), slot = ld16(p + 2), code = p + ld16(p + 0x12);
        reg[0x1E9C] = slot;
        uint32_t h = 2166136261u;
        for (uint32_t w = 0; w < ni * 4; w++) {
            const uint32_t v = ld32(code + 4 * w);
            for (int b = 3; b >= 0; b--) { h ^= (v >> (8 * b)) & 0xFF; h *= 16777619u; }
        }
        vpw_n = ni; vpw_h = h; has_vpw = true;
        reg[0x1EA0] = slot;
        reg[0x1FF0] = ld32(p + 4);
        reg[0x1FF4] = ld32(p + 8);
        reg[0x1EF8] = ld32(p + 0xC);
        const uint32_t nc = ld16(p + 0x16), vals = p + ((nc * 4 + 0x27) & ~0xFu);
        for (uint32_t j = 0; j < nc; j++) cst_ea(ld32(p + 0x18 + 4 * j), vals + 16 * j);
    }

    /* 00B9C3D4(gctx, fp): 08E4 = [fp+0xC], or (fp+0x14 != 0 or fp+0xC == 0) a ring copy made now: not predicted */
    void fp_program(uint32_t f)
    {
        if (ld32(f + 0x14) != 0 || ld32(f + 0xC) == 0) { reg.erase(0x08E4); unp = true; }
        else reg[0x08E4] = ld32(f + 0xC);
    }

    /* 00B79884(gctx, fp): the cached FP -> 08E4 only; else 08E4, 1D60 = [fp+8], 0B40-0B64 (TEX_COORD_CONTROL) */
    void fp(uint32_t f)
    {
        const bool same = f == fp_cur;
        fp_program(f);
        if (same) return;
        fp_cur = f;
        reg[0x1D60] = ld32(f + 8);
        uint32_t a = ld16(f + 6), b = (uint32_t)ld16(f + 4) << 4;
        for (uint32_t j = 0; j < 10; j++, a >>= 1, b >>= 1) reg[0x0B40 + 4 * j] = (a & 1) | (b & 0x10);
    }

    /* words the guest makes the RSX execute from a prebuilt block (a CALL target up to its RETURN, or 007E8A0C's 7-word
       packet), as the RSX takes them: constants by the 1EFC cursor, VP ucode after 1E9C. Jumps / calls / other
       subchannels / a packet past the end / a partial constant: the rest is unpredicted */
    void words(uint32_t ea, uint32_t max, bool until_return)
    {
        std::vector<uint32_t> vpw;
        bool vp_on = false;
        uint32_t i = 0;
        while (i < max) {
            const uint32_t h = ld32(ea + 4 * i);
            if ((h & 0xFFFF0003u) == 0x00020000u) { if (!until_return) unp = true; break; }   /* RETURN */
            if ((h & 3) || (h & 0xA003E000u)) { unp = true; break; }
            const uint32_t m0 = h & 0x1FFCu, cnt = (h >> 18) & 0x7FFu;
            const bool ni = (h & 0x40000000u) != 0;
            i++;
            if (i + cnt > max) { unp = true; break; }
            uint32_t cw = 0;
            for (uint32_t j = 0; j < cnt; j++) {
                const uint32_t m = ni ? m0 : m0 + 4 * j, v = ld32(ea + 4 * (i + j));
                if (m == 0x0100) continue;
                if (m == 0x1EFC) { cload = v; cload_ok = true; continue; }
                if (m >= 0x1F00 && m < 0x1F80) {
                    if (!cload_ok) { unp = true; continue; }
                    const uint32_t x = cload * 4 + (m - 0x1F00) / 4;
                    c[x / 4][x % 4] = v;
                    cw++;
                    continue;
                }
                if (m == 0x1E9C) { reg[m] = v; vpw.clear(); vp_on = true; continue; }
                if (m >= 0x0B80 && m < 0x0C00) { if (vp_on) vpw.push_back(v); continue; }
                reg[m] = v;
            }
            if (cw & 3) unp = true;
            cload += cw / 4;
            i += cnt;
        }
        if (until_return && i >= max) unp = true;
        if (vp_on) {
            uint32_t h = 2166136261u;
            for (uint32_t v : vpw)
                for (int b = 3; b >= 0; b--) { h ^= (v >> (8 * b)) & 0xFF; h *= 16777619u; }
            vpw_n = (uint32_t)vpw.size() / 4; vpw_h = h; has_vpw = true;
        }
    }

    /* 007E8938(i): CALL the prebuilt block i of the table 0x012D81C0 (VP + its state); the entry becomes the context's
       +0x60 and the packet cache (0x00FE886C) resets */
    void call(uint32_t i)
    {
        const uint32_t entry = 0x012D81C0u + 8 * i;
        vp_cur = entry;
        pcache = ~0u;
        words(ld32(entry) + 4 * (uint32_t)ld16(entry + 4), 4096, true);
    }

    /* 007E8A0C(k): the 7 words of packet k of the current block, when it is not the cached one */
    void packet(uint32_t k)
    {
        if (k == pcache) return;
        words(ld32(vp_cur) + k * 0x20, 7, false);
        pcache = k;
    }

    /* an immediate-mode word (vertex data between SET_BEGIN_END(prim) and END) of the next draw, in FIFO order:
       printed as imm= and judged in order by word_oracle_r3; the native record has no room for them (WOVF) */
    std::vector<std::pair<uint32_t, uint32_t>> pend_imm;
    void imm(uint32_t m, uint32_t v) { pend_imm.emplace_back(m, v); }

    void clr(uint32_t v) { pend_clr.push_back(v); }
    /* GET_REPORT after the last draw so far (no draw yet: nothing in the FIFO to attach it to either) */
    void rep(uint32_t v) { if (!draws.empty()) draws.back().rep.push_back(v); }

    /* one guest draw: DRAW_INDEX_ARRAY of cnt indices from first (deferred: the range is patched in later) */
    void draw(uint32_t first, uint32_t cnt, bool deferred);
    /* one guest DRAW_ARRAYS draw: SET_BEGIN_END(prim), the raw 0x1814 words (first = w & 0xFFFFFF, count = (w >> 24) + 1) */
    void draw_arrays(uint32_t prim, const uint32_t* w, uint32_t nw);
    void finish_draw(Draw& d, uint32_t flags, uint32_t first, uint32_t cnt);
    std::string text() const;   /* the "d K ..." lines */
    void finish();              /* events into the records */
};

/* a family: models the callback for one record run; false = stop (s.unsupported says whether it is judged) */
typedef bool (*family_fn)(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);

/* r3_native_tie.cpp: a pure lifted leaf run on a copy of ctx, r3 = scratch below r1 (rows x 4 words out); the draw
   leaf 007840D0 */
void leaf_out(ppu_context* ctx, void (*fn)(ppu_context*), uint32_t r4, uint32_t r5, uint32_t rows, uint32_t* out);
void leaf(Ncs& s, uint32_t mesh, uint32_t lod, uint32_t inst);

bool tie_prepass(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);   /* r3_native_tie.cpp */
bool sky_dome(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);      /* r3_native_sky.cpp */
bool sky_clouds(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool sky_items(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool sky_items_add(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool fixed_geom(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);    /* r3_native_misc.cpp */
bool fixed_geom_cond(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool list_quads(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool list_quads2(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool particles(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool moby_prepass(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);  /* r3_native_moby.cpp */
bool moby_main(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool moby_blend(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool decal_custom(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);  /* r3_native_decal.cpp */
/* 007D623C on an uncompacted 0x56 pair list (0x20 apart; for the guppy dispatcher 00727C5C's decal groups) */
bool decal_pairs(Ncs& s, uint32_t pairs, uint32_t n);                                     /* r3_native_decal.cpp */
bool tie_main_23(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);   /* r3_native_tie_main.cpp */
bool tie_main_24(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool tie_blend_3a(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool tie_blend_3b(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool tie_blend_3f(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool tie_far_06(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);    /* r3_native_tie_far.cpp */
bool tie_far_27(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool tie_far_28(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool shrub_pass(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&), shrub_far(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&);   /* r3_native_shrub.cpp */
bool shrub_main_21(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&), shrub_main_22(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&),   /* r3_native_shrub_main.cpp */
     shrub_far_25(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&), shrub_far_26(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&);
bool shrub_3e(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&), shrub_38(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&),
     shrub_39(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&);   /* r3_native_shrub2.cpp */
bool guppy_sorted(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);  /* r3_native_guppy.cpp */
bool rt_shadow_19(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&), rt_shadow_1a(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&),
     rt_shadow_1c(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&), rt_shadow_12(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&),
     rt_shadow_11(ppu_context*, uint32_t, uint32_t, uint32_t, Ncs&);   /* r3_native_rt.cpp */
bool occl_proxy(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);    /* r3_native_occl.cpp */
bool screen_query(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);  /* r3_native_squery.cpp */

} // namespace r3nv

/* the begin hook of r3nv_run with a given model instead of the k_families lookup (harness: decal_pairs frames) */
void r3nv_run_with(ppu_context* ctx, uint32_t bucket, uint32_t opd, r3nv::family_fn fn);
