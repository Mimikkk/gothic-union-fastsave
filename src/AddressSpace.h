#pragma once
#include <climits>
#include <cstdint>

// Free virtual address space of this 32-bit process. Nothing here knows Windows or the game, so tests can run it with
// synthetic address maps (including 32-bit wraparound and wrapped GlobalMemoryStatusEx values).
//
// Under Wine WoW64 on macOS, GlobalMemoryStatusEx subtracts 64-bit host resident memory truncated modulo 4 GiB, so
// ullAvailVirtual can wrap near 0 even while gigabytes of 32-bit address space are free. Fast paths check
// GlobalMemoryStatusEx first and fall back to a single VirtualQuery walk only when the reported value is low or invalid.
namespace AddressSpace {

struct Info {
  unsigned freeMB = 0;
  unsigned largestBlockMB = 0;
};

// Walks user address space from 0x10000 in one pass. query(addr, base, size, isFree) mirrors VirtualQuery.
template <typename Addr, typename QueryFn>
Info Walk(QueryFn&& query) {
  uint64_t total = 0, best = 0;
  for (Addr a = 0x10000; ; ) {
    Addr base = 0, size = 0;
    bool isFree = false;
    if (!query(a, base, size, isFree)) break;
    if (isFree) {
      total += size;
      if (size > best) best = size;
    }
    Addr next = static_cast<Addr>(base + size);
    if (next <= a) break;
    a = next;
  }
  return { static_cast<unsigned>(total >> 20), static_cast<unsigned>(best >> 20) };
}

// Returns free MB from statusFn (GlobalMemoryStatusEx) when valid and >= verifyBelowMB; otherwise walks via walkFn.
template <typename StatusFn, typename WalkFn>
unsigned FreeMB(unsigned verifyBelowMB, StatusFn&& statusFn, WalkFn&& walkFn) {
  uint64_t avail = 0, total = 0;
  if (statusFn(avail, total) && total > 0 && avail <= total) {
    uint64_t mb = avail >> 20;
    if (mb >= verifyBelowMB) return mb > UINT_MAX ? UINT_MAX : static_cast<unsigned>(mb);
  }
  return walkFn().freeMB;
}

// Low-memory check for Fixes_OnFrame: skips the walk when GlobalMemoryStatusEx reports >= 2 * limitMB free;
// otherwise walks once and decides using the exact walked freeMB and largestBlockMB.
template <typename StatusFn, typename WalkFn>
bool CheckLowMemory(unsigned limitMB, unsigned needBlockMB, StatusFn&& statusFn, WalkFn&& walkFn, Info& out) {
  if (limitMB == 0) return false;
  uint64_t avail = 0, total = 0;
  if (statusFn(avail, total) && total > 0 && avail <= total) {
    uint64_t mb = avail >> 20;
    if (mb >= 2ull * limitMB && mb >= needBlockMB) return false;
  }
  out = walkFn();
  return out.freeMB < limitMB || out.largestBlockMB < needBlockMB;
}

enum class Trust { Unknown, Trusted, Untrusted };

// Tracks the minimum free address space during a load/save session without walking VirtualQuery on hot paths.
// Below verifyBelowMB, verifies GlobalMemoryStatusEx once: matching readings promote to Trusted (no further walks even
// as VA drops monotonically); failed or sharply disagreeing readings switch to Untrusted (O(1) mid-session, one exact
// walk in Finish() after session timing ends).
struct MinTracker {
  unsigned minMB = UINT_MAX;
  Trust trust = Trust::Unknown;

  unsigned Value() const { return minMB == UINT_MAX ? 0 : minMB; }

  template <typename StatusFn, typename WalkFn>
  void Sample(unsigned verifyBelowMB, StatusFn&& statusFn, WalkFn&& walkFn) {
    if (trust == Trust::Untrusted) return;
    uint64_t avail = 0, total = 0;
    const bool ok = statusFn(avail, total) && total > 0 && avail <= total;
    const uint64_t raw = ok ? (avail >> 20) : 0;
    if (trust == Trust::Trusted) {
      if (ok) {
        const unsigned mb = raw > UINT_MAX ? UINT_MAX : static_cast<unsigned>(raw);
        if (mb < minMB) minMB = mb;
        return;
      }
      trust = Trust::Untrusted;
      const unsigned real = walkFn().freeMB;
      if (real < minMB) minMB = real;
      return;
    }
    if (ok && raw >= verifyBelowMB) {
      const unsigned mb = raw > UINT_MAX ? UINT_MAX : static_cast<unsigned>(raw);
      if (mb < minMB) minMB = mb;
      return;
    }
    if (ok && raw >= minMB) return;
    const unsigned real = walkFn().freeMB;
    if (!ok || real > raw + 64ull || raw > real + 64ull) {
      trust = Trust::Untrusted;
      minMB = real;
      return;
    }
    trust = Trust::Trusted;
    if (real < minMB) minMB = real;
  }

  template <typename WalkFn>
  void Finish(WalkFn&& walkFn) {
    if (trust != Trust::Untrusted) return;
    const unsigned real = walkFn().freeMB;
    if (real < minMB) minMB = real;
  }
};

} // namespace AddressSpace
