// zFastSaveLoad - Union plugin for Gothic II Addon (2.6 fix), made for The Chronicles of Myrtana: Archolos, and for Gothic I (1.08k_mod).
// This file: settings, load/save sessions, call tree, metrics CSV, KeepResources, sampling profiler control.
// Optimizations.cpp holds the replaced engine functions, Diag.cpp the log and crash reports,
// SelfTest.cpp the scripted in-game test driver.

#include <Windows.h>
#include <Psapi.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include <map>
#include <vector>
#include <string>
#include <algorithm>
#include <unordered_set>
#include <cstdio>
#include "Sampler.h"
#include "Common.h"
#include "PreviousSave.h"
#include "KeepWorld.h"
#include "Diag.h"

#define ZFSL_VERSION "1.9.2-" ENGINE_TAG " (" __DATE__ " " __TIME__ ")"

HOOKSPACE(zFastSaveLoad_Main, GetGameVersion() == OUR_ENGINE && ZFSL_Active());

namespace GOTHIC_ENGINE {

#define HOOK(addr, fn) (Diag::NoteHook(addr), Union::CreateHook(reinterpret_cast<void*>(addr), fn, Union::HookType::Hook_Detours))

// ---------------------------------------------------------------- timing
static double g_freqMs = [] {
  LARGE_INTEGER f;
  QueryPerformanceFrequency(&f);
  return (double)f.QuadPart / 1000.0;
}();
static inline long long Now() {
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return c.QuadPart;
}
static inline double Ms(long long t) { return (double)t / g_freqMs; }

static DWORD g_mainThread = 0;
bool IsMainThread() { return GetCurrentThreadId() == g_mainThread; }

// ---------------------------------------------------------------- switches
bool g_optOn[OPT_COUNT] = {};
const char* const g_optKeys[OPT_COUNT] = {
  "KeepResources",
  "KeepResourcesOnChangeLevel",
  "FastWaypoints",
  "FastFileRead",
  "FastLineRead",
  "FastStringMap",
  "FastFileWrite",
  "FastInfoSort",
  "FastRayCacheList",
  "FastGroundTraces",
  "FastInventoryLoad",
  "FastLightCache",
  "FastProtect",
  "FastLightPolys",
  "FastWaypointLoad",
  "FastRayTree",
  "FastHeap",
  "FastFileExists",
  "FastZoneSort",
  "FastBufferRead",
  "FastVarReset",
  "FastAniSearch",
  "FastWords",
  "FastNpcDelete",
  "FastRoutines",
  "FastBufferWrite",
  "FastLogSave",
  "FastNameCompare",
  "FastMeshLookup",
  "FastSaveCopy",
  "FastFireSave",
  "SaveWhilePlaying",
  "FastLoadCopy",
  "FastMonitorLookup",
  "FastNearestWaypoint",
  "FastSkip",
  "FastClassLookup",
  "FastSymbolLookup",
  "FastListRemove",
  "FastUpper",
  "FastKeepObjects",
  "FastFirstPicture",
  "FastConcat",
  "FastItemScripts",
  "FastScriptHooks",
  "FastAniInit",
  "FastWorldLists",
  "KeepPreviousSave",
#if !ENGINE_G1
  "FastKeepWorld",
#endif
};
const char g_optLetters[OPT_COUNT + 1] = "KCWRLMFIATVDPGNOEXSBZHQYJbgnmcfwlpqkauiovhjrtUs"
                                         "d" ENG("e", "");
// Off by default: KeepResources (about 1 % faster F12, within the noise, for 13,800 held references), KeepResourcesOnChangeLevel
// (no gain, more memory), FastWaypoints (KmLib.dll answers these lookups before us), FastFileWrite (3 writes per save).
static const int g_optDefault[OPT_COUNT] = {
  0, 0, ENG(0, 1), 1, 1, 1, ENG(0, 1), 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1,         1, 1, 1, 1,         0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
#if !ENGINE_G1
  1,
#endif
};
// What the other engine does not have, or does not need. These options do not show up in Gothic.ini.
bool OptSupported(int o) {
  switch (o) {
    case OPT_LightPolys:
    case OPT_RayTree:
    case OPT_FirstPicture:
    case OPT_ScriptHooks:
    case OPT_LogSave:
    case OPT_NpcDelete: return !ENGINE_G1;
    case OPT_AniInit:
    case OPT_WorldLists: return ENGINE_G1;
  }
  return true;
}
int g_optMode[OPT_COUNT] = {};
static int g_profLevel = 0;         // 0 = off, 1 = sampling profiler + per-vob call tree entries
static int g_keepMinFreeMB = 1200;  // KeepResources is skipped when less address space than this is free
static int g_abCounter[5] = {};     // per session kind, so alternating save / load still gives A/B pairs

static std::string OptString() {  // e.g. "K-WRLMFI-TV": letter = on, '-' = off
  std::string s;
  for (int i = 0; i < OPT_COUNT; i++) s += g_optOn[i] ? g_optLetters[i] : '-';
  for (int i = 0; i < OPT_COUNT; i++)
    if (g_optMode[i] == 3) {
      s += "+verify";
      break;
    }
  return s;
}

// ---------------------------------------------------------------- sessions
struct Row {  // one line of metrics.csv
  bool open = false;
  Kind kind = K_NONE;
  int slot = -1;
  std::string world, opts, local;
  double totalMs = 0, mcycles = 0, firstFrameMs = -1, worstFrameMs = 0;
  int frames = 0, slowFrames = 0;
  unsigned privBefore = 0, privAfter = 0;
  AddressSpace::MinTracker freeVA;
  int kept = 0, keepUnused = 0;
  Stats st{};
};
static Kind g_kind = K_NONE;
static Row g_row;
static long long g_sessionStart = 0;
static std::string g_sessionName;
static int g_sessionCount = 0;  // finished sessions
static double g_lastSessionMs = 0;
static ULONG64 g_sessionCycles = 0;  // CPU cycles of the main thread: comparable even while other programs are busy
static ULONG64 Cycles() {
  ULONG64 c = 0;
  QueryThreadCycleTime(GetCurrentThread(), &c);
  return c;
}
bool InSession() { return g_kind != K_NONE; }
Kind SessionKind() { return g_kind; }

static unsigned FreeVAVerifyBelow() { return g_lowMemoryMB > 0 ? 2u * (unsigned)g_lowMemoryMB : 500u; }
static unsigned PrivateMB() {
  PROCESS_MEMORY_COUNTERS_EX m{};
  m.cb = sizeof(m);
  GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof(m));
  return (unsigned)(m.PrivateUsage >> 20);
}

static const char* KindName(Kind k) {
  static const char* n[] = { "-", "LOAD", "SAVE", "LEVEL", "NEW" };
  return n[k];
}

