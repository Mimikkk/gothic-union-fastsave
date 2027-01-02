// zFastSaveLoad - KeepPreviousSave: a save that is cut short no longer costs the save that was in the slot.
//
// The engine empties the slot before it writes the new save. Now the folder of the slot gets another name first (Slots.h), and
// the new save only counts when all of it is on the disk. Then the older one stays as previous-savegameNN.
//
//   game    Protect, right before the slot is emptied. It writes SAVEINFO.SAV and the picture, and in the next frame its part is done
//   clone   writes the rest, waits for the part of the game, settles the slot and ends with kDone
//   without a clone another thread settles the slot: the game must not wait until the disk has everything
//
// If that fails, the game saves again in the normal way (BackgroundSave.cpp). If that fails as well, the older save comes back.
// What a crash or a power cut stopped in the middle is repaired in the next start, before the game reads its list of saves.

#include <Windows.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include <string>
#include <vector>
#include "PreviousSave.h"
#include "Diag.h"
#include "Slots.h"

HOOKSPACE(zFastSaveLoad_PreviousSave, GetGameVersion() == OUR_ENGINE && ZFSL_Active());

namespace GOTHIC_ENGINE {

#define HOOK(addr, fn) (Diag::NoteHook(addr), Union::CreateHook(reinterpret_cast<void*>(addr), fn, Union::HookType::Hook_Detours))

// J_WRITING until the engine has written its files, J_WRITTEN until the next frame, J_SETTLING while the thread works
// J_TAKEN: KeepWorld.cpp writes this save and settles the slot, the engine only empties it
static enum { J_NONE, J_WRITING, J_WRITTEN, J_SETTLING, J_TAKEN } g_state = J_NONE;
static int g_slot = 0;
static std::string g_folder;
static std::vector<std::string> g_files;  // what this save has to write
static bool g_fromManager = false;        // CGameManager saves and writes SAVEINFO.SAV in the end, the console does not
static bool g_protected = false;          // the older save stands aside. Not when another program uses its folder
static bool g_writeFailed = false;
static HANDLE g_worker = nullptr;
static bool g_settled = false;

// both processes see this page
struct Shared {
  volatile LONG gameDone;
};
static const LONG kFine = 1, kBad = 2;
static Shared* g_shared = nullptr;
static DWORD g_gameId = 0;

static std::string SavesFolder() {
  char exe[MAX_PATH] = {}, full[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  std::string root = exe;
  for (int i = 0; i < 2; i++) root = root.substr(0, root.find_last_of("/\\"));
  const char* folder = zoptions ? zoptions->GetDirString(DIR_SAVEGAMES).ToChar() : nullptr;
  if (!folder || !GetFullPathNameA((root + "\\" + folder).c_str(), MAX_PATH, full, nullptr)) return std::string();
  std::string saves = full;
  while (!saves.empty() && saves.back() == '\\') saves.pop_back();
  return saves;
}

// ---------------------------------------------------------------- failed writes
// The engine goes on when the disk is full or another program holds a file, and says nothing.
static void WriteFailed(const char* what, DWORD error) {
  g_writeFailed = true;
  Diag::Log("!!! slot %d: %s could not be written (error %lu)", g_slot, what, error);
}
static bool Watching() { return (g_state == J_WRITING || g_state == J_WRITTEN) && !g_writeFailed; }
static bool InSlot(const char* path) {
  std::string where = path, slot = g_folder.substr(g_folder.find_last_of('\\')) + '\\';
  CharLowerA(&where[0]);
  CharLowerA(&slot[0]);
  return where.find(slot) != std::string::npos;
}

// zFILE_FILE::Create, 0 = it worked
int __fastcall CreateFile_h(zFILE_FILE*, void*);
auto Hook_CreateFile = HOOK(ENG(0x004439F0, 0x0043FAE0), &CreateFile_h);
int __fastcall CreateFile_h(zFILE_FILE* file, void* edx) {
  const int result = Hook_CreateFile(file, edx);
  if (!result || !Watching()) return result;
  const DWORD error = GetLastError();
  zSTRING path = file->GetFullPath();
  if (path.ToChar() && InSlot(path.ToChar())) WriteFailed(path.ToChar(), error);
  return result;
}

// _write of its C library: everything that it writes goes through here
int __cdecl CWrite_h(int, const void*, unsigned);
auto Hook_CWrite = HOOK(ENG(0x007D4865, 0x0077AF85), &CWrite_h);
int __cdecl CWrite_h(int file, const void* data, unsigned size) {
  const int done = Hook_CWrite(file, data, size);
  if (done == (int)size || !Watching() || file <= 2) return done;
  const DWORD error = GetLastError();
  // __pioinfo: blocks of 32 files, 36 bytes each, the handle of Windows comes first
  const char* block = ((const char**)ENG(0x00ABB7A0, 0x009DEDE0))[file >> 5];
  char path[MAX_PATH] = {};
  if (block && GetFinalPathNameByHandleA(*(HANDLE*)(block + 36 * (file & 31)), path, MAX_PATH, VOLUME_NAME_NONE) && InSlot(path)) WriteFailed(path, error);
  SetLastError(error);
  return done;
}

// zCTextureFileFormatInternal::WriteData. When it fails, the engine leaves the texture of the picture locked, and the next save would
// wait for it forever
int __fastcall WriteTexture_h(void*, void*, zFILE*, zCTextureExchange*);
auto Hook_WriteTexture = HOOK(ENG(0x005F2A60, 0x005C7F30), &WriteTexture_h);
int __fastcall WriteTexture_h(void* self, void* edx, zFILE* file, zCTextureExchange* texture) {
  const int written = Hook_WriteTexture(self, edx, file, texture);
  if (!written && g_optOn[OPT_KeepPrevious]) texture->Unlock();
  return written;
}

// Nor does it look whether the files of other worlds and plugins arrived.
void PreviousSave_Copied() {
  if (g_state != J_WRITING) return;
  const std::string current = g_folder.substr(0, g_folder.find_last_of('\\')) + "\\current\\";
  WIN32_FIND_DATAA f;
  HANDLE all = FindFirstFileA((current + "*").c_str(), &f);
  if (all == INVALID_HANDLE_VALUE) return;
  do {
    bool later = (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    for (const std::string& name : g_files) later = later || !_stricmp(name.c_str(), f.cFileName);
    WIN32_FILE_ATTRIBUTE_DATA copy{};
    if (later || (GetFileAttributesExA((g_folder + '\\' + f.cFileName).c_str(), GetFileExInfoStandard, &copy) && (copy.nFileSizeLow || !f.nFileSizeLow)))
      continue;
    WriteFailed(f.cFileName, 0);
  } while (FindNextFileA(all, &f));
  FindClose(all);
}

// ---------------------------------------------------------------- one save
void PreviousSave_FromManager(bool on) { g_fromManager = on; }

static std::string SlotFolder(int slot) { return SavesFolder() + (slot ? "\\savegame" + std::to_string(slot) : std::string("\\quicksave")); }
// the file of the world where the player is
static std::string WorldFile() {
  std::string world = ogame->GetGameWorld()->worldFilename.ToChar();
  world = world.substr(world.find_last_of("/\\") + 1);
  return world.substr(0, world.find_last_of('.')) + ".SAV";
}

void PreviousSave_Protect(int slot) {
  if (g_state == J_TAKEN || !g_optOn[OPT_KeepPrevious] || !ogame || !ogame->GetGameWorld()) return;
  if (!g_shared) {
    HANDLE m = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), nullptr);
    if (m) g_shared = (Shared*)MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared));
    g_gameId = GetCurrentProcessId();
  }
  const std::string folder = SlotFolder(slot);
  g_writeFailed = false;
  if (!g_shared) return;
  g_shared->gameDone = 0;
  // the clone failed, or Windows made none: the same save once more
  if (g_state == J_WRITING && g_folder == folder) {
    if (g_protected) Slots::Renew(folder);
    return;
  }
  g_protected = Slots::Protect(folder);
  if (!g_protected)
    Diag::Log(
        "!!! KeepPreviousSave: the older save of slot %d cannot be kept. Another program uses its folder, or there is a folder of yours with .old in its name",
        slot);
  g_files = { "SAVEHDR.SAV", "SAVEDAT.SAV", WorldFile() };
  if (g_fromManager) g_files.push_back("SAVEINFO.SAV");
  g_folder = folder;
  g_slot = slot;
  g_state = J_WRITING;
}

