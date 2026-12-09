// Model test for RSX_TEXFLICKER_FIX (VKProgramPipeline.cpp descriptor_table_t::r2_push, RSX_PUSH_DELTA).
// Random slot writes, pushes, command-buffer breaks (full push) and foreign consumers of m_descriptors_dirty
// (template / set paths). After every push the pushed state must equal the table's slots.
// Build: clang-cl /O2 /EHsc push_pending_test.cpp
#include <cstdio>
#include <random>
#include <vector>

struct table
{
	bool fix;
	std::vector<int> slots, gpu;
	std::vector<bool> dirty, pending;
	bool any_dirty = false, seeded = false, current = false;

	table(int n, bool f) : fix(f), slots(n, 0), gpu(n, -1), dirty(n, false), pending(n, true) {}

	void notify(int s, int v) { slots[s] = v; dirty[s] = true; pending[s] = true; any_dirty = true; }
	void consume() { std::fill(dirty.begin(), dirty.end(), false); }
	void push()
	{
		const int n = int(slots.size());
		bool delta = false;
		if (any_dirty || !seeded)
		{
			delta = seeded && current;
			any_dirty = false;
			seeded = true;
		}
		else if (current)
		{
			return;
		}
		for (int i = 0; i < n; ++i)
		{
			if (delta && !(fix ? pending[i] : dirty[i])) continue;
			gpu[i] = slots[i];
		}
		std::fill(dirty.begin(), dirty.end(), false);
		if (fix) std::fill(pending.begin(), pending.end(), false);
		current = true;
	}
};

static bool run(unsigned seed, bool fix)
{
	std::mt19937 rng(seed);
	table t(6, fix);
	for (int step = 0; step < 400; ++step)
	{
		const unsigned op = rng() % 10;
		if (op < 5) t.notify(int(rng() % 6), int(rng() % 4));
		else if (op == 5) t.consume();
		else if (op == 6) t.current = false;
		else
		{
			t.push();
			if (t.gpu != t.slots) return false;
		}
	}
	return true;
}

int main()
{
	int bad_fix = 0, bad_old = 0;
	for (unsigned s = 1; s <= 2000; ++s)
	{
		bad_fix += !run(s, true);
		bad_old += !run(s, false);
	}
	std::printf("fix: %d/2000 seeds diverge, old: %d/2000\n", bad_fix, bad_old);
	const bool ok = bad_fix == 0 && bad_old > 0;
	std::printf("%s\n", ok ? "PASS" : "FAIL");
	return ok ? 0 : 1;
}
