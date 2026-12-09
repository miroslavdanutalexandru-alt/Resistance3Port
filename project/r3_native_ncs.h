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
    void cst(uint32_t id, uint32_t a, uint32_t b, uint32_t x, uint32_t d) { c[id] = {a, b, x, d}; }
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

bool tie_prepass(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);   /* r3_native_tie.cpp */
bool sky_dome(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);      /* r3_native_sky.cpp */
bool sky_clouds(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool sky_items(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool sky_items_add(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool fixed_geom(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);    /* r3_native_misc.cpp */
bool fixed_geom_cond(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool list_quads(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);
bool particles(ppu_context* ctx, uint32_t bucket, uint32_t recs, uint32_t n, Ncs& s);

} // namespace r3nv
