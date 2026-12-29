// Every key comes from quicktest.exe, the real devices stay with the player.
#define DIRECTINPUT_VERSION 0x0700   // the engine passes the shorter event records
#include "lab.hpp"
#include <dinput.h>
#include <sstream>

namespace lab {
namespace {
using Take = HRESULT(WINAPI*)(IDirectInputDevice7A*);
using State = HRESULT(WINAPI*)(IDirectInputDevice7A*, DWORD, LPVOID);
using Data = HRESULT(WINAPI*)(IDirectInputDevice7A*, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
Take acquire, unacquire;
State state;
Data data;
volatile BYTE keys[256];
BYTE sent[256];

IDirectInputDevice7A* keyboard() { return *reinterpret_cast<IDirectInputDevice7A**>(0x008D1D64); }
IDirectInputDevice7A* mouse() { return *reinterpret_cast<IDirectInputDevice7A**>(0x008D1D70); }
bool ours(IDirectInputDevice7A* d) { return d == keyboard() || d == mouse(); }

HRESULT WINAPI noAcquire(IDirectInputDevice7A* d) { return ours(d) ? DI_OK : acquire(d); }
HRESULT WINAPI noUnacquire(IDirectInputDevice7A* d) { return ours(d) ? DI_OK : unacquire(d); }
HRESULT WINAPI ownState(IDirectInputDevice7A* d, DWORD size, LPVOID out) {
  if (!ours(d)) return state(d, size, out);
  if (!out) return DIERR_INVALIDPARAM;
  std::memset(out, 0, size);
  if (d == keyboard() && size == 256)
    for (int i = 0; i < 256; ++i) static_cast<BYTE*>(out)[i] = keys[i];
  return DI_OK;
}
HRESULT WINAPI ownData(IDirectInputDevice7A* d, DWORD size, LPDIDEVICEOBJECTDATA out, LPDWORD number, DWORD flags) {
  if (!ours(d)) return data(d, size, out, number, flags);
  if (!number) return DIERR_INVALIDPARAM;
  const DWORD room = *number;
  *number = 0;
  if (d == mouse()) return DI_OK;
  if (out && size != sizeof(DIDEVICEOBJECTDATA)) return DIERR_INVALIDPARAM;
  for (int i = 0; i < 256; ++i) {
    const BYTE down = keys[i];
    if (down == sent[i]) continue;
    if (out) {
      if (*number == room) break;
      auto& e = out[(*number)++];
      e = {};
      e.dwOfs = i;
      e.dwData = down;
      e.dwTimeStamp = GetTickCount();
    }
    if (!(flags & DIGDD_PEEK)) sent[i] = down;
  }
  return DI_OK;
}
template <class F> void replace(void** table, int index, F to, F& old) {
  DWORD protection;
  VirtualProtect(table + index, sizeof(void*), PAGE_READWRITE, &protection);
  old = reinterpret_cast<F>(table[index]);
  table[index] = reinterpret_cast<void*>(to);
  VirtualProtect(table + index, sizeof(void*), protection, &protection);
}
// The engine hands Quicksave, Quickload and Esc on only while the active window is its own, which a hidden one never is.
HWND WINAPI active() { return *reinterpret_cast<HWND*>(0x008D1D8C); }
}

void takeKeyboard() {
  HWND(WINAPI* old)();
  replace(reinterpret_cast<void**>(0x0082E430), 0, &active, old);   // GetActiveWindow in the imports of the game
  if (!keyboard()) return;
  void** table = *reinterpret_cast<void***>(keyboard());
  replace(table, 7, &noAcquire, acquire);
  replace(table, 8, &noUnacquire, unacquire);
  replace(table, 9, &ownState, state);
  replace(table, 10, &ownData, data);
  unacquire(keyboard());
  if (mouse()) unacquire(mouse());
}

volatile unsigned drawn;
// On a busy computer a frame can take longer than a key is held, and then the game sees nothing of it.
void stay(int ms) {
  const unsigned from = drawn;
  Sleep(ms);
  for (int i = 0; i < 100 && drawn - from < 3; ++i) Sleep(50);
}

std::string press(const std::string& chords) {
  std::istringstream all(chords);
  for (std::string chord; all >> chord;) {
    const size_t slash = chord.find('/');
    std::istringstream codes(chord.substr(0, slash));
    std::string down;
    for (std::string code; std::getline(codes, code, '+');) {
      down += char(std::strtol(code.c_str(), nullptr, 16));
      keys[BYTE(down.back())] = 0x80;
    }
    stay(slash == std::string::npos ? 120 : std::atoi(chord.c_str() + slash + 1));
    for (char code : down) keys[BYTE(code)] = 0;
    stay(60);
  }
  return "OK";
}
}