static void FlushRow() {
  if (!g_row.open) return;
  g_row.open = false;
  static const char* header =
      "time,version,kind,slot,world,opts,total_ms,main_mcycles,first_frame_ms,worst_frame_ms,slow_frames,frames,private_mb_before,private_mb_after,min_free_va_mb,"
      "kept,kept_unused,read_served,read_fills,read_badpos,lines_fast,lines_checked,lines_bad,waypoints,map_fast,map_bad,write_buffered,write_failed,dialogs,dialog_order,rays_fast,trace_hits,trace_misses,trace_bad,inv_fast,inv_slow,inv_bad,cache_skipped,cache_bad,protect_skipped,protect_bad,lights_known,lights_new,lights_bad,ways_fast,ways,way_order,trees_fast,trees_bad,heap_served,heap_mb,heap_bad,exists_fast,exists_missing,exists_bad,zone_sorts,zones_bad,buffer_lines,buffer_bad,var_resets,vars_bad,ani_searches,anis_bad,words,words_bad,npcs_asleep,npcs_bad,routines_fast,routines_bad,buffer_writes,buffer_writes_bad,log_fast,log_bad,compare_bad,mesh_fast,mesh_bad,copy_skipped,fires_kept,engine_errors\n";
  const Row& r = g_row;
  const Stats& s = r.st;
  char text[2048];
  _snprintf(
      text, sizeof(text) - 1,
      "%s,%s,%s,%d,%s,%s,%.1f,%.0f,%.1f,%.1f,%d,%d,%u,%u,%u,%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%08X,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%08X,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld\n",
      r.local.c_str(), ZFSL_VERSION, KindName(r.kind), r.slot, r.world.c_str(), r.opts.c_str(), r.totalMs, r.mcycles, r.firstFrameMs, r.worstFrameMs,
      r.slowFrames, r.frames, r.privBefore, r.privAfter, r.freeVA.Value(), r.kept, r.keepUnused, s.readServed, s.readFills, s.readPosBad, s.lineFast,
      s.lineChecked, s.lineBad, s.fastWp, s.mapFast, s.mapBad, s.writeBuffered, s.writeBad, s.infoCount, s.infoHash, s.rayFast, s.traceHit, s.traceMiss,
      s.traceBad, s.invFast, s.invSlow, s.invBad, s.cacheSkipped, s.cacheBad, s.protectSkipped, s.protectBad, s.lightKnown, s.lightNew, s.lightBad, s.wayFast,
      s.wayCount, s.wayHash, s.treeFast, s.treeBad, s.heapServed, s.heapMB, s.heapBad, s.existFast, s.existMiss, s.existBad, s.zoneSorts, s.zoneBad, s.bufLines,
      s.bitBad, s.varResets, s.varBad, s.aniFast, s.aniBad, s.words, s.wordBad, s.npcAsleep, s.npcBad, s.rtnFast, s.rtnBad, s.bitWrites, s.bitWriteBad,
      s.logFast, s.logBad, s.lessBad, s.meshFast, s.meshBad, s.copySkipped, s.firesKept, s.faults);
  text[sizeof(text) - 1] = 0;
  std::string line = text, path = Diag::Dir() + "metrics.csv";
  Diag::Later([line, path] {
    bool fresh = true;
    if (FILE* f = fopen(path.c_str(), "r")) {
      char first[2048] = {};
      fresh = !fgets(first, sizeof(first), f) || strcmp(first, header) != 0;
      fclose(f);
      // other columns: start over
      if (fresh && first[0]) MoveFileExA(path.c_str(), (path + ".old").c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    FILE* f = fopen(path.c_str(), "a");
    if (!f) return;
    if (fresh) fputs(header, f);
    fputs(line.c_str(), f);
    fclose(f);
  });
}

// ---------------------------------------------------------------- call tree (one line per engine step in the log)
struct TreeEvent {
  int depth;
  const char* label;
  std::string arg;
  long long start;
  long long ticks;
  int calls;
};
static std::vector<TreeEvent> g_tree;
static std::vector<int> g_stack;  // indices of open tree events

struct TreeScope {
  int idx = -1;
  long long t0 = 0;
  TreeScope(const char* label, const char* arg = "") {
    if (g_kind == K_NONE || !IsMainThread()) return;
    t0 = Now();
    // recursion: count it in the outermost call only
    for (int i : g_stack)
      if (g_tree[i].label == label && g_tree[i].arg == arg) return;
    // repeated sibling calls: merge into one line with a call counter
    int depth = (int)g_stack.size();
    for (int i = (int)g_tree.size() - 1; i >= 0 && g_tree[i].depth >= depth; i--)
      if (g_tree[i].depth == depth) {
        if (g_tree[i].label == label && g_tree[i].arg == arg) idx = i;
        break;
      }
    if (idx < 0) {
      idx = (int)g_tree.size();
      g_tree.push_back({ depth, label, arg, t0, 0, 0 });
      Diag::Crumb("%*s%s %.60s", depth, "", label, arg);
      Diag::SampleMinFreeVA(g_row.freeVA, FreeVAVerifyBelow());
    }
    g_tree[idx].calls++;
    g_stack.push_back(idx);
  }
  ~TreeScope() {
    if (idx < 0) return;
    g_tree[idx].ticks += Now() - t0;
    g_stack.pop_back();
  }
};

static const char* Z(const zSTRING& s) {
  const char* c = s.ToChar();
  return c ? c : "";
}
struct zStrByVal {
  char raw[sizeof(zSTRING)];
};  // pass-through of a by-value zSTRING (callee destroys it)

static void EnsureConfigured();

static bool SessionBegin(Kind kind, int slot, const char* what) {
  if (g_kind != K_NONE) return false;  // nested: part of the running session
  EnsureConfigured();
  FlushRow();
  bool abOn = (g_abCounter[kind]++ % 2) == 1;
  for (int i = 0; i < OPT_COUNT; i++) g_optOn[i] = OptSupported(i) && (g_optMode[i] == 1 || g_optMode[i] == 3 || (g_optMode[i] == 2 && abOn));
  g_kind = kind;
  g_tree.clear();
  g_stack.clear();
  g_row = Row{};
  g_row.open = true;
  g_row.kind = kind;
  g_row.slot = slot;
  g_row.world = what;
  g_row.opts = OptString();
  g_row.privBefore = PrivateMB();
  Diag::SampleMinFreeVA(g_row.freeVA, FreeVAVerifyBelow());
  g_sessionName =
      std::string(KindName(kind)) + (slot >= 0 ? " slot " + std::to_string(slot) : std::string()) + (*what ? std::string(" ") + what : std::string());
  Opt_SessionBegin();
  Diag::RefreshModules();
  Diag::SetPhase("%s [%s]", g_sessionName.c_str(), g_row.opts.c_str());
  if (g_profLevel) {
    if (Sampler::Active()) Sampler::End("STARTUP");
    Sampler::Begin();
  }
  g_sessionCycles = Cycles();
  g_sessionStart = Now();
  return true;
}

bool OptInNextSession(int o, Kind kind) { return g_optMode[o] == 1 || g_optMode[o] == 3 || (g_optMode[o] == 2 && g_abCounter[kind] % 2 == 1); }

static const double kLoadScreenMs = 600;
static long long g_loadedAt = 0;
static int g_firstFrames = 0;  // that are still in the profile of the time after a load
static int g_loadSign = 0;     // 0 = not asked in this session, 1 = the sign is shown, 2 = the normal loading screen
static void SessionEnd() {
  if (g_loadSign == 1) LoadNotice_Drawn();
  // the loading screen that somebody chose: for a moment also when the load is faster than that
  if (g_loadSign == 2 && !g_loadNotice && g_kind == K_LOAD)
    while (Ms(Now() - g_sessionStart) < kLoadScreenMs) Sleep(5);
  g_loadSign = 0;
  long long total = Now() - g_sessionStart;
  Opt_SessionEnd();  // flushes pending writes, so it belongs to the measured time
  g_lastSessionMs = Ms(Now() - g_sessionStart);
  if (g_kind != K_SAVE) g_loadedAt = Now();
  g_row.mcycles = (double)(Cycles() - g_sessionCycles) / 1e6;
  g_kind = K_NONE;
  g_sessionCount++;
  if (g_profLevel) {
    Sampler::End((g_sessionName + "_" + g_row.opts).c_str());
    // what happens until the first picture gets a profile of its own
    if (g_loadedAt) Sampler::Begin();
  }
  SYSTEMTIME st;
  GetLocalTime(&st);
  char buf[64];
  sprintf(buf, "%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
  g_row.local = buf;
  g_row.totalMs = g_lastSessionMs;
  g_row.privAfter = PrivateMB();
  g_row.st = S;
  Diag::FinishMinFreeVA(g_row.freeVA);
  if (ogame && ogame->GetGameWorld()) g_row.world = Z(((oCWorld*)ogame->GetGameWorld())->worldName);
  if (FILE* f = Diag::OpenLog()) {
    fprintf(f, "\n===== %s  %s  [%s]  TOTAL %.1f ms, %.0f million CPU cycles =====\n", buf, g_sessionName.c_str(), g_row.opts.c_str(), g_lastSessionMs,
            g_row.mcycles);
    for (auto& e : g_tree) {
      fprintf(f, "  %8.1f ms  @%7.1f  %*s%s %s", Ms(e.ticks), Ms(e.start - g_sessionStart), e.depth * 2, "", e.label, e.arg.c_str());
      if (e.calls > 1) fprintf(f, "  (x%d)", e.calls);
      fputc('\n', f);
    }
    fprintf(f, "  -- memory: private %u -> %u MB, lowest free address space %u MB  kept resources: %d, unused after load: %d\n", g_row.privBefore,
            g_row.privAfter, g_row.freeVA.Value(), g_row.kept, g_row.keepUnused);
    Opt_WriteStats(f);
    fclose(f);
  }
  (void)total;
  Diag::SetPhase("in game (last: %s, %.0f ms)", g_sessionName.c_str(), g_lastSessionMs);
}

// ================================================================ KeepResources
// While the old world is disposed, every texture / mesh / model prototype whose refcount drops to 0 is freed -
// and the very same files are then read & decoded again for the new world. We hold one extra reference on all of
// them for the duration of the load, so the engine finds them by name and reuses them. Afterwards our references
// are dropped, so anything the new world does not use is freed normally.
static std::unordered_set<zCObject*> g_keptObjs;
static std::unordered_set<zCModelPrototype*> g_keptProtos;
static bool g_keeping = false;

static bool DerivesFrom(zCClassDef* d, zCClassDef* base) {
  for (int i = 0; d && i < 32; i++, d = d->baseClassDef)
    if (d == base) return true;
  return false;
}

static void KeepResources(OptId opt) {
  if (!g_optOn[opt]) return;
  if (g_keepMinFreeMB > 0) {
    unsigned va = Diag::FreeAddressSpaceMB((unsigned)g_keepMinFreeMB);
    if (va < (unsigned)g_keepMinFreeMB) {
      // 32-bit process: holding the old world's resources while the new one loads must not exhaust the address space
      Diag::Log("KeepResources skipped: only %u MB of address space free (limit %d)", va, g_keepMinFreeMB);
      g_optOn[opt] = false;
      g_row.opts = OptString();
      return;
    }
  }
  TreeScope s("zFastSaveLoad::KeepResources");
  g_keptObjs.clear();
  g_keptProtos.clear();
  zCClassDef* targets[] = {
    (zCClassDef*)ENG(0x0099B2F8, 0x008CF110),  // zCTexture
    (zCClassDef*)ENG(0x00982B48, 0x008C5B48),  // zCProgMeshProto (+ zCMeshSoftSkin)
    (zCClassDef*)ENG(0x008D8B38, 0x00873CD8),  // zCModelMeshLib
    (zCClassDef*)ENG(0x0099ADC0, 0x008CEBD0),  // zCSoundFX
  };
  auto* list = zCClassDef::classDefList;
  for (zCClassDef* base : targets)
    for (int i = 0; list && i < list->numInArray; i++) {
      zCClassDef* d = list->array[i];
      if (!DerivesFrom(d, base)) continue;
      for (int j = 0; j < d->objectList.numInArray; j++) {
        zCObject* o = d->objectList.parray[j];
        if (!o || o->refCtr <= 0 || !g_keptObjs.insert(o).second) continue;
        o->refCtr++;
      }
    }
  int guard = 0;
  for (zCModelPrototype* p = zCModelPrototype::s_modelRoot; p && guard < 100000; p = p->next, guard++) {
    if (p->refCtr <= 0) continue;
    p->refCtr++;
    g_keptProtos.insert(p);
  }
  g_row.kept = (int)(g_keptObjs.size() + g_keptProtos.size());
  g_keeping = true;
}

static void ReleaseResources() {
  if (!g_keeping) return;
  TreeScope s("zFastSaveLoad::ReleaseResources");
  // g_keeping stays true while releasing: a release may cascade and delete other kept objects,
  // the delete hooks then remove them from the sets before we touch them.
  int freed = 0;
  std::vector<zCObject*> objs(g_keptObjs.begin(), g_keptObjs.end());
  for (zCObject* o : objs) {
    if (!g_keptObjs.erase(o)) continue;
    if (o->refCtr <= 1) freed++;
    o->Release();
  }
  std::vector<zCModelPrototype*> protos(g_keptProtos.begin(), g_keptProtos.end());
  for (zCModelPrototype* p : protos) {
    if (!g_keptProtos.erase(p)) continue;
    if (p->refCtr <= 1) freed++;
    p->Release();
  }
  g_keeping = false;
  g_keptObjs.clear();
  g_keptProtos.clear();
  g_row.keepUnused = freed;
}

// Safety net: if the engine destroys an object without going through Release, forget it.
void __cdecl ObjectDeleted_h(zCObject*, zCClassDef*);
auto Hook_ObjectDeleted = HOOK(ENG(0x005AAFD0, 0x0058B4A0), &ObjectDeleted_h);
void __cdecl ObjectDeleted_h(zCObject* o, zCClassDef* d) {
  if (g_keeping) g_keptObjs.erase(o);
  Keep_Forget(o, d);
  KeepWorld_Deleted(o);
  Hook_ObjectDeleted(o, d);
}

void __fastcall ProtoDtor_h(zCModelPrototype*, void*);
auto Hook_ProtoDtor = HOOK(ENG(0x00588A10, 0x0056E240), &ProtoDtor_h);
void __fastcall ProtoDtor_h(zCModelPrototype* p, void* edx) {
  if (g_keeping) g_keptProtos.erase(p);
  LoopOpts_ForgetModel(p);
  Gothic1_ForgetModel();
  Hook_ProtoDtor(p, edx);
}

// ================================================================ session roots
void __fastcall WriteSavegame_h(oCGame*, void*, int, int);
auto Hook_WriteSavegame = HOOK(ENG(0x006C5250, 0x0063AD80), &WriteSavegame_h);
struct SaveJob {
  oCGame* game;
  int slot, globals;
};

// Without SaveWhilePlaying nothing moves until the save is complete: what somebody does after it is surely not in it
bool SaveStandsStill() { return !g_optMode[OPT_BackSave]; }

// runs in the cloned process
static void WriteInClone(void* arg) {
  const SaveJob& j = *(const SaveJob*)arg;
  g_mainThread = GetCurrentThreadId();
  Heap_EnterClone();
  KeepWorld_EnterClone();
  g_sessionCycles = Cycles();
  g_profLevel = 0;
  g_sessionName += " (in the background)";
  // no progress bar: +17C of the game, +C4 of the world
  *(void**)((char*)j.game + ENG(0x17C, 0x170)) = nullptr;
  *(void**)((char*)j.game->GetGameWorld() + ENG(0xC4, 0xB0)) = nullptr;
  {
    TreeScope s("oCGame::WriteSavegame");
    Hook_WriteSavegame(j.game, nullptr, j.slot, j.globals);
  }
  SessionEnd();
}

void __fastcall CopyFromCurrent_h(void*, void*, int);
static bool SaveInBackground(oCGame* self, int slot, int globals) {
  if (!g_optOn[OPT_BackSave] || !globals || !self->GetGameWorld() || KeepWorld_Saves()) return false;
  // what the original does first, with the same condition
  if (slot >= *(int*)ENG(0x0082F2C8, 0x007D1220) && slot <= *(int*)ENG(0x0082F2D0, 0x007D1224)) CopyFromCurrent_h(*(void**)((char*)self + 0x78), nullptr, slot);
  SaveJob job{ self, slot, globals };
  TreeScope s("zFastSaveLoad::CloneProcess");
  return BackgroundSave_Start(slot, &WriteInClone, &job);
}
static void SaveAgain(int slot) {
  int mode = g_optMode[OPT_BackSave];
  g_optMode[OPT_BackSave] = 0;
  PreviousSave_TakeGameFiles(slot);
  if (ogame) WriteSavegame_h(ogame, nullptr, slot, 1);
  PreviousSave_PutGameFiles();
  g_optMode[OPT_BackSave] = mode;
}

void __fastcall WriteSavegame_h(oCGame* self, void* edx, int slot, int globals) {
  BackgroundSave_Wait();
  // The engine marks its own camera only while it draws. A save before the first picture after a load would hold the camera as well, and in
  // Gothic I a load of that save crashes in zCAICamera::AI_Normal: the second camera has nothing to look at
  if (self->camVob) self->camVob->dontWriteIntoArchive = TRUE;
  bool root = SessionBegin(K_SAVE, slot, "");
  if (!root || !SaveInBackground(self, slot, globals)) {
    {
      TreeScope s("oCGame::WriteSavegame");
      Hook_WriteSavegame(self, edx, slot, globals);
    }
    PreviousSave_Written(globals != 0);
    if (root && !InClone()) {
      SaveNotice_Begin();
      if (!PreviousSave_Pending() && !KeepWorld_Writing()) SaveNotice_Done();
    }
  }
  if (root) SessionEnd();
}

// CGameManager::Write_Savegame draws a frame for the picture of the save
void __fastcall MenuSave_h(void*, void*, int);
auto Hook_MenuSave = HOOK(ENG(0x0042A2D0, 0x00428790), &MenuSave_h);
void __fastcall MenuSave_h(void* self, void* edx, int slot) {
  SaveNotice_Hide();
  PreviousSave_FromManager(true);
  const long long began = Now();
  Hook_MenuSave(self, edx, slot);
  PreviousSave_FromManager(false);
  if (SaveStandsStill()) {
    BackgroundSave_Wait();
    const bool open = BackgroundSave_Running() || PreviousSave_Pending() || KeepWorld_Writing();
    Diag::Log(open ? "!!! after %.0f ms save slot %d is still not complete" : "the game stood still for %.0f ms, and save slot %d is complete",
              Ms(Now() - began), slot);
  }
}

void __fastcall LoadSavegame_h(oCGame*, void*, int, int);
auto Hook_LoadSavegame = HOOK(ENG(0x006C67D0, 0x0063C2A0), &LoadSavegame_h);
void __fastcall LoadSavegame_h(oCGame* self, void* edx, int slot, int globals) {
  BackgroundSave_Wait();
  bool root = SessionBegin(K_LOAD, slot, "");
  SaveNotice_Hide();
  if (root) KeepResources(OPT_Keep);
  {
    TreeScope s("oCGame::LoadSavegame");
    Hook_LoadSavegame(self, edx, slot, globals);
  }
  if (root) {
    ReleaseResources();
    SessionEnd();
  }
}

void __fastcall LoadGame_h(oCGame*, void*, int, const zSTRING&);
auto Hook_LoadGame = HOOK(ENG(0x006C65A0, 0x0063C070), &LoadGame_h);
void __fastcall LoadGame_h(oCGame* self, void* edx, int slot, const zSTRING& lvl) {
  BackgroundSave_Wait();
  bool root = SessionBegin(K_NEW, -1, Z(lvl));
  {
    TreeScope s("oCGame::LoadGame");
    Hook_LoadGame(self, edx, slot, lvl);
  }
  if (root) SessionEnd();
}

void __fastcall ChangeLevel_h(oCGame*, void*, const zSTRING&, const zSTRING&);
auto Hook_ChangeLevel = HOOK(ENG(0x006C7290, 0x0063CD60), &ChangeLevel_h);
void __fastcall ChangeLevel_h(oCGame* self, void* edx, const zSTRING& lvl, const zSTRING& wp) {
  BackgroundSave_Wait();
  bool root = SessionBegin(K_LEVEL, -1, Z(lvl));
  SaveNotice_Hide();
  if (root) KeepResources(OPT_KeepLevel);
  {
    TreeScope s("oCGame::ChangeLevel", Z(lvl));
    Hook_ChangeLevel(self, edx, lvl, wp);
  }
  if (root) {
    ReleaseResources();
    SessionEnd();
  }
}

// ================================================================ tree functions
#define TREE_V0(addr, NAME, label)                  \
  void __fastcall NAME##_h(void*, void*);           \
  auto Hook_##NAME = HOOK(addr, &NAME##_h);         \
  void __fastcall NAME##_h(void* self, void* edx) { \
    TreeScope s(label);                             \
    Hook_##NAME(self, edx);                         \
  }
#define TREE_V1(addr, NAME, label, T1)                    \
  void __fastcall NAME##_h(void*, void*, T1);             \
  auto Hook_##NAME = HOOK(addr, &NAME##_h);               \
  void __fastcall NAME##_h(void* self, void* edx, T1 a) { \
    TreeScope s(label);                                   \
    Hook_##NAME(self, edx, a);                            \
  }
#define TREE_I1(addr, NAME, label, T1)                   \
  int __fastcall NAME##_h(void*, void*, T1);             \
  auto Hook_##NAME = HOOK(addr, &NAME##_h);              \
  int __fastcall NAME##_h(void* self, void* edx, T1 a) { \
    TreeScope s(label);                                  \
    return Hook_##NAME(self, edx, a);                    \
  }

