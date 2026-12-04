// R3PORT: R3_RSX_MT offline benchmark (ideas of port_rsx_mt.h, not the renderer code).
// One "rsx" thread runs frames of per-draw CPU work plus texture staging copies; with offload the copies go
// to one ordered helper thread (bounded spin, then a blocking wait) and rsx drains it at a few label points
// and at the submit, as the port does. "Game" threads (PPU / SPU stand-ins) burn a fixed amount of CPU per
// frame. The process is limited to N logical CPUs so the laptop's 4-thread budget can be checked on a
// bigger machine. Prints rsx-thread ms per frame, drain-wait ms and helper ms for inline vs offload.
// Build: cl /O2 /std:c++20 /EHsc rsx_mt_bench.cpp
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <algorithm>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

using clk = std::chrono::steady_clock;
static double ms_since(clk::time_point t) { return std::chrono::duration<double, std::milli>(clk::now() - t).count(); }

// fixed amount of work (calibrated once, unloaded), so time lost to preemption shows up in the results
static double g_iters_per_us = 0;
static void spin_iters(unsigned long long n)
{
	volatile unsigned x = 1;
	for (unsigned long long i = 0; i < n; i++) x = x * 1664525u + 1013904223u;
}
static void burn_us(double us) { spin_iters(static_cast<unsigned long long>(us * g_iters_per_us)); }
static void calibrate()
{
	double best = 1e9;
	for (int i = 0; i < 5; i++) { const auto t = clk::now(); spin_iters(20000000); best = (std::min)(best, ms_since(t)); }
	g_iters_per_us = 20000000.0 / (best * 1000.0);
}

struct helper
{
	std::mutex m;
	std::deque<std::function<void()>> q;
	std::atomic<unsigned> pending_sig{0};
	std::atomic<unsigned long long> enq{0}, done{0};
	std::atomic<bool> quit{false}, sleeping{false};
	std::atomic<double> work_ms{0};
	unsigned spin_us;
	std::thread t;

	explicit helper(unsigned spin) : spin_us(spin) { t = std::thread([this] { loop(); }); }
	~helper() { quit = true; pending_sig.fetch_add(1); pending_sig.notify_one(); t.join(); }

	void push(std::function<void()>&& f)
	{
		{ std::lock_guard l(m); q.push_back(std::move(f)); }
		enq.fetch_add(1);
		pending_sig.fetch_add(1, std::memory_order_release);
		pending_sig.notify_one();
	}

	void loop()
	{
		for (;;)
		{
			std::function<void()> f;
			{ std::lock_guard l(m); if (!q.empty()) { f = std::move(q.front()); q.pop_front(); } }
			if (f)
			{
				const auto t0 = clk::now();
				f();
				work_ms.store(work_ms.load() + ms_since(t0));
				done.fetch_add(1, std::memory_order_release);
				continue;
			}
			if (quit) return;
			const unsigned seen = pending_sig.load(std::memory_order_acquire);
			const auto t0 = clk::now();
			bool got = false;
			while (std::chrono::duration<double, std::micro>(clk::now() - t0).count() < spin_us)
			{
				if (pending_sig.load(std::memory_order_acquire) != seen) { got = true; break; }
				YieldProcessor();
			}
			if (!got) { sleeping = true; if (pending_sig.load() == seen) pending_sig.wait(seen, std::memory_order_acquire); sleeping = false; }
		}
	}

	// bounded spin, then yield, then Sleep(0) (port_backoff on < 8 logical CPUs)
	double drain()
	{
		if (done.load(std::memory_order_acquire) == enq.load()) return 0;
		const auto t0 = clk::now();
		for (unsigned n = 0; done.load(std::memory_order_acquire) != enq.load(); ++n)
		{
			if (n < 64) YieldProcessor();
			else if (n < 256) SwitchToThread();
			else Sleep(0);
		}
		return ms_since(t0);
	}
};

struct cfg
{
	unsigned cpus = 4, game_threads = 3, frames = 120, draws = 2500, uploads = 300, upload_kb = 64, labels = 4, spin_us = 50;
	double draw_us = 8.0, game_ms = 14.0;
};

struct result { double rsx_ms, drain_ms, helper_ms, frame_ms; };

