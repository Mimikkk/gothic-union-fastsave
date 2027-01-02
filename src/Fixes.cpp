// zFastSaveLoad - protection against crashes that are not caused by loading itself (GitHub issue #1).
//
//  LowMemoryWarningMB  the game is a 32-bit process. When its address space runs out, saving and loading crash in the
//                      engine (zCBuffer does not check its allocation). A message on the screen tells the player in time.
//  FixSkyCrash         zCPolygon::ClipToFrustum copies vertices into a table of 8,199 entries without checking for its end.
//                      Behind the table is its own counter, so an overflow leads to writes to random addresses.
//  FixScriptReads      scripts read a letter as four bytes, which crashes at the very end of memory.

#include <Windows.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include "Common.h"
#include "Diag.h"

HOOKSPACE(zFastSaveLoad_Fixes, GetGameVersion() == OUR_ENGINE && ZFSL_Active());

namespace GOTHIC_ENGINE {

#define HOOK(addr, fn) (Diag::NoteHook(addr), Union::CreateHook(reinterpret_cast<void*>(addr), fn, Union::HookType::Hook_Detours))

int g_lowMemoryMB = 250;  // 0 = no warning
bool g_fixSkyCrash = true;
bool g_fixScriptReads = true;

// ---------------------------------------------------------------- low memory warning
static const unsigned kNeedBlockMB = 50;  // a save needs one block of 25 MB
static const DWORD kCheckEvery = 5000, kRepeatAfter = 120000;

void Fixes_OnFrame() {
  static DWORD lastCheck = 0, lastWarning = 0;
  static bool warned = false;
  DWORD now = GetTickCount();
  if (g_lowMemoryMB <= 0 || InSession() || now - lastCheck < kCheckEvery) return;
  lastCheck = now;
  AddressSpace::Info va;
  if (!Diag::CheckLowMemory((unsigned)g_lowMemoryMB, kNeedBlockMB, va)) return;
  if (warned && now - lastWarning < kRepeatAfter) return;
  warned = true;
  lastWarning = now;
  Diag::Log("!!! low memory: %u MB of address space free, largest block %u MB (limit %d MB). Save and restart the game", va.freeMB, va.largestBlockMB,
            g_lowMemoryMB);
  if (screen) {
    static zCOLOR red(255, 80, 60, 255);
    screen->PrintTimedCXY(zSTRING("Low memory: save and restart the game"), 10000.0f, &red);
  }
}

// ---------------------------------------------------------------- sky crash
// The counters are reset by zCPolygon::PrepareRendering once per zCWorld::Render. Doing the same when the table is nearly
// full is safe for memory: everything that still points into it points to static memory. Polygons that were clipped but not
// drawn yet can be wrong for one frame.
static int& s_numClipFeat = *(int*)ENG(0x00921334, 0x0089C488);
static const int kClipFeatLimit = 7800;  // of 8,199: one polygon needs far less than the rest

int __fastcall ClipToFrustum_h(void*, int);
auto Hook_ClipToFrustum = HOOK(ENG(0x005B7B20, 0x005961B0), &ClipToFrustum_h);
int __fastcall ClipToFrustum_h(void* poly, int planes) {
  if (g_fixSkyCrash && s_numClipFeat >= kClipFeatLimit) {
    static long count = 0;
    if (++count <= 5)
      Diag::Log("table of clipped vertices was full (%d) and has been reset, the original would have crashed soon%s", s_numClipFeat,
                count == 5 ? "  (not logged any more)" : "");
    ((void(__cdecl*)())ENG(0x005B79F0, 0x005960A0))();  // zCPolygon::PrepareRendering
  }
  return Hook_ClipToFrustum(poly, planes);
}

// ---------------------------------------------------------------- scripts that read past the end of memory
// Scripts read a letter as a number of four bytes and keep one of them (MEM_ReadByte and STR_ToInt of Ikarus). In the last three bytes before memory that is not
// there this crashes, seen in a load of Archolos without this plugin: _BR_LoadGame > _PM_StringToObject > STR_ToInt. The bytes that exist are read, the others are 0.
static bool ReadWhatIsThere(CONTEXT& c, unsigned next) {
  const unsigned from = c.Eax;
  if ((next & 0xFFF) || from >= next || next - from > 3) return false;
  MEMORY_BASIC_INFORMATION m{};
  if (!VirtualQuery((void*)from, &m, sizeof(m)) || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
  const unsigned char* code = (const unsigned char*)c.Eip;
  unsigned value = 0;
  memcpy(&value, (void*)from, next - from);
  if (code[0] != 0x8B) return false;
  if (code[1] == 0x00) c.Eax = value;       // mov eax, [eax]
  else if (code[1] == 0x08) c.Ecx = value;  // mov ecx, [eax]
  else return false;                        // mov edi, [eax] belongs to +=, which writes there
  c.Eip += 2;
  return true;
}
static LONG CALLBACK ScriptReads(EXCEPTION_POINTERS* e) {
  const EXCEPTION_RECORD& r = *e->ExceptionRecord;
  if (r.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r.NumberParameters < 2 || r.ExceptionInformation[0] != 0 || !g_fixScriptReads)
    return EXCEPTION_CONTINUE_SEARCH;
  // zCParser::PopDataValue to the end of zCParser::DoStack
  const unsigned at = e->ContextRecord->Eip;
  if (at < ENG(0x007918B0, 0x006E8550) || at >= ENG(0x0079272D, 0x006E93CD)) return EXCEPTION_CONTINUE_SEARCH;
  if (!ReadWhatIsThere(*e->ContextRecord, (unsigned)r.ExceptionInformation[1])) return EXCEPTION_CONTINUE_SEARCH;
  static long count = 0;
  if (++count <= 5)
    Diag::Log("a script read past the end of memory at %08X, the original would have crashed%s", (unsigned)r.ExceptionInformation[1],
              count == 5 ? "  (not logged any more)" : "");
  return EXCEPTION_CONTINUE_EXECUTION;
}
void Fixes_Init() { AddVectoredExceptionHandler(1, ScriptReads); }

// For SelfTest: the last 1 to 3 bytes of a page with nothing behind it, by the engine alone and by a function of Ikarus where the scripts have it
void Fixes_TestScriptReads() {
  char* page = (char*)VirtualAlloc(nullptr, 0x2000, MEM_RESERVE, PAGE_NOACCESS);
  if (!page || !VirtualAlloc(page, 0x1000, MEM_COMMIT, PAGE_READWRITE)) return;
  const int function = parser->GetIndex(zSTRING("MEM_READBYTE"));
  for (int left = 1; left <= 4; left++) {
    char* at = page + 0x1000 - left;
    memset(at, 0, left);
    at[0] = char(-89);  // A7
    parser->datastack.Push((int)at);
    parser->datastack.Push(zPAR_TOK_PUSHVAR);
    const int value = parser->PopDataValue();
    int byte = 0xA7;
    if (function > 0) {
      parser->datastack.Push((int)at);
      parser->datastack.Push(zPAR_TOK_PUSHINT);
      parser->DoStack(parser->symtab.table[function]->single_intdata);
      byte = parser->PopDataValue();
    }
    Diag::Log("%sSELFTEST scriptreads: %d bytes left, %X, %s %X", value == 0xA7 && byte == 0xA7 ? "" : "!!! ", left, value,
              function > 0 ? "MEM_ReadByte" : "no Ikarus", byte);
  }
  VirtualFree(page, 0, MEM_RELEASE);
}

#if ENGINE_G1
// ---------------------------------------------------------------- saves with a camera in them
// A save written before the first picture after a load (another plugin can do that) holds the camera of the game. It comes back as a second
// one without an object to move, and the game crashed. WriteSavegame_h keeps the camera out of new saves, this is for the ones that exist.
void __fastcall CameraNormal_h(void*, void*);
auto Hook_CameraNormal = HOOK(0x0049C990, &CameraNormal_h);
void __fastcall CameraNormal_h(void* self, void* edx) {
  if (*(void**)((char*)self + 0x98)) Hook_CameraNormal(self, edx);
}
#endif

}  // namespace GOTHIC_ENGINE