TREE_V1(ENG(0x006C5120, 0x0063AC50), PreSave, "oCGame::PreSaveGameProcessing", int)
TREE_V0(ENG(0x006C51C0, 0x0063ACF0), PostSave, "oCGame::PostSaveGameProcessing")
TREE_V0(ENG(0x006C5ED0, 0x0063B9E0), ClearGameState, "oCGame::ClearGameState")
TREE_V0(ENG(0x006C61D0, 0x0063BD00), InitNpcAttitudes, "oCGame::InitNpcAttitudes")
TREE_V0(ENG(0x006C62D0, 0x0063BE00), CacheVisualsIn, "oCGame::CacheVisualsIn")
TREE_V0(ENG(0x006C6530, 0x0063C000), CacheVisualsOut, "oCGame::CacheVisualsOut")
TREE_V0(ENG(0x006C9A50, 0x0063EFD0), CompileWorld, "oCGame::CompileWorld")
TREE_V0(ENG(0x006C02F0, 0x00636170), WorldInit, "oCGame::WorldInit")
TREE_V0(ENG(0x006C0D00, 0x00636BF0), NpcInit, "oCGame::NpcInit")
void __fastcall OpenSavescreen_h(void*, void*, bool);
auto Hook_OpenSavescreen = HOOK(ENG(0x006C2250, 0x00638080), &OpenSavescreen_h);
void __fastcall OpenSavescreen_h(void* self, void* edx, bool a) {
  if (InClone() || g_kind == K_SAVE) return;
  TreeScope s("oCGame::OpenSavescreen");
  Hook_OpenSavescreen(self, edx, a);
}
void __fastcall CloseSavescreen_h(void*, void*);
auto Hook_CloseSavescreen = HOOK(ENG(0x006C2630, 0x00638460), &CloseSavescreen_h);
void __fastcall CloseSavescreen_h(void* self, void* edx) {
  if (InClone() || g_kind == K_SAVE) return;
  TreeScope s("oCGame::CloseSavescreen");
  Hook_CloseSavescreen(self, edx);
}
void __fastcall CloseLoadscreen_h(void*, void*);
auto Hook_CloseLoadscreen = HOOK(ENG(0x006C2BD0, 0x00638A30), &CloseLoadscreen_h);
void __fastcall CloseLoadscreen_h(void* self, void* edx) {
  if (g_loadSign == 1 && InSession()) return;
  TreeScope s("oCGame::CloseLoadscreen");
  Hook_CloseLoadscreen(self, edx);
}
static int g_disposingWorld = 0;
#define TREE_WORLD(addr, NAME, label)                                               \
  void __fastcall NAME##_h(void*, void*);                                           \
  auto Hook_##NAME = HOOK(addr, &NAME##_h);                                         \
  void __fastcall NAME##_h(void* self, void* edx) {                                 \
    TreeScope s(label);                                                             \
    if (IsMainThread() && ogame && ogame->GetGameWorld() == self) Keep_WorldGone(); \
    g_disposingWorld++;                                                             \
    Hook_##NAME(self, edx);                                                         \
    g_disposingWorld--;                                                             \
  }
