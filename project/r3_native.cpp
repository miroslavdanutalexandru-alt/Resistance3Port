/*
 * R3_NATIVE: native-renderer run markers and the word-oracle model of the record runs (tmp NATIVE_RE.md §14; the R3
 * port of R2's r2_native.cpp, §6.1 / §9).
 *
 * Around every record-run callback of the bucket dispatcher 006C28E4 (cb(records, n): kind 2, the OPD at the first
 * record's +0xC, and kind 1, the bucket's override OPD at renderer + 0xA8 + 0x1C * bucket, which is how the tie
 * pre-pass 007867A0 of buckets 2 / 4 / 0xD runs) the hooks in tools\hooks\r3.json write two NV4097 NO_OPERATION
 * packets into the game's own command buffer:
 *
 *   begin: 0x40000000 | 5 << 18 | 0x0100, 'NATV', 1 << 31 | cap << 30 | bucket << 16 | run, emitter (the callback's
 *          address), seq, frame. With R3_FIFO_DIFF capturing this frame cap = 1 and seq / frame are the callback's
 *          fifodiff_index.csv seq and frame (else 0), so the oracle's passes join the FIFO-diff records.
 *   end:   0x40000000 | 2 << 18 | 0x0100, 'NATV', 0 << 31 | bucket << 16 | run
 *
 * The RSX side (VKR3Native.cpp, R3_NATIVE as well) sees them in FIFO order between the run's draws.
 *
 *   R3_NATIVE=0 / unset   off (default): each hook is one predicted branch on g_r3nv_on, nothing is written
 *   R3_NATIVE=1           markers only
 *   R3_NATIVE=shadow      markers + the shadow-mode oracle on the RSX side; with R3_FIFO_DIFF capturing, also the
 *                         word-oracle records <R3_FIFO_DIFF dir>\ncs_f<frame>.txt of the modelled families (table
 *                         k_families below; checked by tools\diag\word_oracle_r3.py)
 *   R3_NATIVE_BUCKETS=<list>   optional: only these bucket ids, e.g. "2,4,0x23-0x24" (default all)
 *   R3_NATIVE_EMIT=1      shadow: also hand the records to the RSX side (r3nv_push_run, r3_native_rec.h)
 *   R3_NATIVE_RECORD=<dir>     shadow: records for every modelled run (implies R3_NATIVE_EMIT), keyed by an own seq
 *                         0x80000000 | n that the markers carry (cap = 1) instead of the FIFO-diff seq
 *
 * The markers take 36 bytes of the command buffer per run; they are skipped when the room to the buffer's low-water
 * end [0x012D70A4] is short (the guest's own loops stop at 0x8000 bytes of room). The end marker only follows a
 * written begin marker.
 */
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <atomic>
#include <string>
#include <vector>
#include "ppu_recomp.h"
#include "r3_native_ncs.h"

extern "C" int g_r3nv_on;
int g_r3nv_on = 0;

extern "C" int g_r3fd_on;
extern "C" uint32_t r3fd_cur_seq(uint32_t* frame);   /* r3_fifodiff.cpp */
extern "C" const char* r3fd_dir(void);               /* r3_fifodiff.cpp: the R3_FIFO_DIFF folder */

using namespace r3nv;

/* the RSX side (VKR3Native.cpp) defines r3nv_push_run; without it the records go nowhere */
extern "C" void r3nv_push_run_none(uint32_t, const r3nv_ndraw*, uint32_t) {}
#pragma comment(linker, "/alternatename:r3nv_push_run=r3nv_push_run_none")