bool PreviousSave_Take(int slot, std::string& folder) {
  PreviousSave_Protect(slot);
  if (g_state != J_WRITING || !g_protected) return false;
  folder = g_folder;
  g_state = J_TAKEN;
  return true;
}
void PreviousSave_Taken() {
  if (g_state == J_TAKEN) g_state = J_NONE;
}

bool PreviousSave_Pending() { return g_state != J_NONE; }

// only functions of Windows: another thread and the clone run this
static bool Settle() {
  Slots::g_trouble = {};
  return !g_writeFailed && Slots::Complete(g_folder, g_files) && (!g_protected || Slots::Retire(g_folder));
}

static DWORD WINAPI SettleThread(void*) {
  g_settled = Settle();
  if (!g_settled && g_protected) Slots::BringBack(g_folder);
  return 0;
}

static void LogTrouble() {
  if (Slots::g_trouble.step) Diag::Log("    slot %d, the first thing that failed: %s %lu", g_slot, Slots::g_trouble.step, Slots::g_trouble.error);
}

// The clone has written its files. false = the game has to save again
bool PreviousSave_EndClone() {
  if (g_state != J_WRITING) return true;
  HANDLE game = OpenProcess(SYNCHRONIZE, FALSE, g_gameId);
  bool alive = game != nullptr;
  while (!g_shared->gameDone && alive) alive = WaitForSingleObject(game, 5) == WAIT_TIMEOUT;
  const bool ok = g_shared->gameDone == kFine && Settle();
  LogTrouble();
  // nobody is left who could save again
  if (!ok && g_protected && game && WaitForSingleObject(game, 0) == WAIT_OBJECT_0) Slots::BringBack(g_folder);
  return ok;
}