TREE_WORLD(ENG(0x00623D30, 0x005F5800), zDisposeWorld, "zCWorld::DisposeWorld")
TREE_WORLD(ENG(0x00623C80, 0x005F5790), zDisposeStaticWorld, "zCWorld::DisposeStaticWorld")
TREE_WORLD(ENG(0x00780D50, 0x006D7B10), oDisposeWorld, "oCWorld::DisposeWorld")
void __fastcall oDisposeVobs_h(void*, void*);
auto Hook_oDisposeVobs = HOOK(ENG(0x00780BD0, 0x006D7990), &oDisposeVobs_h);
void __fastcall oDisposeVobs_h(void* self, void* edx) {
  TreeScope s("oCWorld::DisposeVobs");
  if (!g_disposingWorld) Keep_Collect(self);
  Hook_oDisposeVobs(self, edx);
}
TREE_V1(ENG(0x006269D0, 0x005F8300), zWorldUnarchive, "zCWorld::Unarchive", void*)
TREE_V1(ENG(0x007B2200, 0x00708530), WayNetUnarchive, "zCWayNet::Unarchive", void*)
void __fastcall CopyFromCurrent_h(void*, void*, int);
auto Hook_CopyFromCurrent = HOOK(ENG(0x004394C0, 0x00435F70), &CopyFromCurrent_h);
void __fastcall CopyFromCurrent_h(void* self, void* edx, int slot) {
  // the game did this before it cloned itself
  if (InClone()) return;
  TreeScope s("oCSavegameManager::CopyFromCurrent");
  PreviousSave_Protect(slot);
  if (g_kind == K_SAVE) SaveOpts_CopyBegin();
  Hook_CopyFromCurrent(self, edx, slot);
  SaveOpts_CopyEnd();
  PreviousSave_Copied();
}
void __fastcall CopyToCurrent_h(void*, void*, int);
auto Hook_CopyToCurrent = HOOK(ENG(0x00439310, 0x00435DC0), &CopyToCurrent_h);
void __fastcall CopyToCurrent_h(void* self, void* edx, int slot) {
  TreeScope s("oCSavegameManager::CopyToCurrent");
  LoadCopy_Begin();
  Hook_CopyToCurrent(self, edx, slot);
  LoadCopy_End();
}
// A load and a new game empty the folder current before anything else. If the clone has failed, the save needs the other maps in it
void __fastcall ClearCurrent_h(void*, void*);
auto Hook_ClearCurrent = HOOK(ENG(0x00439670, 0x00436120), &ClearCurrent_h);
void __fastcall ClearCurrent_h(void* self, void* edx) {
  BackgroundSave_Wait();
  TreeScope s("oCSavegameManager::ClearCurrent");
  Hook_ClearCurrent(self, edx);
}
TREE_V1(ENG(0x004370F0, 0x00434100), UpdateThumbPic, "oCSavegameInfo::UpdateThumbPic", void*)
TREE_V0(ENG(0x00663640, 0x0072E810), LogArchive, "oCLogManager::Archive")
TREE_I1(ENG(0x00796C40, 0x006ED5C0), SaveGlobalVars, "zCParser::SaveGlobalVars", void*)
// the scripts of the world look at their hooks: they have to find them as they left them
void __fastcall ScriptInit_h(void*, void*);
auto Hook_ScriptInit = HOOK(ENG(0x006C1F60, 0x00637E50), &ScriptInit_h);
void __fastcall ScriptInit_h(void* self, void* edx) {
  ScriptHooks_Off();
  TreeScope s("oCGame::CallScriptInit");
  Hook_ScriptInit(self, edx);
}
void __fastcall ScriptStartup_h(void*, void*);
auto Hook_ScriptStartup = HOOK(ENG(0x006C1C70, 0x00637C10), &ScriptStartup_h);
void __fastcall ScriptStartup_h(void* self, void* edx) {
  ScriptHooks_Off();
  TreeScope s("oCGame::CallScriptStartup");
  Hook_ScriptStartup(self, edx);
}
int __fastcall LoadGlobalVars_h(void*, void*, void*);
auto Hook_LoadGlobalVars = HOOK(ENG(0x00797170, 0x006ED8C0), &LoadGlobalVars_h);
int __fastcall LoadGlobalVars_h(void* self, void* edx, void* file) {
  TreeScope s("zCParser::LoadGlobalVars");
  const int result = Hook_LoadGlobalVars(self, edx, file);
  ItemScripts_Forget();
  return result;
}
TREE_V1(ENG(0x00703240, 0x00665330), InfoUnarchiveT, "oCInfoManager::Unarchive (dialog list)", void*)

