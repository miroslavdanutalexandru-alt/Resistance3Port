/* RSX_VOTE_OFFLOAD: the dynamic split of hook_pre_resolve (VKR2Upscaler.cpp). The render thread claims todo entries from
 * the bottom, the worker from the top, through one packed atomic (render next | worker end). Every entry must be claimed
 * exactly once, the render thread must only ever hold a prefix (so its neighbour reuse, entry index - 1, never reads a
 * worker entry), and the final low word must be the split point (render [0, mid), worker [mid, n)).
 * Build: clang-cl /nologo /O2 /EHsc /std:c++20 vote_offload_test.cpp */
#include <atomic>
#include <random>
#include <stdio.h>
#include <thread>
#include <vector>

using u32 = unsigned int;
using u64 = unsigned long long;
using usz = size_t;

static std::atomic<u64> s_range{0};

static bool claim(bool top, usz& out)
{
	u64 v = s_range.load(std::memory_order_relaxed);
	for (;;)
	{
		const u32 lo = static_cast<u32>(v), hi = static_cast<u32>(v >> 32);
		if (lo >= hi) return false;
		const u64 nv = top ? (static_cast<u64>(hi - 1) << 32) | lo : (static_cast<u64>(hi) << 32) | (lo + 1);
		if (s_range.compare_exchange_weak(v, nv, std::memory_order_acq_rel, std::memory_order_relaxed))
		{
			out = top ? hi - 1 : lo;
			return true;
		}
	}
}

int main()
{
	std::mt19937 rng(1234);
	int fails = 0;
	for (int it = 0; it < 3000; ++it)
	{
		const usz n = 32 + rng() % 2000;
		const u32 wspin = rng() % 400, rspin = rng() % 400, delay = rng() % 20000;
		std::vector<std::atomic<int>> owner(n);
		for (auto& o : owner) o = 0;
		s_range.store(static_cast<u64>(n) << 32);
		std::thread w([&]
		{
			for (volatile u32 d = 0; d < delay; d = d + 1) {}
			usz k;
			while (claim(true, k))
			{
				owner[k].fetch_add(2);
				for (volatile u32 d = 0; d < wspin; d = d + 1) {}
			}
		});
		usz k, expect = 0;
		while (claim(false, k))
		{
			if (k != expect++) fails++;
			owner[k].fetch_add(1);
			for (volatile u32 d = 0; d < rspin; d = d + 1) {}
		}
		w.join();
		const usz mid = static_cast<u32>(s_range.load());
		if (mid != expect) fails++;
		for (usz i = 0; i < n; ++i)
			if (owner[i] != (i < mid ? 1 : 2)) fails++;
	}
	printf("%s: %d failures\n", fails ? "FAIL" : "PASS", fails);
	return fails != 0;
}
