#pragma once
// zCSparseArray<zCObject*, zTWriteObjectEntry> without virtual calls: same entries, same sizes, same probe order.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace sparse {
using u32 = std::uint32_t;
struct Entry {
  void* key;
  void* object;
  int index;
  u32 refs;
};  // refs: top bit = used, the rest = probes that passed here
struct Table {
  u32 vtable, iterators, size, minSize;
  Entry* entries;
  u32 filled, maxRefs, resize;
};
static_assert(sizeof(Entry) == 16 && sizeof(Table) == 0x20, "layout of zCSparseArray");
constexpr u32 Used = 0x80000000u, None = ~0u, Unsure = ~1u;

inline bool plain(const Table* t) { return t->vtable == 0x00831B50 && !t->iterators && t->size > 2 && t->entries; }
inline u32 wanted(const Table* t) { return (std::max)(t->filled * 3, t->minSize); }
inline Entry* allocate(u32 size) { return static_cast<Entry*>(reinterpret_cast<void*(__cdecl*)(u32)>(0x00565F70)(size * sizeof(Entry))); }
inline void release(Entry* entries) { reinterpret_cast<void(__cdecl*)(void*)>(0x00565F80)(entries); }

struct Probe {
  u32 slot, step, size;
  Probe(void* key, u32 n) : size(n) {
    const u32 value = u32(key);
    slot = value % n;
    step = value / n % (n - 1) + 1;
  }
  void next() {
    slot += step;
    if (slot >= size) slot -= size;
  }
};

inline u32 find(const Table* t, void* key) {
  for (Probe p(key, t->size);; p.next()) {
    const Entry& e = t->entries[p.slot];
    if (!(e.refs & ~Used)) return None;
    if (!(e.refs & Used)) return Unsure;  // a deleted entry: the engine may move things around
    if (e.key == key) return p.slot;
  }
}

inline u32 vacancy(const Table* t, void* key) {
  Probe p(key, t->size);
  while (t->entries[p.slot].refs & Used) p.next();
  return p.slot;
}

inline void touch(Table* t, Entry& e) {
  if (!(e.refs & ~Used) && ++t->filled * 3 + 6 > t->size * 2) t->resize = 1;
  if ((e.refs & ~Used) > t->maxRefs) {
    t->resize = 1;
    t->maxRefs += t->maxRefs >> 1;
  }
  ++e.refs;
}

inline u32 insert(Table* t, void* key);

inline void grow(Table* t, u32 atLeast) {
  const auto prime = reinterpret_cast<u32(__cdecl*)(u32)>(0x005BFD90);
  const u32 before = t->size;
  Entry* old = t->entries;
  t->size = prime((std::max)(atLeast, t->filled + 10));
  if (t->size == before) t->size = prime(before + 1);
  t->filled = t->resize = 0;
  t->entries = allocate(t->size);
  for (u32 i = 0; i < t->size; ++i) t->entries[i].refs = 0;
  for (u32 i = before; i--;)
    if (old[i].refs & Used) {
      const u32 slot = insert(t, old[i].key);  // may rebuild the table once more: entries only after it
      Entry& e = t->entries[slot];
      e.object = old[i].object;
      e.index = old[i].index;
    }
  release(old);
}

inline u32 insert(Table* t, void* key) {
  const u32 slot = find(t, key);
  if (slot < t->size) return slot;
  if (t->resize) grow(t, wanted(t));
  Probe p(key, t->size);
  for (; t->entries[p.slot].refs & Used; p.next()) touch(t, t->entries[p.slot]);
  Entry& e = t->entries[p.slot];
  touch(t, e);
  e.refs |= Used;
  e.key = key;
  return p.slot;
}

// The header after zCSparseArrayBase::Clear.
inline void emptied(Table* t) {
  t->filled = 0;
  if (t->size > 12 && t->size > t->minSize) t->resize = 1;
}

// Everything the engine can read; the freshly inserted entry has no data yet.
inline bool equal(const Table* a, const Table* b, u32 fresh) {
  if (a->size != b->size || a->filled != b->filled || a->maxRefs != b->maxRefs || a->resize != b->resize) return false;
  for (u32 i = 0; i < a->size; ++i) {
    const Entry &x = a->entries[i], &y = b->entries[i];
    if (x.refs != y.refs || (x.refs & Used && (x.key != y.key || (i != fresh && (x.object != y.object || x.index != y.index))))) return false;
  }
  return true;
}
}
