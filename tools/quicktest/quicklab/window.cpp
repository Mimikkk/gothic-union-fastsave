// Before the game's first line: nobody sees or hears the test copy, and it stands in nobody's way.
#include "lab.hpp"
#include <audiopolicy.h>
#include <mmdeviceapi.h>

namespace lab {
void patch(void* where, const void* bytes, size_t count) {
  DWORD old;
  if (!where || !VirtualProtect(where, count, PAGE_EXECUTE_READWRITE, &old)) return;
  std::memcpy(where, bytes, count);
  VirtualProtect(where, count, old, &old);
  FlushInstructionCache(GetCurrentProcess(), where, count);
}
namespace {
void answer(const char* function, unsigned char value, unsigned char arguments) {  // mov eax, value; ret
  const unsigned char code[] = { 0xB8, value, 0, 0, 0, 0xC2, static_cast<unsigned char>(4 * arguments), 0 };
  patch(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("user32.dll"), function)), code, sizeof(code));
}

LRESULT CALLBACK refuse(int code, WPARAM w, LPARAM l) {
  if (code == HCBT_ACTIVATE || code == HCBT_SETFOCUS) return 1;
  if (code == HCBT_CREATEWND)
    if (auto* create = reinterpret_cast<CBT_CREATEWNDA*>(l)->lpcs; !create->hwndParent) create->x = -8000;
  return CallNextHookEx(nullptr, code, w, l);
}
BOOL CALLBACK away(HWND w, LPARAM) {
  RECT r;
  if (IsWindowVisible(w) && GetWindowRect(w, &r) && r.right > -100)
    SetWindowPos(w, HWND_BOTTOM, -8000, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
  return TRUE;
}
DWORD WINAPI keepAway(void* thread) {
  for (;; Sleep(5)) EnumThreadWindows(DWORD(reinterpret_cast<ULONG_PTR>(thread)), away, 0);
}

HANDLE WINAPI createMapping(HANDLE file, LPSECURITY_ATTRIBUTES security, DWORD protection, DWORD high, DWORD low, LPCSTR name) {
  std::string own = name ? name : "";
  if (!own.compare(0, 5, "Lock_")) own += " " + std::to_string(GetCurrentProcessId());
  return CreateFileMappingA(file, security, protection, high, low, name ? own.c_str() : nullptr);
}

// The mixer keeps one switch for the whole program, so the sound is off before the first one plays.
DWORD WINAPI silence(void*) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  IMMDeviceEnumerator* devices = nullptr;
  IMMDeviceCollection* all = nullptr;
  UINT count = 0;
  if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices))) ||
      FAILED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &all)) || FAILED(all->GetCount(&count)))
    return 0;
  for (UINT i = 0; i < count; ++i) {
    IMMDevice* device = nullptr;
    IAudioSessionManager* manager = nullptr;
    ISimpleAudioVolume* volume = nullptr;
    if (SUCCEEDED(all->Item(i, &device)) &&
        SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&manager))) &&
        SUCCEEDED(manager->GetSimpleAudioVolume(nullptr, FALSE, &volume)))
      volume->SetMute(TRUE, nullptr);
  }
  Sleep(INFINITE);  // the interfaces stay, and the session with them
  return 0;
}
void thread(LPTHREAD_START_ROUTINE run, void* with = nullptr) { CloseHandle(CreateThread(nullptr, 0, run, with, 0, nullptr)); }
}

void hideWindows() {
  SetWindowsHookExA(WH_CBT, refuse, nullptr, GetCurrentThreadId());
  answer("ClipCursor", 1, 1);
  answer("SetCursorPos", 1, 2);
  answer("SetForegroundWindow", 1, 1);
  answer("SetCapture", 0, 1);
  thread(keepAway, reinterpret_cast<void*>(ULONG_PTR(GetCurrentThreadId())));
}
void mute() { thread(silence); }
void leaveClipboard() { answer("OpenClipboard", 0, 1); }  // the error box of the game copies its text over what the player had there

// WinMain leaves with code 1 when the mapping "Lock_<game>" exists, that is when a Gothic runs in any folder.
void ownLock() {
  auto* base = reinterpret_cast<char*>(GetModuleHandleA(nullptr));
  const auto* pe = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
  const auto wanted = reinterpret_cast<Word>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileMappingA"));
  const auto mine = reinterpret_cast<Word>(&createMapping);
  for (auto* import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
       import->Name; ++import)
    for (auto* slot = reinterpret_cast<Word*>(base + import->FirstThunk); *slot; ++slot)
      if (*slot == wanted) patch(slot, &mine, 4);
}
}
