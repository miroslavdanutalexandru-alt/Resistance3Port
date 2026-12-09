/* Resistance 3 port -- FIFO-diff trace (R3_FIFO_DIFF, diagnostic, default off).
 *
 * The R3 copy of the R2 port's r2_fifodiff.cpp, for the hybrid native renderer (tmp\audit\NATIVE_RE.md §14). For a
 * few frames it records every record-run callback of the render-bucket dispatcher func_006C28E4 (bucket id, callback
 * OPD, record array, pushbuffer put before/after) and the NV4097 words the callback wrote (copied right after it
 * returns, and again at the next frame, after the SPU index-trim patches), plus the targets of the JUMP/CALL words in
 * them. The R2 emitter / view / job hooks are not ported. The container is the R2 one ('R2FD' magic, same records), so
 * tools\diag\word_oracle.py, fifo_diff.py and native_oracle.py read it unchanged.
 *
 *   R3_FIFO_DIFF=1 | <dir>     on (files in logs\fifodiff, or <dir>); unset/0 = off
 *   R3_FIFO_DIFF_FRAMES=s:n    also capture n frames from flip s once (default: none)
 *   R3_FIFO_DIFF_COUNT=n       frames per capture (default 3, 1..16)
 *   R3_FIFO_DIFF_TRIGGER=file  start a capture when this file appears (it is deleted)
 *   R3_FIFO_DIFF_DUMP=bytes    bytes dumped per pointer (default 0x100, max 0x1000)
 *   Pause key (game window focused) starts a capture.
 *
 * Off: every hook in the lifted code is one predicted branch on g_r3fd_on.
 * Output (little-endian container, guest bytes kept big-endian as in memory):
 *   <dir>\fifodiff_f<frame>.bin   header 'R2FD', version, frame, 0, flags
 *                                 then records {u32 type, u32 len, payload}
 *   <dir>\fifodiff_index.csv      one line per bucket callback
 */
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>
#include <unordered_set>
#include "ppu_recomp.h"

extern "C" uint32_t cellGcm_flip_request_count(void);
extern "C" uint32_t gcm_io_offset_to_ea(uint32_t io);

extern "C" int g_r3fd_on;
int g_r3fd_on = 0;