namespace {

int g_shadow = 0, g_emit = 0, g_record = 0;
std::atomic<uint32_t> g_rec_seq{0};
uint8_t g_buckets[256];
uint32_t g_run = 0;
uint32_t g_open_bucket = ~0u, g_open_run = 0;

/* one line per family: the callback's address -> its model */
struct Family { uint32_t emitter; family_fn fn; };
const Family k_families[] = {
    { 0x007867A0u, tie_prepass },   /* tie pre-pass, buckets 2 / 4 / 0xD (r3_native_tie.cpp) */
    { 0x0076DDE0u, sky_dome },      /* sky dome, bucket 0x32 (r3_native_sky.cpp) */
    { 0x0076E4ECu, sky_clouds },    /* sky clouds, bucket 0x35 */
    { 0x0076EE18u, sky_items },     /* sky items, buckets 0x33 / 0x36 */
    { 0x0076F190u, sky_items_add }, /* sky items (additive), buckets 0x34 / 0x37 */
    { 0x0076B3F8u, fixed_geom },    /* fixed geometry, bucket 0xB (r3_native_misc.cpp) */
    { 0x0076B9C8u, fixed_geom_cond }, /* fixed geometry, conditional render, bucket 0x40 */
    { 0x0072B870u, list_quads },    /* list family (QUADS), bucket 0xA */
    { 0x0072BCB4u, list_quads2 },   /* list family (QUADS), bucket 0x41 */
    { 0x007E4D08u, particles },     /* particles, bucket 0x58 */
    { 0x007D1BF8u, moby_prepass },  /* moby pre-pass, buckets 8 / 0xF / 0x14 (r3_native_moby.cpp) */
    { 0x007D37A4u, moby_main },     /* moby main pass, bucket 0x2A */
    { 0x007D4220u, moby_blend },    /* moby blended pass, bucket 0x3C */
    { 0x007D623Cu, decal_custom },  /* per-record callbacks, bucket 0x5C (r3_native_decal.cpp) */
    { 0x00788678u, tie_main_23 },   /* tie main pass, bucket 0x23 (r3_native_tie_main.cpp) */
    { 0x0078BCCCu, tie_main_24 },   /* tie main pass, bucket 0x24 */
    { 0x0078D8E8u, tie_far_06 },    /* far-range tie wrappers: bucket 6 (pre-pass) (r3_native_tie_far.cpp) */
    { 0x0078E028u, tie_far_27 },    /* bucket 0x27 (main 0x23) */
    { 0x0078DC88u, tie_far_28 },    /* bucket 0x28 (main 0x24) */
    { 0x00789E58u, tie_blend_3a },  /* blended ties: bucket 0x3A (r3_native_tie_main.cpp) */
    { 0x0078C500u, tie_blend_3b },  /* bucket 0x3B */
    { 0x0078B400u, tie_blend_3f },  /* bucket 0x3F */
    { 0x00792D40u, shrub_pass }, { 0x00799248u, shrub_far },   /* shrubs 3 / 5 / 0xE and 7 (r3_native_shrub.cpp) */
    { 0x007949F0u, shrub_main_21 }, { 0x00797198u, shrub_main_22 },   /* shrub main 0x21 / 0x22 (r3_native_shrub_main.cpp) */
    { 0x00799988u, shrub_far_25 }, { 0x007995E8u, shrub_far_26 },     /* far-range shrub main 0x25 / 0x26 */
    { 0x00796880u, shrub_3e },   /* shrub bucket 0x3E (r3_native_shrub2.cpp) */
    { 0x007953B8u, shrub_38 }, { 0x00797A50u, shrub_39 },   /* shrub buckets 0x38 / 0x39 (r3_native_shrub2.cpp) */
    { 0x00727C5Cu, guppy_sorted },  /* guppy sorted pass, bucket 0x56 (r3_native_guppy.cpp) */
    { 0x00BAE198u, rt_shadow_19 },   /* RT pass, bucket 0x19 (00778978, r3_native_rt.cpp) */
    { 0x00BAE1C8u, rt_shadow_1a },   /* RT composite, bucket 0x1A (00779E00, r3_native_rt.cpp) */
    { 0x0077AED0u, rt_shadow_1c },   /* RT copy quad, bucket 0x1C (0077AED0, r3_native_rt.cpp) */
    { 0x0074ED10u, occl_proxy },   /* occlusion proxies, buckets 0x16 / 0x29 (r3_native_occl.cpp) */
    { 0x0073F32Cu, screen_query }, /* screen pixel-count queries, bucket 0x5A (r3_native_squery.cpp) */
    { 0x00774700u, rt_shadow_12 },   /* RT downsample / edge fill, bucket 0x12 (00774700, r3_native_rt.cpp) */
    { 0x00738BC0u, rt_shadow_11 },   /* resolve quad, bucket 0x11 (00738BC0, r3_native_rt.cpp) */
};

inline void st32(uint32_t ea, uint32_t v) { uint8_t* p = vm_base + ea; p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

bool emit(const uint32_t* w, uint32_t n)
{
    const uint32_t c = ld32(GCTX_PTR);
    if (!ea_ok(c)) return false;
    const uint32_t cur = ld32(c + 8), lim = ld32(FIFO_LIMIT);
    if (!ea_ok(cur) || !ea_ok(lim) || cur + 4 * n + 0x1000 > lim || cur + 4 * n < cur) return false;
    for (uint32_t i = 0; i < n; i++) st32(cur + 4 * i, w[i]);
    st32(c + 8, cur + 4 * n);
    return true;
}

void parse_buckets(const char* s)
{
    memset(g_buckets, 0, sizeof g_buckets);
    while (s && *s) {
        char* e = nullptr;
        unsigned long a = strtoul(s, &e, 0), b = a;
        if (e == s) break;
        if (*e == '-') { const char* t = e + 1; b = strtoul(t, &e, 0); if (e == t) b = a; }
        for (unsigned long i = a; i <= b && i < 256; i++) g_buckets[i] = 1;
        s = e;
        while (*s == ',' || *s == ' ' || *s == ';') s++;
    }
}

struct Init {
    Init()
    {
        const char* e = getenv("R3_NATIVE");
        if (!e || !*e || *e == '0' || !_stricmp(e, "off")) return;
        memset(g_buckets, 1, sizeof g_buckets);
        if (const char* b = getenv("R3_NATIVE_BUCKETS")) if (*b) parse_buckets(b);
        g_r3nv_on = 1;
        g_shadow = !_stricmp(e, "shadow");
        if (const char* m = getenv("R3_NATIVE_EMIT")) g_emit = g_shadow && *m && *m != '0';
        if (const char* r = getenv("R3_NATIVE_RECORD")) if (g_shadow && *r) g_record = g_emit = 1;
    }
} s_init;

struct NcsFile { FILE* f = nullptr; uint32_t frame = 0xFFFFFFFFu; } g_ncs;

void ncs_open(uint32_t frame)
{
    if (g_ncs.frame == frame && g_ncs.f) return;
    if (g_ncs.f) { fclose(g_ncs.f); g_ncs.f = nullptr; }
    g_ncs.frame = frame;
    char path[512];
    snprintf(path, sizeof path, "%s\\ncs_f%06u.txt", r3fd_dir(), frame);
    g_ncs.f = fopen(path, "w");
    if (g_ncs.f) fputs("# R2NCS 1\n# R3 (project/r3_native.cpp)\n", g_ncs.f);
}

void model(ppu_context* ctx, family_fn fn, uint32_t bucket, uint32_t emitter, uint32_t fseq, uint32_t frame, uint32_t seq)
{
    static std::mutex mu;   /* 006C28E4 single-threaded is unverified */
    std::lock_guard<std::mutex> lk(mu);
    if (fseq) ncs_open(frame);
    Ncs s;
    s.records = g_emit != 0;
    s.start();
    fn(ctx, bucket, (uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4], s);
    s.finish();
    if (g_emit && !s.unsupported) r3nv_push_run(seq, s.nd.data(), (uint32_t)s.nd.size());
    if (!fseq || !g_ncs.f) return;
    fprintf(g_ncs.f, "run seq %u bucket 0x%02X emitter 0x%08X draws %u%s\n%s", fseq, bucket & 0xFF, emitter,
            (uint32_t)s.draws.size(), s.unsupported ? " unsupported" : "", s.text().c_str());
    fflush(g_ncs.f);
}

} // namespace

/* ---- Ncs: draws -> tokens / records ---- */
namespace r3nv {

static void tok(std::string& s, const char* fmt, uint32_t a, uint32_t b = 0)
{
    char t[64];
    snprintf(t, sizeof t, fmt, a, b);
    s += ' ';
    s += t;
}

void Ncs::draw(uint32_t first, uint32_t cnt, bool deferred)
{
    Draw& d = draws.emplace_back();
    char hb[48];
    snprintf(hb, sizeof hb, "d %u", (uint32_t)draws.size() - 1);
    d.tok = hb;
    for (const auto& [m, v] : reg) tok(d.tok, "%04X=%08X", m, v);
    if (has_vpw) tok(d.tok, "vpw=%X:%08X", vpw_n, vpw_h);
    for (const auto& [id, v] : c) {
        snprintf(hb, sizeof hb, " c%u=%08X,%08X,%08X,%08X", id, v[0], v[1], v[2], v[3]);
        d.tok += hb;
    }
    if (deferred) d.tok += " draw=05:I:?";
    else {
        d.tok += " draw=05:I:";
        if (!cnt) d.tok += "-";
        for (uint32_t k = 0; k < cnt; k += 256) {
            snprintf(hb, sizeof hb, "%s%X+%X", k ? "," : "", (first + k) & 0xFFFFFFu, cnt - k < 256 ? cnt - k : 256u);
            d.tok += hb;
        }
    }
    finish_draw(d, deferred ? R3NV_D_DEFERRED : 0u, first, cnt);
}

void Ncs::draw_arrays(uint32_t prim, const uint32_t* w, uint32_t nw)
{
    Draw& d = draws.emplace_back();
    char hb[48];
    snprintf(hb, sizeof hb, "d %u", (uint32_t)draws.size() - 1);
    d.tok = hb;
    for (const auto& [m, v] : reg) tok(d.tok, "%04X=%08X", m, v);
    if (has_vpw) tok(d.tok, "vpw=%X:%08X", vpw_n, vpw_h);
    for (const auto& [id, v] : c) {
        snprintf(hb, sizeof hb, " c%u=%08X,%08X,%08X,%08X", id, v[0], v[1], v[2], v[3]);
        d.tok += hb;
    }
    snprintf(hb, sizeof hb, " draw=%02X:A:", prim);
    d.tok += hb;
    if (!nw) d.tok += "-";
    uint32_t cnt = 0;
    for (uint32_t i = 0; i < nw; i++) {
        snprintf(hb, sizeof hb, "%s%X+%X", i ? "," : "", w[i] & 0xFFFFFFu, (w[i] >> 24) + 1);
        d.tok += hb;
        cnt += (w[i] >> 24) + 1;
    }
    finish_draw(d, R3NV_D_ARRAYS | R3NV_D_DEFERRED, nw ? w[0] : 0, cnt);
}

void Ncs::finish_draw(Draw& d, uint32_t flags, uint32_t first, uint32_t cnt)
{
    d.clr.swap(pend_clr);
    d.unp = unp;
    unp = false;
    const bool has_imm = !pend_imm.empty();
    if (has_imm) {
        d.tok += " imm=";
        char hb[24];
        for (size_t i = 0; i < pend_imm.size(); i++) {
            snprintf(hb, sizeof hb, "%s%04X:%08X", i ? "," : "", pend_imm[i].first, pend_imm[i].second);
            d.tok += hb;
        }
        pend_imm.clear();
    }
    if (!records) return;
    r3nv_ndraw& r = nd.emplace_back();
    memset(&r, 0, sizeof r);
    auto has = [&](uint32_t m, uint32_t& out) { const auto it = reg.find(m); if (it == reg.end()) return false; out = it->second; return true; };
    uint32_t dummy = 0;
    has(0x1738, r.r1738);
    r.flags = flags | (d.unp ? R3NV_D_UNP : 0u) |
              (has(0x1690, r.r1690) ? R3NV_D_HAS1690 : 0u) |
              (has(0x181C, r.r181c) && has(0x1820, r.r1820) ? R3NV_D_HAS181C : 0u) |
              (has(0x1834, r.r1834) ? R3NV_D_HAS1834 : 0u) | (has(0x183C, r.r183c) ? R3NV_D_HAS183C : 0u) |
              (has(0x1E98, dummy) ? R3NV_D_COND : 0u) | (has_imm ? R3NV_D_WOVF : 0u);
    r.first = first & 0xFFFFFFu;
    r.count = cnt;
    for (const auto& [id, v] : c) {
        if (r.nc == R3NV_MAX_C) { r.flags |= R3NV_D_COVF; break; }
        r.cid[r.nc] = (uint16_t)id; memcpy(r.cv[r.nc], v.data(), 16); r.nc++;
    }
    for (const auto& [m, v] : reg) {
        if (r.nw == R3NV_MAX_W) { r.flags |= R3NV_D_WOVF; break; }
        r.wm[r.nw] = (uint16_t)m; r.wv[r.nw] = v; r.nw++;
    }
}

void Ncs::finish()
{
    if (!records) return;
    for (size_t i = 0; i < draws.size() && i < nd.size(); i++) {
        if (!draws[i].clr.empty()) nd[i].flags |= R3NV_D_CLR;
        if (!draws[i].rep.empty()) { nd[i].flags |= R3NV_D_REP; nd[i].rep = draws[i].rep.back(); }
    }
}

std::string Ncs::text() const
{
    std::string out;
    for (const Draw& d : draws) {
        out += d.tok;
        for (uint32_t v : d.clr) tok(out, "clr=%X", v);
        for (uint32_t v : d.rep) tok(out, "rep=%08X", v);
        if (d.unp) out += " unp=flags";
        out += '\n';
    }
    return out;
}

} // namespace r3nv

/* 006C28E4, before / after a record-run callback cb(records, n) (kinds 1 and 2; R_28 the bucket, opd the callback's
   OPD). The begin hook runs after r3fd_cb, so the FIFO-diff callback seq is known. */
/* force: run this model instead of the k_families lookup (r3nv_run_with, harness only) */
static void run_hook(ppu_context* ctx, uint32_t begin, uint32_t bucket, uint32_t opd, family_fn force)
{
    const uint32_t b = bucket & 0xFF;
    if (begin) {
        g_open_bucket = ~0u;
        if (bucket > 0x3FFF || !g_buckets[b]) return;
        const uint32_t run = g_run++ & 0xFFFF;
        const uint32_t emitter = ea_ok(opd) ? ld32(opd) : 0;
        uint32_t fd_frame = 0;
        const uint32_t fseq = g_r3fd_on ? r3fd_cur_seq(&fd_frame) : 0;
        const uint32_t seq = g_record ? 0x80000000u | (g_rec_seq++ & 0x7FFFFFFFu) : fseq;
        if (g_shadow && seq) {
            family_fn fn = force;
            if (!fn)
                for (const Family& f : k_families)
                    if (f.emitter == emitter) { fn = f.fn; break; }
            if (fn) model(ctx, fn, bucket, emitter, fseq, fd_frame, seq);
        }
        const uint32_t w[6] = { 0x40000000u | 5u << 18 | 0x0100u, 0x4E415456u, 1u << 31 | (seq ? 1u << 30 : 0u) | bucket << 16 | run,
                                emitter, seq, fd_frame };
        if (emit(w, 6)) { g_open_bucket = bucket; g_open_run = run; }
    } else {
        if (g_open_bucket != bucket) return;
        g_open_bucket = ~0u;
        const uint32_t w[3] = { 0x40000000u | 2u << 18 | 0x0100u, 0x4E415456u, bucket << 16 | g_open_run };
        emit(w, 3);
    }
}

extern "C" void r3nv_run(ppu_context* ctx, uint32_t begin, uint32_t bucket, uint32_t opd)
{
    run_hook(ctx, begin, bucket, opd, nullptr);
}

void r3nv_run_with(ppu_context* ctx, uint32_t bucket, uint32_t opd, r3nv::family_fn fn)
{
    run_hook(ctx, 1, bucket, opd, fn);
}
