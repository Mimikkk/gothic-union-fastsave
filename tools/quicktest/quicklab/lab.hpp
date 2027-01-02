// quicklab.dll goes into a test copy of the game, never to players. What its files share.
#pragma once
#include <string>
#include <windows.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>

namespace lab {
using Word = unsigned;
template <class T = Word> T& at(void* p, unsigned offset) { return *reinterpret_cast<T*>(static_cast<char*>(p) + offset); }
template <class R = void, class... A> R call(Word address, void* self, A... args) {
  return reinterpret_cast<R(__thiscall*)(void*, A...)>(address)(self, args...);
}

extern std::string results;                                                // folder for dumps
inline HMODULE plugin() { return GetModuleHandleA("zFastSaveLoad.dll"); }  // null in a game without it
bool clone();                                                              // this is the copy of the process that SaveWhilePlaying writes a save with
double now();                                                              // ms, the clock of .NET's Stopwatch
extern volatile unsigned drawn;                                            // frames of the game since it started
std::string text(const char* format, ...);
void note(const std::string& line);  // System\quicklab.log

// window.cpp, before the game's own code runs
void hideWindows();  // on the player's desktop: off the screen, without the focus and the mouse
void ownLock();      // the player can start another Gothic next to this one
void mute();
void leaveClipboard();
void patch(void* where, const void* bytes, size_t count);  // code of the game or of Windows
void catchCrashes();                                       // crash.cpp
extern bool probing;                                       // a look at memory that may be gone is no crash

void takeKeyboard();                           // keys.cpp
std::string press(const std::string& chords);  // scan codes held together, "1d+c8 3f"

void hookSaves();                               // saves.cpp
std::string option(const std::string& rest);    // "KeepPreviousSave 0" for one of them
std::string switches(const std::string& rest);  // switches.cpp: "0 0" for the engine alone, "1 0" for the plugin as it is set up
bool mode(int wanted, unsigned leaveOut = 0);
extern int currentMode;
std::string saveOrder(const std::string& name, const std::string& rest);
std::string failDisk(const std::string& how, long long after);  // disk.cpp
std::string refuseThreads(bool on);
std::string killClone(int after);
std::string mess(int count, bool die);  // chaos.cpp
std::string chaos(int seed);
std::string knockOut();
std::string clubs();
std::string flames();
std::string wake();
std::string lamps(bool burn, bool use);
std::string scene(const std::string& name, int number);  // scenes.cpp
std::string checkLists();                                // lists.cpp
std::string strays();
void rememberHero();  // living.cpp, before a load
int oldHeroes();
std::string nameHero();

template <class T, class Test> T* closest(Gothic_II_Addon::zCListSort<Gothic_II_Addon::zCVob>* list, const Gothic_II_Addon::zVEC3& to, Test wanted) {
  T* best = nullptr;
  float away = 1e30f;
  for (auto* n = list->next; n; n = n->next)
    if (T* o = Gothic_II_Addon::zDYNAMIC_CAST<T>(n->data); o && wanted(o))
      if (const float d = (o->GetPositionWorld() - to).LengthApprox(); d < away) best = o, away = d;
  return best;
}
}
