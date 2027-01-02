// Free virtual address space walking and GlobalMemoryStatusEx fallback checks (including Wine WoW64 wraparound).
#include "../../src/AddressSpace.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#endif

namespace {

unsigned g_checks = 0, g_bad = 0;

void Check(bool ok, const char* what, int line) {
  ++g_checks;
  if (!ok) {
    ++g_bad;
    std::printf("FAIL (line %d): %s\n", line, what);
  }
}

#define CHECK(cond) Check((cond), #cond, __LINE__)

constexpr uint64_t MB(uint64_t n) { return n << 20; }

template <typename Addr> struct Region {
  Addr base;
  Addr size;
  bool isFree;
};

template <typename Addr> AddressSpace::Info WalkMap(const std::vector<Region<Addr>>& map) {
  size_t i = 0;
  return AddressSpace::Walk<Addr>([&](Addr a, Addr& base, Addr& size, bool& isFree) {
    while (i < map.size() && static_cast<Addr>(map[i].base + map[i].size) <= a && static_cast<Addr>(map[i].base + map[i].size) > map[i].base) ++i;
    if (i >= map.size() || map[i].base != a) return false;
    base = map[i].base;
    size = map[i].size;
    isFree = map[i].isFree;
    ++i;
    return true;
  });
}

// Regression: Wine 11 WoW64 on macOS truncates 64-bit host RSS modulo 4 GiB, so GlobalMemoryStatusEx can report
// ~3 MB free while the 32-bit address space has >2 GB free and a 1808 MB contiguous free block.
void TestWineWow64Wraparound() {
  const std::vector<Region<uint32_t>> map = {
    { 0x00010000u, 0x1FFF0000u, false },  // ~512 MB used
    { 0x20000000u, 0x2BC00000u, true },   // 700 MB free
    { 0x4BC00000u, 0x42400000u, false },  // 1060 MB used
    { 0x8E000000u, 0x71000000u, true },   // 1808 MB free (largest block)
    { 0xFF000000u, 0x01000000u, false },  // 16 MB reserved; wraps base + size to 0 in 32-bit
  };

  auto wrappedStatus = [](uint64_t& avail, uint64_t& total) {
    avail = MB(3);
    total = 0xFFFE0000ull;
    return true;
  };

  int walks = 0;
  auto walk = [&]() {
    ++walks;
    return WalkMap(map);
  };

  // Fixes_OnFrame: must walk once, see 2508 MB free / 1808 MB largest block, and suppress the false warning.
  AddressSpace::Info va{};
  const bool low = AddressSpace::CheckLowMemory(250, 50, wrappedStatus, walk, va);
  CHECK(!low);
  CHECK(walks == 1);
  CHECK(va.freeMB == 2508);
  CHECK(va.largestBlockMB == 1808);
  CHECK(va.freeMB >= va.largestBlockMB);

  // KeepResources (limit 1200 MB): must not skip when real VA is 2508 MB.
  walks = 0;
  const unsigned keepVA = AddressSpace::FreeMB(1200, wrappedStatus, walk);
  CHECK(keepVA == 2508);
  CHECK(walks == 1);

  // SoundCache_OnFrame (limit > 700 MB): must not shrink sound cache when real VA is 2508 MB.
  walks = 0;
  const unsigned soundVA = AddressSpace::FreeMB(701, wrappedStatus, walk);
  CHECK(soundVA == 2508);
  CHECK(walks == 1);
}

// Fast path on healthy Windows: zero VirtualQuery walks when GlobalMemoryStatusEx reports plenty of VA.
void TestHealthyWindowsFastPath() {
  int walks = 0;
  auto failIfWalked = [&]() -> AddressSpace::Info {
    ++walks;
    return { 0, 0 };
  };
  auto healthy = [](uint64_t mb) {
    return [mb](uint64_t& avail, uint64_t& total) {
      avail = MB(mb);
      total = 0xFFFE0000ull;
      return true;
    };
  };

  AddressSpace::Info va{};
  CHECK(!AddressSpace::CheckLowMemory(250, 50, healthy(2508), failIfWalked, va));
  CHECK(walks == 0);

  // Exact boundary 2 * limitMB (500 MB) skips walking.
  CHECK(!AddressSpace::CheckLowMemory(250, 50, healthy(500), failIfWalked, va));
  CHECK(walks == 0);

  // FreeMB fast path for KeepResources and SoundCache.
  CHECK(AddressSpace::FreeMB(1200, healthy(2508), failIfWalked) == 2508);
  CHECK(AddressSpace::FreeMB(1200, healthy(1200), failIfWalked) == 1200);
  CHECK(AddressSpace::FreeMB(701, healthy(701), failIfWalked) == 701);
  CHECK(walks == 0);

  // Disabled warning (limitMB == 0) never warns and never walks.
  CHECK(!AddressSpace::CheckLowMemory(0, 50, healthy(3), failIfWalked, va));
  CHECK(walks == 0);
}

void TestGenuineLowMemoryAndFragmentation() {
  auto status = [](uint64_t mb) {
    return [mb](uint64_t& avail, uint64_t& total) {
      avail = MB(mb);
      total = 0xFFFE0000ull;
      return true;
    };
  };

  // Just below 2 * limitMB (499 MB) walks once and sees healthy VA -> no warning.
  int walks = 0;
  AddressSpace::Info va{};
  CHECK(!AddressSpace::CheckLowMemory(
      250, 50, status(499),
      [&]() {
        ++walks;
        return AddressSpace::Info{ 499, 200 };
      },
      va));
  CHECK(walks == 1);
  CHECK(va.freeMB == 499 && va.largestBlockMB == 200);

  // Genuine low total VA -> warns with exact walked numbers.
  walks = 0;
  CHECK(AddressSpace::CheckLowMemory(
      250, 50, status(180),
      [&]() {
        ++walks;
        return AddressSpace::Info{ 180, 120 };
      },
      va));
  CHECK(walks == 1);
  CHECK(va.freeMB == 180 && va.largestBlockMB == 120);

  // Wrapped GlobalMemoryStatusEx (3 MB) when real VA is also genuinely low (180 MB) -> reports real 180 MB, not 3 MB.
  walks = 0;
  CHECK(AddressSpace::CheckLowMemory(
      250, 50, status(3),
      [&]() {
        ++walks;
        return AddressSpace::Info{ 180, 120 };
      },
      va));
  CHECK(walks == 1);
  CHECK(va.freeMB == 180 && va.largestBlockMB == 120);

  // Enough total VA (300 MB) but fragmented (largest block 40 MB < 50 MB) -> warns.
  walks = 0;
  CHECK(AddressSpace::CheckLowMemory(
      250, 50, status(300),
      [&]() {
        ++walks;
        return AddressSpace::Info{ 300, 40 };
      },
      va));
  CHECK(walks == 1);
  CHECK(va.freeMB == 300 && va.largestBlockMB == 40);

  // Large limitMB must not overflow 2 * limitMB in 32-bit arithmetic.
  walks = 0;
  CHECK(AddressSpace::CheckLowMemory(
      0x80000000u, 50, status(2000),
      [&]() {
        ++walks;
        return AddressSpace::Info{ 2000, 1000 };
      },
      va));
  CHECK(walks == 1);

  // Small limitMB where 2 * limitMB < needBlockMB still catches missing contiguous block.
  walks = 0;
  CHECK(AddressSpace::CheckLowMemory(
      10, 50, status(30),
      [&]() {
        ++walks;
        return AddressSpace::Info{ 30, 30 };
      },
      va));
  CHECK(walks == 1);
}

void TestInvalidMemoryStatus() {
  int walks = 0;
  auto walk = [&]() {
    ++walks;
    return AddressSpace::Info{ 2200, 1500 };
  };
  AddressSpace::Info va{};

  // GlobalMemoryStatusEx failure.
  auto failed = [](uint64_t&, uint64_t&) { return false; };
  CHECK(!AddressSpace::CheckLowMemory(250, 50, failed, walk, va));
  CHECK(walks == 1 && va.freeMB == 2200);
  CHECK(AddressSpace::FreeMB(1200, failed, walk) == 2200);
  CHECK(walks == 2);

  // Zero total virtual memory.
  walks = 0;
  auto zeroTotal = [](uint64_t& avail, uint64_t& total) {
    avail = 0;
    total = 0;
    return true;
  };
  CHECK(AddressSpace::FreeMB(0, zeroTotal, walk) == 2200);
  CHECK(walks == 1);

  // Underflowed ullAvailVirtual > ullTotalVirtual.
  walks = 0;
  auto underflow = [](uint64_t& avail, uint64_t& total) {
    avail = ~0ull;
    total = 0xFFFE0000ull;
    return true;
  };
  CHECK(!AddressSpace::CheckLowMemory(250, 50, underflow, walk, va));
  CHECK(walks == 1 && va.freeMB == 2200);
  CHECK(AddressSpace::FreeMB(1200, underflow, walk) == 2200);
  CHECK(walks == 2);
}

void TestWalkEdgeCases() {
  // 32-bit wraparound where the top region itself is MEM_FREE: must count it and break without looping.
  const std::vector<Region<uint32_t>> topFree = {
    { 0x00010000u, 0xEFFF0000u, false }, { 0xF0000000u, 0x10000000u, true },  // 256 MB at top of 32-bit space; base + size wraps to 0
  };
  const AddressSpace::Info top = WalkMap(topFree);
  CHECK(top.freeMB == 256);
  CHECK(top.largestBlockMB == 256);

  // Multi-region sum exceeding 4 GiB in 64-bit verifies uint64_t accumulation does not truncate at 32 bits.
  const std::vector<Region<uint64_t>> wide = {
    { 0x00010000ull, MB(3072), true },
    { 0x00010000ull + MB(3072), MB(16), false },
    { 0x00010000ull + MB(3088), MB(2048), true },
  };
  const AddressSpace::Info big = WalkMap(wide);
  CHECK(big.freeMB == 5120);
  CHECK(big.largestBlockMB == 3072);
  CHECK(big.freeMB >= big.largestBlockMB);

  // RegionSize == 0 must break immediately without looping.
  int calls = 0;
  const AddressSpace::Info zeroSize = AddressSpace::Walk<uint32_t>([&](uint32_t a, uint32_t& base, uint32_t& size, bool& isFree) {
    ++calls;
    base = a;
    size = 0;
    isFree = true;
    return calls < 10;
  });
  CHECK(calls == 1);
  CHECK(zeroSize.freeMB == 0 && zeroSize.largestBlockMB == 0);

  // Immediate query failure returns { 0, 0 }.
  const AddressSpace::Info empty = AddressSpace::Walk<uint32_t>([](uint32_t, uint32_t&, uint32_t&, bool&) { return false; });
  CHECK(empty.freeMB == 0 && empty.largestBlockMB == 0);
}

void TestMinTracker() {
  // Default value before any sample.
  AddressSpace::MinTracker fresh;
  CHECK(fresh.Value() == 0);

  auto mkStatus = [](uint64_t mb) {
    return [mb](uint64_t& avail, uint64_t& total) {
      avail = MB(mb);
      total = 0xFFFE0000ull;
      return true;
    };
  };

  // Healthy Windows: zero walks across SessionBegin, TreeScope, and SessionEnd.
  {
    AddressSpace::MinTracker t;
    int walks = 0;
    auto walk = [&]() {
      ++walks;
      return AddressSpace::Info{ 0, 0 };
    };
    for (uint64_t mb : { 2500ull, 2420ull, 2460ull }) t.Sample(500, mkStatus(mb), walk);
    t.Finish(walk);
    CHECK(walks == 0);
    CHECK(t.trust == AddressSpace::Trust::Unknown);
    CHECK(t.Value() == 2420);
  }

  // Low-memory native Windows monotonic drop: verifies once, promotes to Trusted, and does zero walks thereafter.
  {
    AddressSpace::MinTracker t;
    int walks = 0;
    uint64_t cur = 450;
    auto st = [&](uint64_t& avail, uint64_t& total) {
      avail = MB(cur);
      total = 0xFFFE0000ull;
      return true;
    };
    auto walk = [&]() {
      ++walks;
      return AddressSpace::Info{ static_cast<unsigned>(cur), 100 };
    };
    for (uint64_t mb : { 450ull, 420ull, 390ull, 350ull }) {
      cur = mb;
      t.Sample(500, st, walk);
    }
    t.Finish(walk);
    CHECK(walks == 1);
    CHECK(t.trust == AddressSpace::Trust::Trusted);
    CHECK(t.Value() == 350);
  }

  // Failure after Trusted preserves the already-verified minimum rather than clobbering it with a higher walk.
  {
    AddressSpace::MinTracker t;
    int walks = 0;
    unsigned realMB = 400;
    auto walk = [&]() {
      ++walks;
      return AddressSpace::Info{ realMB, 100 };
    };
    auto fail = [](uint64_t&, uint64_t&) { return false; };
    t.Sample(500, mkStatus(400), walk);
    CHECK(walks == 1 && t.trust == AddressSpace::Trust::Trusted && t.Value() == 400);
    realMB = 450;
    t.Sample(500, fail, walk);
    CHECK(walks == 2 && t.trust == AddressSpace::Trust::Untrusted && t.Value() == 400);
    realMB = 430;
    t.Finish(walk);
    CHECK(walks == 3 && t.Value() == 400);
  }

  // Over-reporting below threshold (raw 450 MB vs real 150 MB) switches to Untrusted and Finish lowers further.
  {
    AddressSpace::MinTracker t;
    int walks = 0;
    unsigned realMB = 150;
    auto walk = [&]() {
      ++walks;
      return AddressSpace::Info{ realMB, 80 };
    };
    t.Sample(500, mkStatus(450), walk);
    CHECK(walks == 1 && t.trust == AddressSpace::Trust::Untrusted && t.Value() == 150);
    t.Sample(500, mkStatus(450), walk);
    CHECK(walks == 1);
    realMB = 120;
    t.Finish(walk);
    CHECK(walks == 2 && t.Value() == 120);
  }

  // Wine WoW64 wrapped from start: 1 walk at begin + 1 walk at end, zero mid-session walks.
  {
    AddressSpace::MinTracker t;
    int walks = 0;
    unsigned realMB = 2500;
    auto walk = [&]() {
      ++walks;
      return AddressSpace::Info{ realMB, 1808 };
    };
    for (int i = 0; i < 20; ++i) t.Sample(500, mkStatus(3), walk);
    CHECK(walks == 1);
    CHECK(t.trust == AddressSpace::Trust::Untrusted);
    CHECK(t.Value() == 2500);
    realMB = 2300;
    t.Finish(walk);
    CHECK(walks == 2);
    CHECK(t.Value() == 2300);
  }

  // Wine WoW64 wraps mid-session: discards earlier unverified GlobalMemoryStatusEx reading (600 MB).
  {
    AddressSpace::MinTracker t;
    int walks = 0;
    unsigned realMB = 2400;
    auto walk = [&]() {
      ++walks;
      return AddressSpace::Info{ realMB, 1800 };
    };
    t.Sample(500, mkStatus(600), walk);
    CHECK(walks == 0 && t.Value() == 600);
    for (int i = 0; i < 10; ++i) t.Sample(500, mkStatus(3), walk);
    CHECK(walks == 1 && t.trust == AddressSpace::Trust::Untrusted && t.Value() == 2400);
    realMB = 2350;
    t.Finish(walk);
    CHECK(walks == 2 && t.Value() == 2350);
  }

  // GlobalMemoryStatusEx failure from start falls back cleanly.
  {
    AddressSpace::MinTracker t;
    int walks = 0;
    auto fail = [](uint64_t&, uint64_t&) { return false; };
    auto walk = [&]() {
      ++walks;
      return AddressSpace::Info{ 1900, 1200 };
    };
    t.Sample(500, fail, walk);
    t.Sample(500, fail, walk);
    t.Finish(walk);
    CHECK(walks == 2 && t.trust == AddressSpace::Trust::Untrusted && t.Value() == 1900);
  }
}

#ifdef _WIN32
void TestLiveWin32() {
  auto liveStatus = [](uint64_t& avail, uint64_t& total) {
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return false;
    avail = ms.ullAvailVirtual;
    total = ms.ullTotalVirtual;
    return true;
  };
  auto liveWalk = []() {
    return AddressSpace::Walk<uintptr_t>([](uintptr_t a, uintptr_t& base, uintptr_t& size, bool& isFree) {
      MEMORY_BASIC_INFORMATION mi;
      if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi))) return false;
      base = reinterpret_cast<uintptr_t>(mi.BaseAddress);
      size = static_cast<uintptr_t>(mi.RegionSize);
      isFree = mi.State == MEM_FREE;
      return true;
    });
  };

  const AddressSpace::Info va = liveWalk();
  CHECK(va.freeMB > 0);
  CHECK(va.largestBlockMB > 0);
  CHECK(va.freeMB >= va.largestBlockMB);

  const unsigned freeMB = AddressSpace::FreeMB(1200, liveStatus, liveWalk);
  CHECK(freeMB > 0);

  AddressSpace::Info lowOut{};
  CHECK(!AddressSpace::CheckLowMemory(0, 50, liveStatus, liveWalk, lowOut));
}
#endif

}  // namespace

int main() {
  TestWineWow64Wraparound();
  TestHealthyWindowsFastPath();
  TestGenuineLowMemoryAndFragmentation();
  TestInvalidMemoryStatus();
  TestWalkEdgeCases();
  TestMinTracker();
#ifdef _WIN32
  TestLiveWin32();
#endif
  std::printf("%u checks, %u failed\n", g_checks, g_bad);
  return g_bad != 0;
}
