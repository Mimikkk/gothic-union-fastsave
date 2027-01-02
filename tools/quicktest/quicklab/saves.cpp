// Saving and loading by order, and the state of the game the moment one of them is over.
#include "lab.hpp"
#include "state.hpp"
#include <memory>
#include <sstream>

using namespace Gothic_II_Addon;

namespace lab {
namespace {
constexpr Word ReadSavegame = 0x0042A040, WriteSavegame = 0x0042A2D0;  // CGameManager
using Slot = void(__fastcall*)(CGameManager*, int, int);
Slot readSavegame, writeSavegame;
int loads, saves, lastLoad = -1, lastSave = -1;

// For the next load or save, by any key or order.
std::string dumpLoad, dumpSave;
int againMode, againSlot = -1;  // save right after the load, before its first frame
int twins[2] = { -1, -1 };      // the engine writes the same moment to these slots first
void patch(unsigned char* code, const void* what, size_t size) {
  DWORD old;
  VirtualProtect(code, size, PAGE_EXECUTE_READWRITE, &old);
  std::memcpy(code, what, size);
  VirtualProtect(code, size, old, &old);
  FlushInstructionCache(GetCurrentProcess(), code, size);
}
// Every save draws a frame. While one of these exists nobody lives on in it, so that all savegames show the same moment.
struct Still {
  unsigned char* const code[2] = { reinterpret_cast<unsigned char*>(0x00602C60),
                                   reinterpret_cast<unsigned char*>(0x00780D80) };  // zCVob::DoFrameActivity, oCWorldTimer::Timer
  const unsigned char first[2] = { *code[0], *code[1] }, nothing = 0xC3;
  Still() {
    for (auto* at : code) patch(at, &nothing, 1);
    zCEventManager::disableEventManagers = 1;
    ogame->GetSpawnManager()->insertTime = 0;  // nobody wakes up
  }
  ~Still() {
    for (int i = 0; i < 2; ++i) patch(code[i], &first[i], 1);
    zCEventManager::disableEventManagers = 0;
  }
};

void dump(std::string& name) {
  if (!name.empty()) state::write(results + name + ".txt");
  name.clear();
}
void __fastcall readAndDump(CGameManager* manager, int edx, int slot) {
  rememberHero();
  readSavegame(manager, edx, slot);
  if (!manager->savegameManager->GetSavegame(slot)->DoesSavegameExist()) return;  // the engine loads nothing and says nothing
  dump(dumpLoad);
  if (againSlot >= 0) {
    const int to = againSlot;
    againSlot = -1;
    mode(againMode);
    const Still still;
    writeSavegame(manager, edx, to);
  }
  lastLoad = slot;
  ++loads;
}
void __fastcall writeAndDump(CGameManager* manager, int edx, int slot) {
  const auto still = twins[0] >= 0 ? std::make_unique<Still>() : nullptr;
  if (still) {
    const int before = currentMode;
    mode(0);
    for (int& twin : twins) writeSavegame(manager, edx, twin), twin = -1;
    mode(before);
  }
  writeSavegame(manager, edx, slot);
  dump(dumpSave);
  lastSave = slot;
  ++saves;
}
// The console and scripts save without CGameManager: no SAVEINFO.SAV, no picture. First the engine to two slots, then the plugin.
void console(const int (&slots)[3]) {
  const Still still;
  const int before = currentMode;
  for (int i = 0; i < 3; ++i) {
    if (i != 1) mode(i ? before : 0);
    call<void, int, int>(0x006C5250, ogame, slots[i], 1);  // oCGame::WriteSavegame
  }
}
// Detours follows the jump that another plugin left here, and sometimes fails on where it leads. So take that jump over.
template <class F> F watch(Word function, F handler) {
  auto* code = reinterpret_cast<unsigned char*>(function);
  if (*code != 0xE9) return Union::CreateHook(code, handler, Union::HookType::Hook_Detours);
  int away;
  std::memcpy(&away, code + 1, 4);
  auto* before = code + 5 + away;
  away = reinterpret_cast<unsigned char*>(handler) - (code + 5);
  patch(code + 1, &away, 4);
  return reinterpret_cast<F>(before);
}
// oCNpc::DropUnconscious loses the hero's vobList with a reference to everybody in it, without any plugin as well.
// They stay in memory for good, which looks like a leak of the load that follows. So it finds the list empty.
using Down = void(__fastcall*)(oCNpc*, int, float, oCNpc*);
Down beatDown;
void __fastcall emptyAndDown(oCNpc* npc, int edx, float azimuth, oCNpc* by) {
  if (npc == player) npc->ClearVobList();
  beatDown(npc, edx, azimuth, by);
}
}

void hookSaves() {
  readSavegame = watch(ReadSavegame, &readAndDump);
  writeSavegame = watch(WriteSavegame, &writeAndDump);
  beatDown = watch(0x00735EB0, &emptyAndDown);
}

std::string saveOrder(const std::string& name, const std::string& rest) {
  std::istringstream in(rest);
  std::string file;
  int a = 0, b = 0, c = 0;
  if (name == "counts") return text("loads=%d loaded=%d saves=%d saved=%d", loads, lastLoad, saves, lastSave);
  if (name == "mode") return switches(rest);
  if (name == "save" || name == "load") {
    in >> a;
    const double start = now();
    const int before = loads;
    call<void, int>(name == "save" ? WriteSavegame : ReadSavegame, gameMan, a);
    if (name == "load" && loads == before) return text("ERR slot %d was not loaded", a);
    return text("OK ms=%.0f", now() - start);
  }
  if (name == "console") return in >> a >> b >> c, console({ a, b, c }), "OK";
  if (name == "dump") return in >> file, dump(file), "OK";
  if (name == "dumpsave") return in >> dumpSave, "OK";
  if (name == "dumpload") return in >> dumpLoad, "OK";
  if (name == "twins") return in >> twins[0] >> twins[1], "OK";
  if (name == "saveafterload") return in >> againMode >> againSlot, "OK";
  return "";
}
}