// done: the clone ended with kDone. It may also have been stopped a moment after its save counted
bool PreviousSave_CloneDone(bool done) {
  if (g_state != J_WRITING) return done;
  if (!done && (!g_protected || Slots::Unfinished(g_folder))) return false;
  g_state = J_NONE;
  return true;
}

// The engine has written its files without a clone
void PreviousSave_Written(bool globals) {
  if (g_state != J_WRITING) return;
  if (!globals) g_files.erase(g_files.begin() + 1);
  g_state = J_WRITTEN;
}

// kept: the older save is in the slot again
void PreviousSave_ShowFailed(bool kept) {
  SaveNotice_Hide();
  zCView* page = ogame ? ogame->array_view[oCGame::GAME_VIEW_SCREEN] : nullptr;
  if (!page) return;
  // code page 1250, like all texts of the game
  std::string text = SaveNotice_Polish() ? "Nie uda\xB3o si\xEA zapisa\xE6 gry. " : "The game could not be saved. ";
  if (kept) text += SaveNotice_Polish() ? "Poprzedni zapis w tym slocie zosta\xB3." : "The older save in this slot was kept.";
  else text += SaveNotice_Polish() ? "Zapisz j\xB9 w innym slocie." : "Save it in another slot.";
  page->PrintTimedCX(2000, zSTRING(text.c_str()), 8000.0f, nullptr);
}

static void Settled() {
  if (g_worker) {
    WaitForSingleObject(g_worker, INFINITE);
    CloseHandle(g_worker);
    g_worker = nullptr;
  }
  g_state = J_NONE;
  if (g_settled) {
    SaveNotice_Done();
    return;
  }
  Diag::Log("!!! KeepPreviousSave: slot %d could not be saved%s", g_slot, g_protected ? ", the older save is back" : "");
  LogTrouble();
  PreviousSave_ShowFailed(g_protected);
}