namespace {

enum : uint32_t {
    REC_CB = 1, REC_ARGS = 2, REC_BLOB = 3, REC_FIFO = 4, REC_JOB = 5, REC_CBEND = 6,
    REC_FOLLOW = 7, REC_JOBPARAM = 8, REC_JOBCMD = 9, REC_NOTE = 10, REC_VIEW = 11,
};
constexpr uint32_t FIFO_EARLY = 1, FIFO_LATE = 2;
constexpr size_t FRAME_CAP = 96u << 20;     /* bytes per frame file */
constexpr uint32_t FOLLOW_MAX = 0x10000;     /* bytes per JUMP/CALL target */
constexpr uint32_t RANGE_MAX = 0x800000;     /* a callback writing more is treated as wrapped */

std::mutex g_mu;
std::string g_dir;
uint32_t g_dump = 0x100, g_count = 3;
uint32_t g_auto_from = 0, g_auto_n = 0;
std::string g_trigger;

uint32_t g_frame = 0xFFFFFFFFu;     /* flip count seen last */
uint32_t g_cap_from = 1, g_cap_to = 0; /* capture window [from, to) */
bool g_cap = false;                  /* the current frame is captured */

uint32_t g_seq = 0;
uint32_t g_pause_was = 0;
size_t g_dropped = 0;
size_t g_late_reserve = 0;           /* bytes kept free for the late copies of this frame's ranges */
bool g_late = false;                 /* writing the late copies / the closing note: may use the reserve */
constexpr size_t NOTE_RESERVE = 256; /* the "dropped" note always fits */

std::vector<uint8_t> g_buf;
std::vector<std::string> g_csv;
std::unordered_set<uint64_t> g_seen;         /* (ea, hash) of blobs written this frame */
struct Range { uint32_t put0, put1, bucket, seq; };
std::vector<Range> g_ranges;                 /* re-read at the next frame (late copy) */

struct Cb { uint32_t kind, bucket, opd, func, r3, r4, put0, seq, args, blobs; } g_cb{};
bool g_in_cb = false;


/* ---- guest memory, read only where Windows says it is readable ---- */
bool readable(uint32_t ea, uint32_t n)
{
    if (!n || (uint64_t)ea + n > 0x100000000ull || ea < 0x10000) return false;
    const uint8_t* p = vm_base + ea;
    const uint8_t* e = p + n;
    while (p < e) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
        const DWORD pr = mi.Protect & 0xFF;
        if ((mi.Protect & PAGE_GUARD) || pr == PAGE_NOACCESS || pr == 0) return false;
        p = (const uint8_t*)mi.BaseAddress + mi.RegionSize;
    }
    return true;
}
int copy_seh(void* dst, const void* src, size_t n)
{
    __try { memcpy(dst, src, n); return 1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
bool rd(uint32_t ea, void* dst, uint32_t n) { return readable(ea, n) && copy_seh(dst, vm_base + ea, n); }
uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
uint32_t rd32(uint32_t ea, uint32_t def = 0) { uint8_t b[4]; return rd(ea, b, 4) ? be32(b) : def; }
bool looks_ea(uint32_t v) { return v >= 0x10000 && !(v & 3) && (v < 0x10000000u || (v >= 0xC0000000u && v < 0xE0000000u)); }

/* current pushbuffer put: the gcm context is [0x012B24E8] (006C28E4 R_24 + 0x24E8), current at +8 */
uint32_t cur_put()
{
    const uint32_t c = rd32(0x012B24E8u);
    return c ? rd32(c + 8) : 0;
}

/* ---- record writer ---- */
void rec(uint32_t type, const void* a, uint32_t na, const void* b = nullptr, uint32_t nb = 0)
{
    const uint32_t len = na + nb;
    const size_t late = g_late ? 0 : g_late_reserve; /* <= FRAME_CAP - NOTE_RESERVE (clamped in r3fd_cb_end) */
    const size_t cap = FRAME_CAP - NOTE_RESERVE - (std::min)(late, FRAME_CAP - NOTE_RESERVE);
    if (g_buf.size() + 8 + len > (type == REC_NOTE ? FRAME_CAP : cap)) { g_dropped += 8 + len; return; }
    const size_t o = g_buf.size();
    g_buf.resize(o + 8 + len);
    memcpy(&g_buf[o], &type, 4); memcpy(&g_buf[o + 4], &len, 4);
    if (na) memcpy(&g_buf[o + 8], a, na);
    if (nb) memcpy(&g_buf[o + 8 + na], b, nb);
}
uint64_t fnv(const uint8_t* p, size_t n) { uint64_t h = 1469598103934665603ull; while (n--) h = (h ^ *p++) * 1099511628211ull; return h; }

/* dump n bytes at ea once per frame and content; returns 1 if new */
int blob(uint32_t ea, uint32_t n, uint32_t parent, uint32_t tag)
{
    if (!looks_ea(ea)) return 0;
    std::vector<uint8_t> b(n);
    while (n && !rd(ea, b.data(), n)) n >>= 1;          /* the end may cross into an unreadable page */
    if (n < 16) return 0;
    const uint64_t k = fnv(b.data(), n) ^ ((uint64_t)ea << 32);
    if (!g_seen.insert(k).second) return 0;
    const uint32_t h[4] = { ea, n, parent, tag };
    rec(REC_BLOB, h, sizeof h, b.data(), n);
    if (g_in_cb) g_cb.blobs++;
    return 1;
}
/* blob at ea plus one level: every EA-looking word in its first 0x40 bytes */
void blob_follow(uint32_t ea, uint32_t tag)
{
    if (!blob(ea, g_dump, 0, tag)) return;
    uint8_t b[0x40];
    if (!rd(ea, b, sizeof b)) return;
    for (int i = 0; i < 0x40; i += 4) { const uint32_t v = be32(b + i); if (looks_ea(v) && v != ea) blob(v, g_dump, ea, tag); }
}

/* ---- NV4097 walk: draws (BEGIN_END != 0) and JUMP/CALL targets ---- */
struct Walk { uint32_t draws = 0; std::vector<std::pair<uint32_t, uint32_t>> jumps; uint32_t end_words = 0; };
Walk walk(const uint8_t* p, uint32_t nw, bool stop_at_jump)
{
    Walk w; uint32_t i = 0;
    while (i < nw) {
        const uint32_t v = be32(p + 4 * i);
        if ((v & 0xE0000003u) == 0x20000000u || (v & 3) == 1 || (v & 3) == 2) {   /* old jump, jump, call */
            const uint32_t off = (v & 3) == 0 ? (v & 0x1FFFFFFCu) : (v & 0xFFFFFFFCu);
            w.jumps.push_back({ i, off });
            i++;
            if (stop_at_jump && (v & 3) != 2) break;
            continue;
        }
        if ((v & 0xFFFF0003u) == 0x00020000u) { i++; if (stop_at_jump) break; continue; }   /* return */
        const uint32_t cnt = (v >> 18) & 0x7FF, m = v & 0xFFFC;
        if (m == 0x1808 && cnt && i + 1 < nw && be32(p + 4 * (i + 1))) w.draws++;
        i += 1 + cnt;
    }
    w.end_words = i < nw ? i : nw;
    return w;
}

void fifo(uint32_t put0, uint32_t put1, uint32_t flags, uint32_t bucket, uint32_t seq, uint32_t* draws)
{
    if (!put0 || put1 <= put0 || put1 - put0 > RANGE_MAX) {
        const uint32_t h[6] = { put0, put1, flags | 0x80, bucket, seq, 0 };
        rec(REC_FIFO, h, sizeof h);
        return;
    }
    const uint32_t n = put1 - put0;
    std::vector<uint8_t> b(n);
    if (!rd(put0, b.data(), n)) return;
    const uint32_t h[6] = { put0, put1, flags, bucket, seq, 0 };
    rec(REC_FIFO, h, sizeof h, b.data(), n);
    Walk w = walk(b.data(), n / 4, false);
    uint32_t d = w.draws;
    /* out-of-line sub-views (shadow casters) are JUMP/CALL-spliced: copy the targets too */
    for (auto& j : w.jumps) {
        const uint32_t ea = gcm_io_offset_to_ea(j.second);
        if (!ea) continue;
        uint32_t k = FOLLOW_MAX;
        std::vector<uint8_t> t(k);
        while (k >= 64 && !rd(ea, t.data(), k)) k >>= 1;
        if (k < 64) continue;
        Walk tw = walk(t.data(), k / 4, true);
        const uint32_t used = tw.end_words * 4;
        const uint32_t fh[6] = { put0 + 4 * j.first, j.second, ea, flags, bucket, seq };
        rec(REC_FOLLOW, fh, sizeof fh, t.data(), used);
        d += tw.draws;
    }
    if (draws) *draws = d;
}

void flush_frame(uint32_t frame)
{
    /* late copy: the SPU patches (igIndexTrim) have landed by the next frame */
    g_late = true;
    for (const Range& r : g_ranges) fifo(r.put0, r.put1, FIFO_LATE, r.bucket, r.seq, nullptr);
    const size_t dropped = g_dropped;
    if (dropped) { char m[64]; int n = snprintf(m, sizeof m, "dropped %zu bytes", dropped); rec(REC_NOTE, m, (uint32_t)n); }
    g_late = false;
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\fifodiff_f%06u.bin", g_dir.c_str(), frame);
    if (FILE* f = fopen(path, "wb")) {
        const uint32_t h[5] = { 0x44463252u /* 'R2FD' */, 1, frame, 0, (uint32_t)g_dump };
        fwrite(h, sizeof h, 1, f);
        fwrite(g_buf.data(), 1, g_buf.size(), f);
        fclose(f);
    }
    snprintf(path, sizeof path, "%s\\fifodiff_index.csv", g_dir.c_str());
    const bool fresh = GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES;
    if (FILE* f = fopen(path, "a")) {
        if (fresh) fputs("frame,seq,kind,bucket,opd,func,put0,put1,bytes,draws,args,blobs\n", f);
        for (auto& l : g_csv) fputs(l.c_str(), f);
        fclose(f);
    }
    fprintf(stderr, "[fifodiff] frame %u: %zu callbacks, %.1f MB -> %s, %zu bytes dropped\n", frame, g_csv.size(), g_buf.size() / 1048576.0, g_dir.c_str(), dropped);
    if (dropped) fprintf(stderr, "[fifodiff] frame %u: TRUNCATED, %zu bytes dropped at the %zu MB cap (late copies kept)\n", frame, dropped, FRAME_CAP >> 20);
    g_buf.clear(); g_csv.clear(); g_seen.clear(); g_ranges.clear(); g_dropped = 0; g_late_reserve = 0;
}


bool game_focused()
{
    DWORD pid = 0;
    HWND w = GetForegroundWindow();
    return w && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId();
}

/* called with g_mu held; true if this frame is captured */
bool tick()
{
    const uint32_t f = cellGcm_flip_request_count();
    if (f == g_frame) return g_cap;
    if (g_cap) flush_frame(g_frame);
    g_frame = f;
    if (g_cap_to <= f) {                        /* no capture running: look for a start */
        bool go = false;
        const uint32_t k = (GetAsyncKeyState(VK_PAUSE) & 0x8000) ? 1u : 0u;
        if (k && !g_pause_was && game_focused()) go = true;
        g_pause_was = k;
        if (!g_trigger.empty() && GetFileAttributesA(g_trigger.c_str()) != INVALID_FILE_ATTRIBUTES) {
            DeleteFileA(g_trigger.c_str());
            go = true;
        }
        if (go) { g_cap_from = f + 1; g_cap_to = f + 1 + g_count; fprintf(stderr, "[fifodiff] capture of frames %u..%u requested\n", g_cap_from, g_cap_to - 1); }
        else if (g_auto_n && f >= g_auto_from) { g_cap_from = f; g_cap_to = f + g_auto_n; g_auto_n = 0; }
    }
    g_cap = f >= g_cap_from && f < g_cap_to;
    if (g_cap) g_buf.reserve(8u << 20);
    return g_cap;
}

struct Init {
    Init()
    {
        const char* e = getenv("R3_FIFO_DIFF");
        if (!e || !*e || *e == '0' || !_stricmp(e, "off")) return;
        g_dir = (!strcmp(e, "1") || !_stricmp(e, "on")) ? std::string("logs\\fifodiff") : std::string(e);
        CreateDirectoryA("logs", nullptr);
        CreateDirectoryA(g_dir.c_str(), nullptr);
        if (const char* d = getenv("R3_FIFO_DIFF_DUMP")) { uint32_t v = strtoul(d, nullptr, 0); g_dump = v < 0x40 ? 0x40 : v > 0x1000 ? 0x1000 : (v + 15) & ~15u; }
        if (const char* c = getenv("R3_FIFO_DIFF_COUNT")) { uint32_t v = strtoul(c, nullptr, 0); g_count = v < 1 ? 1 : v > 16 ? 16 : v; }
        if (const char* fr = getenv("R3_FIFO_DIFF_FRAMES")) {
            unsigned s = 0, n = 0;
            if (sscanf(fr, "%u:%u", &s, &n) >= 1) { g_auto_from = s; g_auto_n = n ? (n > 16 ? 16 : n) : g_count; }
        }
        if (const char* t = getenv("R3_FIFO_DIFF_TRIGGER")) g_trigger = t;
        g_r3fd_on = 1;
        fprintf(stderr, "[fifodiff] on: %s, %u frames per capture (Pause key%s%s), dump 0x%X\n", g_dir.c_str(), g_count,
                g_trigger.empty() ? "" : " or trigger file ", g_trigger.c_str(), g_dump);
    }
} s_init;

} // namespace

/* ---- hooks (tools\hooks\r3.json); each is behind `if (g_r3fd_on)` in the lifted code ---- */

/* 006C28E4, before a record-run callback cb(records, n): kind 2 (OPD = the first record's +0xC) or kind 1 (the
   bucket's override OPD at renderer+0xA8+0x1C*bucket, e.g. the tie pre-pass 007867A0 for buckets 2 / 4 / 0xD) */
extern "C" void r3fd_cb(ppu_context* ctx, uint32_t kind, uint32_t bucket, uint32_t opd, uint32_t r3, uint32_t r4)
{
    (void)ctx;
    std::lock_guard<std::mutex> l(g_mu);
    if (!tick()) return;
    g_cb = { kind, bucket, opd, rd32(opd), r3, r4, cur_put(), ++g_seq, 0, 0 };
    g_in_cb = true;
    const uint32_t h[8] = { kind, bucket, opd, g_cb.func, r3, r4, g_cb.put0, g_cb.seq };
    rec(REC_CB, h, sizeof h);
    if ((kind == 1 || kind == 2) && looks_ea(r3) && r4 && r4 < 0x10000) {      /* the 16-byte records of this run */
        const uint32_t n = r4 * 16 > 0x4000 ? 0x4000 : r4 * 16;
        std::vector<uint8_t> b(n);
        if (rd(r3, b.data(), n)) {
            const uint32_t bh[4] = { r3, n, 0, 0xB0C0u };
            rec(REC_BLOB, bh, sizeof bh, b.data(), n);
            for (uint32_t i = 0; i < n / 16; i++) blob_follow(be32(&b[i * 16 + 4]), 0x0B1Eu);   /* record +4: object EA */
        }
    }
}

extern "C" void r3fd_cb_end(ppu_context* ctx, uint32_t kind, uint32_t bucket)
{
    (void)ctx;
    std::lock_guard<std::mutex> l(g_mu);
    if (!g_cap || !g_in_cb || g_frame != cellGcm_flip_request_count()) { g_in_cb = false; return; }
    const uint32_t put1 = cur_put();
    const uint32_t h[4] = { kind, bucket, put1, g_cb.seq };
    rec(REC_CBEND, h, sizeof h);
    uint32_t draws = 0;
    fifo(g_cb.put0, put1, FIFO_EARLY, bucket, g_cb.seq, &draws);
    g_ranges.push_back({ g_cb.put0, put1, bucket, g_cb.seq });
    /* the late copy is the same range again (+ header and its JUMP/CALL targets, bounded by FOLLOW_MAX each) */
    if (put1 > g_cb.put0 && put1 - g_cb.put0 <= RANGE_MAX) g_late_reserve = (std::min)(g_late_reserve + 8 + 24 + (put1 - g_cb.put0), FRAME_CAP - NOTE_RESERVE);
    char line[200];
    snprintf(line, sizeof line, "%u,%u,%u,%u,%08X,%08X,%08X,%08X,%d,%u,%u,%u\n", g_frame, g_cb.seq, kind, bucket, g_cb.opd, g_cb.func,
             g_cb.put0, put1, (put1 > g_cb.put0 && put1 - g_cb.put0 <= RANGE_MAX) ? (int)(put1 - g_cb.put0) : -1, draws, g_cb.args, g_cb.blobs);
    g_csv.push_back(line);
    g_in_cb = false;
}

/* R3_NATIVE (r3_native.cpp): the open callback's seq and frame while this frame is captured, so the native oracle's
 * passes join fifodiff_index.csv; 0 when not capturing */
extern "C" uint32_t r3fd_cur_seq(uint32_t* frame)
{
    std::lock_guard<std::mutex> l(g_mu);
    if (!g_cap || !g_in_cb) return 0;
    *frame = g_frame;
    return g_cb.seq;
}

/* R3_NATIVE shadow (r3_native.cpp): the capture folder, for its ncs_f<frame>.txt word-oracle records */
extern "C" const char* r3fd_dir(void)
{
    return g_dir.c_str();
}