static result run(const cfg& c, bool offload)
{
	const size_t sz = size_t(c.upload_kb) * 1024;
	std::vector<unsigned char> src(sz * 64), heap(sz * c.uploads);
	for (size_t i = 0; i < src.size(); i++) src[i] = static_cast<unsigned char>(i * 31);

	std::unique_ptr<helper> h;
	if (offload) h = std::make_unique<helper>(c.spin_us);

	std::atomic<unsigned> frame{0};
	std::atomic<unsigned> game_done{0};
	std::atomic<bool> stop{false};
	std::vector<std::thread> game;
	for (unsigned g = 0; g < c.game_threads; g++)
	{
		game.emplace_back([&] {
			unsigned last = 0;
			while (!stop)
			{
				const unsigned f = frame.load();
				if (f == last) { frame.wait(f); continue; }
				last = f;
				burn_us(c.game_ms * 1000);
				game_done.fetch_add(1);
				game_done.notify_all();
			}
		});
	}

	double rsx_total = 0, drain_total = 0;
	const auto t_all = clk::now();
	for (unsigned f = 1; f <= c.frames; f++)
	{
		game_done = 0;
		frame = f;
		frame.notify_all();

		const auto t0 = clk::now();
		double drain = 0;
		const unsigned per_up = c.draws / (c.uploads ? c.uploads : 1);
		unsigned up = 0;
		for (unsigned d = 0; d < c.draws; d++)
		{
			burn_us(c.draw_us);
			if (c.uploads && d % per_up == 0 && up < c.uploads)
			{
				unsigned char* dst = heap.data() + size_t(up) * sz;
				const unsigned char* s = src.data() + size_t((f * 7 + up) % 64) * sz;
				if (offload) h->push([dst, s, sz] { std::memcpy(dst, s, sz); });
				else std::memcpy(dst, s, sz);
				up++;
			}
			if (offload && c.labels && d % (c.draws / c.labels) == c.draws / c.labels - 1) drain += h->drain();
		}
		if (offload) drain += h->drain(); // submit
		const double rsx = ms_since(t0);
		rsx_total += rsx;
		drain_total += drain;

		unsigned gd = game_done.load();
		while (gd < c.game_threads) { game_done.wait(gd); gd = game_done.load(); }
	}
	const double all = ms_since(t_all);
	stop = true;
	frame = c.frames + 1;
	frame.notify_all();
	for (auto& t : game) t.join();
	const double helper_ms = h ? h->work_ms.load() : 0;
	return { rsx_total / c.frames, drain_total / c.frames, helper_ms / c.frames, all / c.frames };
}

int main(int argc, char** argv)
{
	cfg c;
	for (int i = 1; i + 1 < argc; i += 2)
	{
		const char* k = argv[i];
		const double v = std::atof(argv[i + 1]);
		if (!std::strcmp(k, "cpus")) c.cpus = unsigned(v);
		else if (!std::strcmp(k, "game")) c.game_threads = unsigned(v);
		else if (!std::strcmp(k, "game_ms")) c.game_ms = v;
		else if (!std::strcmp(k, "draws")) c.draws = unsigned(v);
		else if (!std::strcmp(k, "draw_us")) c.draw_us = v;
		else if (!std::strcmp(k, "uploads")) c.uploads = unsigned(v);
		else if (!std::strcmp(k, "kb")) c.upload_kb = unsigned(v);
		else if (!std::strcmp(k, "labels")) c.labels = unsigned(v);
		else if (!std::strcmp(k, "spin")) c.spin_us = unsigned(v);
		else if (!std::strcmp(k, "frames")) c.frames = unsigned(v);
	}
	calibrate();
	SetProcessAffinityMask(GetCurrentProcess(), (DWORD_PTR(1) << c.cpus) - 1);
	std::printf("cpus %u game %u x %.1f ms, draws %u x %.1f us, uploads %u x %u KB, labels %u, spin %u us\n",
		c.cpus, c.game_threads, c.game_ms, c.draws, c.draw_us, c.uploads, c.upload_kb, c.labels, c.spin_us);
	run(c, false); // warm-up
	const result a = run(c, false), b = run(c, true);
	std::printf("  inline : rsx %6.2f ms/frame, frame %6.2f ms\n", a.rsx_ms, a.frame_ms);
	std::printf("  offload: rsx %6.2f ms/frame (drain wait %5.2f), helper %5.2f ms, frame %6.2f ms\n", b.rsx_ms, b.drain_ms, b.helper_ms, b.frame_ms);
	return 0;
}
