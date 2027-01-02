// What the parts of the fast Quickload share. quickload.cpp keeps the world; every other file here saves work around that.
#pragma once
#include <cstring>
#include <string>
#include <windows.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>

namespace quickload {
using Word = unsigned;
template <class T = Word> T& at(void* p, unsigned offset) { return *reinterpret_cast<T*>(static_cast<char*>(p) + offset); }
template <class R = void, class... A> R virt(void* o, unsigned slot, A... args) {
  return reinterpret_cast<R(__thiscall*)(void*, A...)>(at(at<void*>(o, 0), slot))(o, args...);
}

// True from the start of a load until its end while it keeps the living world. Turns false when the engine has to load after all,
// so ask again at every hook and be ready to do the engine's work for real then.
bool fast();
bool brief();                  // fast(), and over before anybody could look at a loading screen
bool otherScripts();           // they have not as many dialogs as the savegame of this load, so the engine reads those and the variables: half a second
std::string savegameFolder();  // of the load that runs
std::string content(const std::string& path);  // of a file, empty when it cannot be read
bool checks();                                 // mode 2: do the engine's work as well, compare, write every difference to the log
double now();                                  // ms
void log(const char* format, ...);             // zFastSaveLoad.log; "WRONG" at the start of a line fails the test

// ---- What the rest of the plugin does for this part, see KeepWorld.cpp
bool chosen(bool save);                      // FastKeepWorld = 2 leaves every second load and save to the other way
void waitForSaves();                         // also for one that a clone of the game writes
void variablesRead();                        // the script variables are those of the savegame now
const unsigned char* beneath(Word address);  // the first 5 bytes of a function, as if this plugin had not hooked it
// FastRoutines, FastListRemove and FastVarReset remember what is in the lists of the world. While a list is cut short they have to be off.
struct ListsCutShort {
  ListsCutShort();
  ~ListsCutShort();
  ListsCutShort(const ListsCutShort&) = delete;
};

// Code changes. call() puts a call at the site and returns what was called there before, null when it was no plain call.
void write(Word address, const void* bytes, unsigned count);
void* call(Word site, const void* to);
inline bool same(Word address, const void* bytes, unsigned count) { return !std::memcmp(reinterpret_cast<void*>(address), bytes, count); }

// FNV-1a over a whole function: false when anybody changed something inside it.
inline bool untouched(Word address, unsigned size, unsigned hash) {
  unsigned h = 2166136261u;
  for (unsigned i = 0; i < size; ++i) h = (h ^ reinterpret_cast<const unsigned char*>(address)[i]) * 16777619u;
  return h == hash;
}

// One shortcut. Any function may be null.
struct Part {
  const char* name;
  bool (*hook)();      // once; false leaves the engine alone and the part is off
  void (*saved)();     // the savegame is written and the snapshot fits: remember what a load needs
  void (*begin)();     // fast() just became true, nothing of the load ran yet
  void (*restored)();  // the world is as it was saved; scripts, routines and EnterWorld are still to come
  void (*end)();       // the load is over, fast() is still true; never called when the engine had to load after all
  void (*forget)();    // the snapshot is gone, also in the middle of a load that failed
};
extern const Part fires, ways, globals, talks, view;
bool flamesStay();        // fires.cpp: what burns goes on burning during a load that keeps the world
extern unsigned skipped;  // bit N switches off the Nth part of the list in quickload.cpp, for comparisons
}
