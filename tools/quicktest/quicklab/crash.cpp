// The game's own handlers swallow some crashes without a trace, so look at every exception first.
#include "lab.hpp"
#include <dbghelp.h>

namespace lab {
bool probing;

namespace {
LONG CALLBACK look(EXCEPTION_POINTERS* e) {
  static LONG count;
  const EXCEPTION_RECORD& r = *e->ExceptionRecord;
  if (clone() || probing) return EXCEPTION_CONTINUE_SEARCH;  // the plugin reports those of its clone itself
  if (r.ExceptionCode < 0xC0000000 || r.ExceptionCode == 0xE06D7363 || InterlockedIncrement(&count) > 4) return EXCEPTION_CONTINUE_SEARCH;
  HMODULE module = nullptr;
  char name[MAX_PATH] = "\\?";
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<char*>(r.ExceptionAddress), &module);
  if (module) GetModuleFileNameA(module, name, MAX_PATH);
  const std::string dump = results + text("crash-%d.dmp", int(count));
  note(text("exception %08lX in %s, offset %X, address %08X: %s", r.ExceptionCode, std::strrchr(name, '\\') + 1, Word(r.ExceptionAddress) - Word(module),
            r.NumberParameters > 1 ? Word(r.ExceptionInformation[1]) : 0, dump.c_str()));
  if (r.ExceptionCode == EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;
  MINIDUMP_EXCEPTION_INFORMATION info{ GetCurrentThreadId(), e, FALSE };
  const HANDLE out = CreateFileA(dump.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), out, MINIDUMP_TYPE(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithDataSegs), &info,
                    nullptr, nullptr);
  CloseHandle(out);
  return EXCEPTION_CONTINUE_SEARCH;
}
}
void catchCrashes() { AddVectoredExceptionHandler(TRUE, look); }
}