void* __fastcall InfoCtorT_h(void*, void*, void*);
auto Hook_InfoCtorT = HOOK(ENG(0x007023F0, 0x00664520), &InfoCtorT_h);
void* __fastcall InfoCtorT_h(void* self, void* edx, void* p) {
  TreeScope s("oCInfoManager constructor (dialog list)");
  return Hook_InfoCtorT(self, edx, p);
}

void __fastcall SetAndWrite_h(void*, void*, int, void*);
auto Hook_SetAndWrite = HOOK(ENG(0x004390E0, 0x00435B90), &SetAndWrite_h);
void __fastcall SetAndWrite_h(void* self, void* edx, int slot, void* info) {
  TreeScope s("oCSavegameManager::SetAndWriteSavegame");
  Hook_SetAndWrite(self, edx, slot, info);
}

void __fastcall OpenLoadscreen_h(void*, void*, bool, zStrByVal);
auto Hook_OpenLoadscreen = HOOK(ENG(0x006C2690, 0x006384C0), &OpenLoadscreen_h);
void __fastcall OpenLoadscreen_h(void* self, void* edx, bool b, zStrByVal s) {
  if (!g_loadSign && InSession()) g_loadSign = LoadNotice_Begin() ? 1 : 2;
  if (g_loadSign == 1 && InSession()) {
    // the called function owns its argument
    ((void(__thiscall*)(void*))ENG(0x00401160, 0x00401260))(&s);
    return;
  }
  TreeScope sc("oCGame::OpenLoadscreen");
  Hook_OpenLoadscreen(self, edx, b, s);
}

