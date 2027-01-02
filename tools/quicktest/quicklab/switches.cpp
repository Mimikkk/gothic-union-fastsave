// Turns the plugin off and on while the game runs, so that the engine alone can write the same moment. Like "opts 0" and "opts 1" of
// SelfTest.cpp: the switches in the memory of the plugin. quicktest reads their places from zFastSaveLoad.map.
#include "lab.hpp"
#include <sstream>
#include <vector>

namespace lab {
int currentMode = 1;

namespace {
struct Options {
  const char* const* keys = nullptr;
  int* mode = nullptr;
  bool* on = nullptr;
  std::vector<int> own;  // as Gothic.ini has them
  bool is(size_t option, const char* key) const { return !std::strcmp(keys[option], key); }
};

// Null when the places do not fit the plugin that is loaded.
Options* options() {
  static Options all;
  static const bool known = [] {
    char text[100]{};
    unsigned keys = 0, letters = 0, mode = 0, on = 0;
    GetEnvironmentVariableA("QUICKLAB_OPTIONS", text, sizeof(text));
    if (!plugin() || sscanf_s(text, "%x,%x,%x,%x", &keys, &letters, &mode, &on) != 4) return false;
    auto* const base = reinterpret_cast<char*>(plugin());
    all.keys = reinterpret_cast<const char* const*>(base + keys), all.mode = reinterpret_cast<int*>(base + mode), all.on = reinterpret_cast<bool*>(base + on);
    if (std::strcmp(all.keys[0], "KeepResources")) return false;
    all.own.assign(all.mode, all.mode + std::strlen(base + letters));
    return true;
  }();
  return known ? &all : nullptr;
}
using Mode = void(__cdecl*)(int, unsigned);
// Null as well when Gothic.ini has it off, because a call would switch it on.
Mode quickload() {
  if (const Options* const all = options())
    for (size_t i = 0; i < all->own.size(); ++i)
      if (all->is(i, "FastKeepWorld") && !all->own[i]) return nullptr;
  return reinterpret_cast<Mode>(GetProcAddress(plugin(), "QuickloadMode"));
}
}

// 0: the engine alone. 1: the plugin as Gothic.ini has it. 2: the plugin compares each of its results with the engine's.
// 5: every Quickload fails half way. leaveOut: shortcuts of the Quickload that stay with the engine.
bool mode(int wanted, unsigned leaveOut) {
  currentMode = wanted;
  if (!plugin()) return true;  // the engine is alone anyway
  Options* const all = options();
  if (!all || (wanted > 2 && !quickload())) return false;
  for (size_t i = 0; i < all->own.size(); ++i) {
    // FastHeap looks for a mark behind each block, and the older blocks have none. FastKeepObjects makes every lamp twice, and GD3D11 bakes both.
    const bool stays = all->is(i, "FastHeap") || all->is(i, "FastKeepObjects");
    all->mode[i] = !wanted ? 0 : wanted == 2 && all->own[i] == 1 && !stays ? 3 : all->own[i];
    all->on[i] = all->mode[i] != 0;
  }
  if (quickload()) quickload()(wanted, leaveOut);
  return true;
}

std::string option(const std::string& rest) {
  std::istringstream in(rest);
  std::string key;
  int value = 0;
  in >> key >> value;
  Options* const all = options();
  if (!all) return "ERR the switches of the plugin are not where its .map says";
  for (size_t i = 0; i < all->own.size(); ++i)
    if (key == all->keys[i]) return all->own[i] = all->mode[i] = value, all->on[i] = value != 0, "OK";
  return "ERR no such option";
}

std::string switches(const std::string& rest) {
  std::istringstream in(rest);
  int wanted = 0;
  unsigned leaveOut = 0;
  in >> wanted >> leaveOut;
  return mode(wanted, leaveOut) ? "OK" : "ERR the switches of the plugin are not where its .map says, or it has no Quickload of its own";
}
}