// Whoever asked for the save has written SAVEINFO.SAV and the picture by now. true = the clone was told so just now
bool PreviousSave_GameDone() {
  if (g_state == J_WRITING && !g_shared->gameDone) {
    g_shared->gameDone = g_writeFailed ? kBad : kFine;
    return true;
  }
  if (g_state != J_WRITTEN) return false;
  g_state = J_SETTLING;
  g_worker = CreateThread(nullptr, 0, SettleThread, nullptr, 0, nullptr);
  if (!g_worker) SettleThread(nullptr);
  return false;
}

void PreviousSave_OnFrame() {
  if (g_state == J_SETTLING && (!g_worker || WaitForSingleObject(g_worker, 0) == WAIT_OBJECT_0)) Settled();
}

void PreviousSave_Wait() {
  if (InClone()) return;
  PreviousSave_GameDone();
  if (g_state == J_SETTLING) Settled();
}

// ---------------------------------------------------------------- the save after a clone that failed
// The engine empties the slot once more and fills it from "current", which is as old as the last load. SAVEINFO.SAV, the picture and the files
// of scripts and other plugins (SCRPTSAVE.SAV, TRIGGERS.SAV, ...) were written only once, right after the clone began: they are put back.
static std::vector<std::pair<std::string, std::string>> g_gameFiles;
static std::string g_gameFolder;
static const DWORD kLargeFile = 8 << 20;  // only other worlds are that large, and those come from "current"

void PreviousSave_TakeGameFiles(int slot) {
  g_gameFiles.clear();
  if (!ogame || !ogame->GetGameWorld()) return;
  g_gameFolder = SlotFolder(slot);
  const std::string world = WorldFile();
  WIN32_FIND_DATAA f;
  HANDLE all = FindFirstFileA((g_gameFolder + "\\*").c_str(), &f);
  if (all == INVALID_HANDLE_VALUE) return;
  do {
    if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || f.nFileSizeHigh || f.nFileSizeLow > kLargeFile) continue;
    if (!_stricmp(f.cFileName, "SAVEHDR.SAV") || !_stricmp(f.cFileName, "SAVEDAT.SAV") || !_stricmp(f.cFileName, world.c_str())) continue;
    FILE* file = fopen((g_gameFolder + '\\' + f.cFileName).c_str(), "rb");
    if (!file) {
      Diag::Log("!!! %s of slot %d cannot be read, so the older one is used", f.cFileName, slot);
      continue;
    }
    std::string content;
    char part[4096];
    for (size_t n; (n = fread(part, 1, sizeof(part), file)) > 0;) content.append(part, n);
    fclose(file);
    g_gameFiles.emplace_back(f.cFileName, std::move(content));
  } while (FindNextFileA(all, &f));
  FindClose(all);
}

void PreviousSave_PutGameFiles() {
  for (const auto& file : g_gameFiles)
    if (!Slots::Store(g_gameFolder + '\\' + file.first, file.second.data(), (unsigned)file.second.size())) {
      Diag::Log("!!! %s could not be written again", file.first.c_str());
      g_writeFailed = true;
    }
  Diag::Log("%u files of the game and of other plugins were put back into the slot", (unsigned)g_gameFiles.size());
  g_gameFiles.clear();
}

// ---------------------------------------------------------------- the start of the game
// oCSavegameManager::Init reads SAVEINFO.SAV of every slot, once for the whole run
void __fastcall ReadSaves_h(void*, void*);
auto Hook_ReadSaves = HOOK(ENG(0x00438990, 0x004355B0), &ReadSaves_h);
void __fastcall ReadSaves_h(void* self, void* edx) {
  static bool first = true;
  if (first && g_optMode[OPT_KeepPrevious]) {
    first = false;
    for (const Slots::Left& slot : Slots::Repair(SavesFolder())) {
      if (!slot.unfinished && GetFileAttributesA((slot.folder + ".old").c_str()) != INVALID_FILE_ATTRIBUTES) continue;  // a copy of the player
      Diag::Log("KeepPreviousSave: %s: %s", slot.folder.c_str(),
                slot.unfinished ? "the last save was cut short, the older one is back" : "the last save is complete, the older one is the previous one now");
    }
  }
  Hook_ReadSaves(self, edx);
}

}  // namespace GOTHIC_ENGINE
