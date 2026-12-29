// zFastSaveLoad - FastKeepWorld: a save of the map the player is in is loaded without deleting the world.
//
// FastKeepObjects keeps decoration and creates everything else again. Here the whole world stays, with its characters and items, and
// only what differs from the save is put back or created again:
//
//   save   (CGameManager::Write_Savegame) the game thread writes every object as a block of its own, which takes about 0.1 s. A
//          thread makes the file of the world from the blocks while the game goes on. The blocks are the snapshot for the next load
//   load   (CGameManager::Read_Savegame) the engine's own load runs as always, with its scripts, quests, plugins and EnterWorld.
//          Only DisposeVobs and LoadWorld in it are replaced. An older save of the same map is compared with the snapshot first
//
// Everything else goes the other way, as without this option: the first load, another map, a save with trigger scripts, too many
// differences, a save by the console or by scripts, and whatever does not look as expected.
//
// The code is in keepworld\. This file connects it with the rest of the plugin. FastKeepWorld = 3 compares every load with the
// snapshot and lets the engine do its work as well.

#include <Windows.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>
#include <cstdarg>
#include <cstdio>
#include "KeepWorld.h"
#include "Diag.h"
#include "keepworld/common.hpp"
#include "keepworld/quickload.hpp"
#include "keepworld/writing.hpp"

namespace GOTHIC_ENGINE {

static int g_mode = 0;                   // of keepworld\: 0 off, 1 on, 2 on and compared
static bool g_used = false, g_test = false;

// in the main menu and in every frame: the scripts and the other plugins are ready then
void KeepWorld_OnFrame() {
  const int option = g_optMode[OPT_KeepWorld], mode = option == 3 ? 2 : option ? 1 : 0;
  if (g_test || mode == g_mode || !ogame || !ogame->GetGameWorld() || !parser || !parser->symtab.table.GetNum()) return;
  g_mode = mode;
  g_used = true;
  quickload::start(mode);
}

void KeepWorld_Deleted(void* object) { if (g_used) quickload::deleted((zCObject*)object); }
bool KeepWorld_Saves() { return quickload::saves(); }
bool KeepWorld_Writing() { return quickload::writing::busy(); }
void KeepWorld_Wait() { if (g_used && !InClone()) quickload::writing::join(); }
void KeepWorld_EnterClone() { quickload::leave(); }

} // namespace GOTHIC_ENGINE

namespace quickload {
using namespace GOTHIC_ENGINE;

// a save on another thread needs the older one beside it, see PreviousSave.cpp
bool chosen(bool save) { return OptInNextSession(OPT_KeepWorld, save ? K_SAVE : K_LOAD) && (!save || OptInNextSession(OPT_KeepPrevious, K_SAVE)); }
void waitForSaves() { BackgroundSave_Wait(); }
void variablesRead() { ItemScripts_Forget(); }

void log(const char* format, ...) {
  char line[4000];
  va_list args;
  va_start(args, format);
  _vsnprintf(line, sizeof(line) - 1, format, args);
  va_end(args);
  line[sizeof(line) - 1] = 0;
  Diag::Log("%s", line);
}

const unsigned char* beneath(Word address) {
  const unsigned char* now = (const unsigned char*)address, * before = Diag::BeforeHook(address);
  if (*now != 0xE9 || !before) return now;
  HMODULE self = nullptr, owner = nullptr;
  const DWORD flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
  GetModuleHandleExA(flags, (LPCSTR)&beneath, &self);
  GetModuleHandleExA(flags, (LPCSTR)(address + 5 + *(const int*)(now + 1)), &owner);
  return owner == self ? before : now;
}

static int g_cutShort = 0;
static bool g_before[3];
static const OptId kWithLists[3] = { OPT_Routines, OPT_ListRemove, OPT_VarReset };
static void ForgetLists() {
  ListNotes_Clear();
  NpcOpts_SessionBegin();
}
ListsCutShort::ListsCutShort() {
  if (g_cutShort++) return;
  for (int i = 0; i < 3; i++) { g_before[i] = g_optOn[kWithLists[i]]; g_optOn[kWithLists[i]] = false; }
  ForgetLists();
}
ListsCutShort::~ListsCutShort() {
  if (--g_cutShort) return;
  for (int i = 0; i < 3; i++) g_optOn[kWithLists[i]] = g_before[i];
  ForgetLists();
}
}

// For tests: 0 off, 1 on, 2 on and every load compared, 3 on with a profile of every load, 4 only the times of the other way,
// 5 the snapshot always fails. leaveOut: bits of the parts in keepworld\quickload.cpp
extern "C" __declspec(dllexport) void __cdecl QuickloadMode(int mode, unsigned leaveOut) {
  using namespace GOTHIC_ENGINE;
  g_test = g_used = true;
  g_optMode[OPT_KeepWorld] = mode == 2 ? 3 : mode ? 1 : 0;
  quickload::start(mode, leaveOut);
}
