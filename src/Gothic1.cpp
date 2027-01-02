// zFastSaveLoad - work that only Gothic I does. In the build for Gothic II this file is empty.
//
//  FastAniInit      oCAniCtrl_Human::InitAllAnis   builds about 600 names of animations for every NPC
//  FastWorldLists   oCWorld::InsertInLists         searches all objects of the world before it adds one
//
// Same rules as in Optimizations.cpp: identical results, one switch each, mode 3 compares with the original.

#include <Windows.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include <vector>
#include <unordered_map>
#include <map>
#include <cstring>
#include <cstdint>
#include "Common.h"
#include "Diag.h"

HOOKSPACE(zFastSaveLoad_Gothic1, GetGameVersion() == OUR_ENGINE && ZFSL_Active());

namespace GOTHIC_ENGINE {
#if ENGINE_G1

#define HOOK(addr, fn) (Diag::NoteHook(addr), Union::CreateHook(reinterpret_cast<void*>(addr), fn, Union::HookType::Hook_Detours))
#define AT(T, p, off) (*(T*)((char*)(p) + (off)))

static bool Active(OptId o) { return g_optOn[o] && InSession() && IsMainThread(); }

// =====================================================================================================
// FastAniInit - oCAniCtrl_Human::InitAllAnis (0x0061D5B0)
// It only reads the model and writes numbers and addresses of animations into the controller, so the result is the same for all
// NPCs with the same models. What it writes is remembered, but only after it was the same three times. Then it is still
// checked at every 32nd NPC, and a difference switches it off for this model.
//   controller: +68 model; model: +58 prototypes, +60 their number
// =====================================================================================================
static const size_t kControllerSize = 0x11F8;
struct AniMemo {
  enum { LEARNING, TRUSTED, OFF } state = LEARNING;
  int good = 0, calls = 0;
  std::vector<uint8_t> written, after;
  // the written parts, for a fast copy
  std::vector<std::pair<uint16_t, uint16_t>> parts;
  void FindParts() {
    parts.clear();
    for (size_t i = 0; i < written.size();) {
      if (!written[i]) {
        i++;
        continue;
      }
      size_t end = i;
      while (end < written.size() && written[end]) end++;
      parts.push_back({ (uint16_t)i, (uint16_t)(end - i) });
      i = end;
    }
  }
};
struct ListHash {
  size_t operator()(const std::vector<void*>& v) const {
    size_t h = 0;
    for (void* p : v) h = h * 1000003u ^ (size_t)p;
    return h;
  }
};
static std::unordered_map<std::vector<void*>, AniMemo, ListHash> g_memos;

void Gothic1_ForgetModel() {
  if (IsMainThread()) g_memos.clear();
}

void __fastcall InitAllAnis_h(void*, void*);
auto Hook_InitAllAnis = HOOK(0x0061D5B0, &InitAllAnis_h);
void __fastcall InitAllAnis_h(void* self, void* edx) {
  void* model = AT(void*, self, 0x68);
  if (!Active(OPT_AniInit) || !model) {
    Hook_InitAllAnis(self, edx);
    return;
  }
  void** models = AT(void**, model, 0x58);
  const int count = AT(int, model, 0x60);
  if (count <= 0 || count > 64 || !models) {
    Hook_InitAllAnis(self, edx);
    return;
  }
  AniMemo& m = g_memos[std::vector<void*>(models, models + count)];
  m.calls++;
  const bool check = g_optMode[OPT_AniInit] == 3;
  if (m.state == AniMemo::TRUSTED && !check && m.calls % 32) {
    for (auto& p : m.parts) memcpy((char*)self + p.first, m.after.data() + p.first, p.second);
    S.aniHit++;
    return;
  }
  if (m.state == AniMemo::OFF) {
    Hook_InitAllAnis(self, edx);
    return;
  }

  const std::vector<uint8_t> before((uint8_t*)self, (uint8_t*)self + kControllerSize);
  Hook_InitAllAnis(self, edx);
  const uint8_t* now = (const uint8_t*)self;
  S.aniCheck++;
  if (m.written.empty()) {
    m.written.assign(kControllerSize, 0);
    for (size_t i = 0; i < kControllerSize; i++) m.written[i] = before[i] != now[i];
    m.after.assign(now, now + kControllerSize);
    return;
  }
  bool grew = false;
  for (size_t i = 0; i < kControllerSize; i++) {
    if ((m.written[i] ? m.after[i] : before[i]) == now[i]) continue;
    // the same value, but it was there before the first time
    if (!m.written[i] && now[i] == m.after[i]) {
      m.written[i] = 1;
      grew = true;
      continue;
    }
    if (S.aniMemoBad++ < 20)
      Diag::Log("%sFastAniInit: another result at +%X, switched off for this model", m.state == AniMemo::TRUSTED ? "!!! " : "", (unsigned)i);
    m.state = AniMemo::OFF;
    return;
  }
  if (grew) {
    m.good = 0;
    m.state = AniMemo::LEARNING;
    return;
  }
  if (m.state == AniMemo::LEARNING && ++m.good >= 3) {
    m.state = AniMemo::TRUSTED;
    m.FindParts();
  }
}

// =====================================================================================================
// FastWorldLists - oCWorld::InsertInLists (0x006D7670, __fastcall: ecx = world, edx = object)
// The original looks through the lists of all objects, NPCs and items, to see whether the object is in them already, and then
// walks the list again to its place. The lists are sorted by the addresses of the objects: the comparisons subtract them. Here
// the nodes of each list are noted once in a load, in the same order, which answers both questions.
//   world: +6268 all objects, +626C NPCs, +6270 items; list: { compare, data, first node }, node: +04 object, +08 next
// =====================================================================================================
static const unsigned kLists[3] = { 0x6268, 0x626C, 0x6270 };
static void* const kClasses[3] = { (void*)0x008DC418, (void*)0x008DB408, (void*)0x008DAA80 };
static const unsigned kCompare[3] = { 0x006D5EB0, 0x006D5EC0, 0x006D5EE0 };
typedef void(__thiscall* InsertFn)(void* list, void* object);
static const InsertFn kInsert[3] = { (InsertFn)0x006D8260, (InsertFn)0x006D82F0, (InsertFn)0x006D8140 };
struct Members {
  void* list = nullptr;
  bool sorted = false;
  std::map<void*, char*> nodes;
};
static Members g_members[3];

static void ForgetLists() {
  for (Members& m : g_members) {
    m.list = nullptr;
    m.nodes.clear();
  }
}

static bool Is(void* object, void* cls) {
  void* d = ((void*(__thiscall*)(void*))(*(void***)object)[0])(object);
  for (; d; d = AT(void*, d, 0x3C))
    if (d == cls) return true;
  return false;
}
static bool InList(void* list, void* object) {
  for (void* n = AT(void*, list, 8); n; n = AT(void*, n, 8))
    if (AT(void*, n, 4) == object) return true;
  return false;
}
static Members& MembersOf(int i, void* list) {
  Members& m = g_members[i];
  if (m.list == list) return m;
  m.list = list;
  m.nodes.clear();
  m.sorted = AT(unsigned, list, 0) == kCompare[i];
  void* before = nullptr;
  for (char* n = AT(char*, list, 8); n; n = AT(char*, n, 8)) {
    void* o = AT(void*, n, 4);
    if (o <= before) m.sorted = false;
    before = o;
    m.nodes[o] = n;
  }
  return m;
}
// true = it was added
static bool Add(int i, void* world, void* object) {
  char* list = AT(char*, world, kLists[i]);
  Members& m = MembersOf(i, list);
  const bool noted = m.nodes.count(object) != 0, check = g_optMode[OPT_WorldLists] == 3;
  if (noted || check) {
    if (InList(list, object)) {
      if (!noted && S.listBad++ < 20) Diag::Log("!!! FastWorldLists: %p is in list %d, but was not noted", object, i);
      return false;
    }
  }
  S.listSkip++;
  AT(int, object, 4)++;
  auto next = m.nodes.upper_bound(object);
  char* before = next == m.nodes.begin() ? list : std::prev(next)->second;
  char* node = m.sorted && !check ? (char*)((void*(__thiscall*)(void*))0x0054F170)((void*)0x0087365C) : nullptr;
  if (node) {
    AT(void*, node, 4) = object;
    AT(char*, node, 8) = AT(char*, before, 8);
    AT(char*, before, 8) = node;
  } else {
    kInsert[i](list, object);
    for (node = AT(char*, list, 8); node && AT(void*, node, 4) != object;) node = AT(char*, node, 8);
    if (!node) {
      m.list = nullptr;
      return true;
    }
    if (m.sorted && AT(char*, before, 8) != node && S.listBad++ < 20) Diag::Log("!!! FastWorldLists: %p has another place in list %d", object, i);
  }
  m.nodes[object] = node;
  return true;
}

void __fastcall InsertInLists1_h(void*, void*);
auto Hook_InsertInLists1 = HOOK(0x006D7670, &InsertInLists1_h);
void __fastcall InsertInLists1_h(void* world, void* object) {
  if (!Active(OPT_WorldLists) || SessionKind() == K_SAVE) {
    if (IsMainThread()) ForgetLists();
    Hook_InsertInLists1(world, object);
    return;
  }
  if (!object || !Is(object, kClasses[0])) return;
  ListNotes_Add(world, object);
  Add(0, world, object);
  if (Is(object, kClasses[1]) && Add(1, world, object)) return;
  if (Is(object, kClasses[2])) Add(2, world, object);
}

void __fastcall RemoveFromLists1_h(void*, void*);
auto Hook_RemoveFromLists1 = HOOK(0x006D7750, &RemoveFromLists1_h);
void __fastcall RemoveFromLists1_h(void* world, void* object) {
  Hook_RemoveFromLists1(world, object);
  if (IsMainThread())
    for (Members& m : g_members) m.nodes.erase(object);
}
// the lists are emptied at once
void __fastcall DisposeVobs1_h(void*, void*);
auto Hook_DisposeVobs1 = HOOK(0x006D7990, &DisposeVobs1_h);
void __fastcall DisposeVobs1_h(void* world, void* edx) {
  ForgetLists();
  Hook_DisposeVobs1(world, edx);
  ForgetLists();
}

// =====================================================================================================
void Gothic1_SessionBegin() { ForgetLists(); }
void Gothic1_SessionEnd() { ForgetLists(); }
void Gothic1_WriteStats(FILE* f) {
  int trusted = 0;
  for (auto& m : g_memos) trusted += m.second.state == AniMemo::TRUSTED;
  fprintf(f, "     animation tables: copied=%ld made=%ld (%d models) differences=%ld  searches in world lists left out: %ld\n", S.aniHit, S.aniCheck, trusted,
          S.aniMemoBad, S.listSkip);
}

#else
void Gothic1_SessionBegin() {}
void Gothic1_SessionEnd() {}
void Gothic1_ForgetModel() {}
void Gothic1_WriteStats(FILE*) {}
#endif
}  // namespace GOTHIC_ENGINE