void __fastcall oSaveWorld_h(void*, void*, const zSTRING&, int, int, int);
auto Hook_oSaveWorld = HOOK(ENG(0x006C4EF0, 0x0063AA20), &oSaveWorld_h);
void __fastcall oSaveWorld_h(void* self, void* edx, const zSTRING& n, int m, int a, int b) {
  TreeScope s("oCGame::SaveWorld", Z(n));
  Hook_oSaveWorld(self, edx, n, m, a, b);
}

int __fastcall zSaveWorld_h(void*, void*, const zSTRING&, int, int, int);
auto Hook_zSaveWorld = HOOK(ENG(0x00627BB0, 0x005F9330), &zSaveWorld_h);
int __fastcall zSaveWorld_h(void* self, void* edx, const zSTRING& n, int m, int a, int b) {
  TreeScope s("zCWorld::SaveWorld", Z(n));
  return Hook_zSaveWorld(self, edx, n, m, a, b);
}

int __fastcall oLoadWorld_h(void*, void*, const zSTRING&, int);
auto Hook_oLoadWorld = HOOK(ENG(0x006C4EA0, 0x0063A9D0), &oLoadWorld_h);
int __fastcall oLoadWorld_h(void* self, void* edx, const zSTRING& n, int m) {
  TreeScope s("oCGame::LoadWorld", Z(n));
  return Hook_oLoadWorld(self, edx, n, m);
}

int __fastcall zLoadWorld_h(void*, void*, const zSTRING&, int);
auto Hook_zLoadWorld = HOOK(ENG(0x006270D0, 0x005F8A00), &zLoadWorld_h);
int __fastcall zLoadWorld_h(void* self, void* edx, const zSTRING& n, int m) {
  LoadCopy_Join();
  TreeScope s("zCWorld::LoadWorld", Z(n));
  int r = Hook_zLoadWorld(self, edx, n, m);
  if (g_optMode[OPT_KeepObjects] != 3) Keep_Purge();
  return r;
}

int __fastcall LoadBspTree_h(void*, void*, void*, int);
auto Hook_LoadBspTree = HOOK(ENG(0x006262A0, 0x005F7C40), &LoadBspTree_h);
int __fastcall LoadBspTree_h(void* self, void* edx, void* file, int a) {
  TreeScope s("zCWorld::LoadBspTree");
  return Hook_LoadBspTree(self, edx, file, a);
}

void __fastcall LoadWorldStartup_h(void*, void*, const zSTRING&);
auto Hook_LoadWorldStartup = HOOK(ENG(0x006C9C10, 0x0063F190), &LoadWorldStartup_h);
void __fastcall LoadWorldStartup_h(void* self, void* edx, const zSTRING& n) {
  TreeScope s("oCGame::LoadWorldStartup", Z(n));
  Hook_LoadWorldStartup(self, edx, n);
}

void __fastcall LoadWorldStat_h(void*, void*, zStrByVal);
auto Hook_LoadWorldStat = HOOK(ENG(0x006CA010, 0x0063F590), &LoadWorldStat_h);
void __fastcall LoadWorldStat_h(void* self, void* edx, zStrByVal n) {
  TreeScope s("oCGame::LoadWorldStat", Z(*(const zSTRING*)&n));
  Hook_LoadWorldStat(self, edx, n);
}

