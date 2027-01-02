// A disk that is full, or a computer that goes off, after so many more bytes for the savegames, or full only for their pictures. And a game
// without room for a thread.
#include "lab.hpp"
#include <intrin.h>
#include <tlhelp32.h>

namespace lab {
namespace {
enum { Fine, Full, Off, Picture } state;
volatile LONG64 left;
volatile LONG failed;

bool savegame(std::wstring path) {
  for (wchar_t& c : path) c = towlower(c);
  return path.find(L"\\saves") != std::wstring::npos && (state != Picture || path.find(L"\\thumb.sav") != std::wstring::npos);
}
// The power goes off for the game and for the clone that writes its save.
const DWORD game = GetCurrentProcessId();
void powerOff() {
  if (clone())
    if (const HANDLE other = OpenProcess(PROCESS_TERMINATE, FALSE, game)) TerminateProcess(other, 99);
  TerminateProcess(GetCurrentProcess(), 99);
}
// How many of these bytes still fit. A plugin may write from two threads.
long long room(long long size) { return InterlockedAdd64(&left, -size) >= 0 ? size : (std::max)(0ll, left + size); }

using Write = BOOL(WINAPI*)(HANDLE, const void*, DWORD, DWORD*, OVERLAPPED*);
Write writeFile;
BOOL WINAPI write(HANDLE file, const void* data, DWORD size, DWORD* done, OVERLAPPED* o) {
  wchar_t path[MAX_PATH]{};
  if (state == Fine || !GetFinalPathNameByHandleW(file, path, MAX_PATH, 0) || !savegame(path)) return writeFile(file, data, size, done, o);
  const long long fits = room(size);
  if (fits == size) return writeFile(file, data, size, done, o);
  if (state == Off) {
    if (fits) writeFile(file, data, DWORD(fits), done, o);
    powerOff();
  }
  if (done) *done = 0;
  InterlockedIncrement(&failed);
  SetLastError(ERROR_DISK_FULL);
  return FALSE;
}
using Copy = BOOL(WINAPI*)(const char*, const char*, BOOL);
Copy copyFile;
BOOL WINAPI copy(const char* from, const char* to, BOOL keep) {
  WIN32_FILE_ATTRIBUTE_DATA about{};
  char path[MAX_PATH]{};
  GetFullPathNameA(to, MAX_PATH, path, nullptr);
  if (state == Fine || !savegame(std::wstring(path, path + std::strlen(path))) || !GetFileAttributesExA(from, GetFileExInfoStandard, &about) ||
      room(about.nFileSizeLow) == about.nFileSizeLow)
    return copyFile(from, to, keep);
  if (state == Off) powerOff();
  SetLastError(ERROR_DISK_FULL);
  return FALSE;
}
// Windows gives the plugin no thread, as when no free piece of the address space has the 8 MB in a row for its stack. Taking those
// pieces away for real is no test: then the picture of the savegame crashes GD3D11, with the plugin and without.
bool refuse;
volatile LONG refused;
using Create = HANDLE(WINAPI*)(SECURITY_ATTRIBUTES*, SIZE_T, LPTHREAD_START_ROUTINE, void*, DWORD, DWORD*);
Create createThread;
HANDLE WINAPI thread(SECURITY_ATTRIBUTES* s, SIZE_T size, LPTHREAD_START_ROUTINE run, void* with, DWORD flags, DWORD* id) {
  HMODULE from = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<char*>(_ReturnAddress()), &from);
  if (!refuse || !from || from != plugin()) return createThread(s, size, run, with, flags, id);
  InterlockedIncrement(&refused);
  SetLastError(ERROR_NOT_ENOUGH_MEMORY);
  return nullptr;
}
template <class F> void take(const char* name, F mine, F& before) {
  before = Union::CreateHook(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("kernel32.dll"), name)), mine, Union::HookType::Hook_Detours);
}
}

std::string failDisk(const std::string& how, long long after) {
  if (!writeFile) take("WriteFile", &write, writeFile), take("CopyFileA", &copy, copyFile);
  if (!writeFile || !copyFile) return "ERR cannot take WriteFile over";
  left = after;
  state = how == "full" ? Full : how == "off" ? Off : how == "picture" ? Picture : Fine;
  return text("OK failed=%d", int(InterlockedExchange(&failed, 0)));
}

bool clone() { return GetCurrentProcessId() != game; }

// Ends the clone in the middle of its work, as a crash would.
std::string killClone(int after) {
  Sleep(after);
  int killed = 0;
  const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  PROCESSENTRY32 one{ sizeof(one) };
  for (BOOL more = Process32First(all, &one); more; more = Process32Next(all, &one))
    if (one.th32ParentProcessID == game)
      if (const HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, one.th32ProcessID)) killed += TerminateProcess(process, 1) != 0, CloseHandle(process);
  CloseHandle(all);
  return text("OK killed=%d", killed);
}

std::string refuseThreads(bool on) {
  if (!createThread) take("CreateThread", &thread, createThread);
  refuse = on;
  return createThread ? text("OK refused=%d", int(refused)) : "ERR cannot take CreateThread over";
}
}