void __fastcall LoadWorldDyn_h(void*, void*, const zSTRING&);
auto Hook_LoadWorldDyn = HOOK(ENG(0x006CA280, 0x0063F800), &LoadWorldDyn_h);
void __fastcall LoadWorldDyn_h(void* self, void* edx, const zSTRING& n) {
  TreeScope s("oCGame::LoadWorldDyn", Z(n));
  Hook_LoadWorldDyn(self, edx, n);
}

void __fastcall InitWorldSavegame_h(void*, void*, int&, zSTRING&);
auto Hook_InitWorldSavegame = HOOK(ENG(0x006C9530, 0x0063E910), &InitWorldSavegame_h);
void __fastcall InitWorldSavegame_h(void* self, void* edx, int& a, zSTRING& n) {
  TreeScope s("oCGame::InitWorldSavegame");
  Hook_InitWorldSavegame(self, edx, a, n);
}

void __fastcall EnterWorld_h(void*, void*, void*, int, const zSTRING&);
auto Hook_EnterWorld = HOOK(ENG(0x006C96F0, 0x0063EAD0), &EnterWorld_h);
void __fastcall EnterWorld_h(void* self, void* edx, void* npc, int a, const zSTRING& n) {
  TreeScope s("oCGame::EnterWorld");
  Hook_EnterWorld(self, edx, npc, a, n);
}

// ================================================================ engine error messages (faults and fatals only)
int __fastcall Report_h(void*, void*, int, int, const zSTRING&, signed char, unsigned, int, char*, char*);
auto Hook_Report = HOOK(ENG(0x0044C8D0, 0x00448250), &Report_h);
int __fastcall Report_h(void* self, void* edx, int type, int id, const zSTRING& text, signed char level, unsigned flag, int line, char* file, char* func) {
  if (type >= zERR_TYPE_FAULT) {
    static volatile LONG logged = 0;
    const char* t = Z(text);
    if (IsMainThread()) S.faults++;
    Diag::Crumb("engine %s: %.90s", type == zERR_TYPE_FATAL ? "FATAL" : "error", t);
    LONG n = InterlockedIncrement(&logged);
    if (type == zERR_TYPE_FATAL || n <= 40)
      Diag::Log("engine %s: %.400s%s", type == zERR_TYPE_FATAL ? "FATAL error" : "error", t, n == 40 ? "  (further engine errors are only counted)" : "");
  }
  return Hook_Report(self, edx, type, id, text, level, flag, line, file, func);
}

// ================================================================ frames
void __fastcall Render_h(void*, void*);
auto Hook_Render = HOOK(ENG(0x006C86A0, 0x0063DBE0), &Render_h);
// After every load the game calculates the world for half a second (2.5 seconds without the patch of Archolos) and shows nothing:
// oCGame::Render counts the time of its frames until it is over. FastFirstPicture keeps the first steps, in which NPCs near the
// player are put into the world, and leaves out the waiting.
//   game: +144 still waiting, +148 time so far in ms (float)
static const int kWarmUpSteps = 1;
static bool WarmUp(void* self, void* edx) {
  if (ENGINE_G1) return false;
  int& waiting = *(int*)((char*)self + 0x144);
  if (!waiting || !g_optOn[OPT_FirstPicture]) return false;
  for (int i = 0; i < kWarmUpSteps && waiting; i++) Hook_Render(self, edx);
  if (waiting) {
    *(float*)((char*)self + 0x148) = 10000.0f;
    Hook_Render(self, edx);
  }
  return true;
}

void __fastcall Render_h(void* self, void* edx) {
  EnsureConfigured();
  Diag::LateInit();
  KeepWorld_OnFrame();
  if (SelfTest_Active()) SelfTest_OnFrame();
  Fixes_OnFrame();
  Stutter_OnFrame(g_sessionCount);
  SoundCache_OnFrame();
  SaveNotice_OnFrame();
  DeathLoad_OnFrame();
  BackgroundSave_OnFrame();
  if (!g_row.open || g_kind != K_NONE) {
    Hook_Render(self, edx);
    return;
  }
  WarmUp(self, edx);
  if (g_loadedAt && !WorldIsWarmingUp(self)) {
    Diag::Log("first picture %.0f ms after the end of the load, %.0f ms after its beginning", Ms(Now() - g_loadedAt), Ms(Now() - g_loadedAt) + g_lastSessionMs);
    g_loadedAt = 0;
    Heap_SessionEnd();
    if (Sampler::Active()) {
      Sampler::End("AFTER_LOAD");
      Sampler::Begin();
      g_firstFrames = 5;
    }
  }
  // frames after a load: the first one contains the engine's fixed precache wait, later ones show lazy loading
  int before = g_sessionCount;
  long long t0 = Now();
  Hook_Render(self, edx);
  double ms = Ms(Now() - t0);
  if (g_sessionCount != before) ms -= g_lastSessionMs;  // another plugin loaded or saved inside this frame
  if (g_sessionCount == before) LoadNotice_OnFrame();
  if (g_firstFrames && !--g_firstFrames && Sampler::Active()) Sampler::End("FIRST_FRAMES");
  if (!g_row.open) return;
  if (g_row.firstFrameMs < 0) {
    g_row.firstFrameMs = ms;
    return;
  }
  if (ms > g_row.worstFrameMs) g_row.worstFrameMs = ms;
  if (ms > 50.0) g_row.slowFrames++;
  if (++g_row.frames >= 120) FlushRow();
}

static void ReadSettings();
int __fastcall MenuRun_h(void*, void*);
auto Hook_MenuRun = HOOK(ENG(0x004DB9A0, 0x004CEC30), &MenuRun_h);
int __fastcall MenuRun_h(void* self, void* edx) {
  static bool first = true;
  EnsureConfigured();
  Diag::LateInit();
  if (first) {
    first = false;
    if (Sampler::Active() && !InSession()) Sampler::End("STARTUP");
    Diag::Log("main menu reached");
    Diag::SetPhase("main menu");
  }
  // the menu of zFastSaveLoad.d asks for the language of the game. Union itself only knows the one of Windows
  for (const char* name : { "ZFASTSAVELOAD:POLISH", "ZMIMIKKK:MIMIKKKPOLISH" })
    if (zCPar_Symbol* polish = zCMenu::menuParser ? zCMenu::menuParser->GetSymbol(zSTRING(name)) : nullptr) polish->SetValue(SaveNotice_Polish() ? 1 : 0, 0);
  KeepWorld_OnFrame();
  if (SelfTest_Active() && SelfTest_AtMenu()) return 0;  // the caller ignores the result
  const int result = Hook_MenuRun(self, edx);
  if (!SelfTest_Active()) ReadSettings();  // the menu of Union may have changed them
  return result;
}

// ================================================================ settings
// They live in Gothic.ini, section [ZFASTSAVELOAD], and in the menu of Union (menu\menu.toml has its texts). A key that is not there has its default.
// The engine keeps all of them in memory, because the menu shows 0 for a missing one, but only what differs from the default is written.
static std::map<std::string, int> g_defaults;  // in capital letters
static int Setting(const char* key, int def) {
  std::string name = key;
  for (char& c : name) c = (char)toupper((unsigned char)c);
  g_defaults[name] = def;
  return zoptions->ReadInt(zSTRING("ZFASTSAVELOAD"), key, def);
}

static void ReadSettings() {
  if (!zoptions) return;
  g_profLevel = Setting("Profiler", 0);
  g_keepMinFreeMB = Setting("KeepResourcesMinFreeMB", 1200);
  g_lowMemoryMB = Setting("LowMemoryWarningMB", 250);
  g_stutterMs = Setting("StutterLogMs", 0);
  g_saveNotice = Setting("SaveNotice", 1) != 0;
  g_deathLoad = Setting("DeathLoad", 1) != 0;
  g_worldCacheFile = Setting("WorldCacheFile", 1) != 0;
  g_loadNotice = Setting("LoadNotice", 1) != 0;
  g_soundCacheMB = Setting("SoundCacheMB", 100);
  g_soundCacheMs = Setting("SoundCacheMs", 600000);
  g_fixSkyCrash = Setting("FixSkyCrash", 1) != 0;
  g_fixScriptReads = Setting("FixScriptReads", 1) != 0;
  for (int i = 0; i < OPT_COUNT; i++) g_optMode[i] = OptSupported(i) ? Setting(g_optKeys[i], g_optDefault[i]) : 0;
}
void SelfTest_ReadSettings() { ReadSettings(); }

// true also for the keys that only older versions know. They wrote all keys into the file, so BackgroundSave=1 there was nobody's choice
static bool IsDefault(zCOptionEntry* entry) {
  std::string name = entry->varName.ToChar(), value = entry->varValue.ToChar();
  for (char& c : name) c = (char)toupper((unsigned char)c);
  if (name == "BACKGROUNDSAVE" || name == "FASTLISTHINTS" || name == "FASTSKIPREMOVE") return true;
  const auto known = g_defaults.find(name);
  return known != g_defaults.end() && value == std::to_string(known->second);
}
int __fastcall SaveOptions_h(zCOption*, void*, zSTRING);
auto Hook_SaveOptions = HOOK(ENG(0x004616C0, 0x0045C1E0), &SaveOptions_h);
int __fastcall SaveOptions_h(zCOption* self, void* edx, zSTRING file) {
  auto& sections = self->sectionList;
  zCOptionSection* ours = nullptr;
  int place = 0;
  if (self == zoptions && !g_defaults.empty())
    for (int i = 0; i < sections.numInArray; i++)
      if (!_stricmp(sections.parray[i]->secName.ToChar(), "ZFASTSAVELOAD")) ours = sections.parray[place = i];
  if (!ours) return Hook_SaveOptions(self, edx, file);
  // aside for the time of writing
  auto& list = ours->entryList;
  const std::vector<zCOptionEntry*> all(list.parray, list.parray + list.numInArray);
  list.numInArray = 0;
  for (zCOptionEntry* entry : all)
    if (!IsDefault(entry)) list.parray[list.numInArray++] = entry;
  const bool empty = !list.numInArray;
  if (empty) {
    for (int i = place + 1; i < sections.numInArray; i++) sections.parray[i - 1] = sections.parray[i];
    sections.numInArray--;
  }
  const int result = Hook_SaveOptions(self, edx, file);
  if (empty) {
    for (int i = sections.numInArray++; i > place; i--) sections.parray[i] = sections.parray[i - 1];
    sections.parray[place] = ours;
  }
  std::copy(all.begin(), all.end(), list.parray);
  list.numInArray = (int)all.size();
  return result;
}

static void EnsureConfigured() {
  static bool configured = false;
  if (configured || !zoptions) return;
  configured = true;
  if (!SelfTest_Active()) {  // a test script sets its own switches
    ReadSettings();
    for (int i = 0; i < OPT_COUNT; i++) g_optOn[i] = g_optMode[i] != 0;
  }
  Diag::Log("settings: %s, profiler %d, KeepResources needs %d MB free address space (%u MB free now)", OptString().c_str(), g_profLevel, g_keepMinFreeMB,
            Diag::QueryAddressSpace().freeMB);
}

static void ReportExtra(Diag::PutFn put) {
  put("options:");
  for (int i = 0; i < OPT_COUNT; i++) put(" %s=%d%s", g_optKeys[i], g_optMode[i], g_optOn[i] ? "" : "(off)");
  put("\r\nsession: %s, resources held: %s\r\n", g_kind == K_NONE ? "none" : KindName(g_kind), g_keeping ? "yes" : "no");
  put("counters: reads %ld, fills %ld, lines %ld, waypoints %ld, map %ld, writes %ld, dialogs %ld\r\n", S.readServed, S.readFills, S.lineFast, S.fastWp,
      S.mapFast, S.writeBuffered, S.infoCount);
}

static void Attach() {
  g_mainThread = GetCurrentThreadId();
  char exe[MAX_PATH];
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  std::string dir = exe;
  dir = dir.substr(0, dir.find_last_of("\\/") + 1);
  std::string ini = dir + "Gothic.ini";
  Diag::Init(dir + "zFastSaveLoad\\", ZFSL_VERSION);
  Diag::SetReportExtra(&ReportExtra);
  Fixes_Init();
  BackgroundSave_SetFallback(&SaveAgain);
  Diag::SetBeforeExit([] {
    BackgroundSave_Wait();
    Stutter_LogTotals();
  });
  // zoptions does not exist yet: read the ini directly, so read-ahead already works while the game starts
  g_profLevel = GetPrivateProfileIntA("ZFASTSAVELOAD", "Profiler", 0, ini.c_str());
  for (int i = 0; i < OPT_COUNT; i++) {
    g_optMode[i] = OptSupported(i) ? GetPrivateProfileIntA("ZFASTSAVELOAD", g_optKeys[i], g_optDefault[i], ini.c_str()) : 0;
    g_optOn[i] = g_optMode[i] != 0;
  }
  SelfTest_Init();
  if (g_profLevel) {
    Sampler::Init((dir + "zFastSaveLoad\\prof").c_str());
    Sampler::BeginAsync();
  }
}

void SelfTest_SetProfiler(int level) {
  g_profLevel = level;
  if (level) Sampler::Init((Diag::Dir() + "prof").c_str());
}
int Sessions() { return g_sessionCount; }
void FinishRow() { FlushRow(); }

}  // namespace GOTHIC_ENGINE

BOOL WINAPI DllMain(HMODULE, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    if (GetGameVersion() != OUR_ENGINE) return FALSE;
    if (!ZFSL_Active()) return TRUE;  // a zFastSaveLoad_dev.dll is installed next to us: stay inactive
    GOTHIC_ENGINE::Attach();
  }
  return TRUE;
}
