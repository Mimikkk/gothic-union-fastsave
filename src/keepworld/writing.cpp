#include "writing.hpp"
#include <algorithm>
#include <atomic>
#include <memory>
#include <new>
#include <thread>
#include "../PreviousSave.h"
#include "../Slots.h"
#include "extras.hpp"
#include "quickload.hpp"

using namespace Gothic_II_Addon;

namespace quickload::writing {
bool on, whole, frames;
std::string fileOf(const zSTRING& name) {
  zFILE* file = zfactory->CreateZFile(name);
  std::string path = static_cast<zFILE_FILE*>(file)->zFILE_FILE::GetFullPath().ToChar();  // the one of zFILE_VDFS leaves out the game's folder
  delete file;
  return path;
}

namespace {
struct Job {
  std::string current, folder;     // savegames\current, savegames\savegameNN
  std::string path;                // of the world
  std::string scripts;             // SAVEDAT.SAV
  std::vector<std::string> files;  // without all of these it is no savegame
  World world;
  blocks::Bytes out;
};
std::unique_ptr<Job> job;
std::thread* worker;  // never destroyed: the process may end first
HANDLE rest;          // the game thread has written its files as well
zCBuffer* text;       // SAVEDAT.SAV, kept for the next save
zCArchiver* textArchive;
std::atomic<bool> failed, safe;     // the last savegame, until the player is told
std::string lastFolder, lastWorld;  // of the last save
std::vector<unsigned long long> lastFiles;

// Where scripts print. What is printed into the screen itself never shows, zCView::Blit 0x7A63C0 leaves it out.
zCView* page() { return ogame ? ogame->array_view[oCGame::GAME_VIEW_SCREEN] : nullptr; }

std::vector<unsigned long long> look() {
  try {
    return Slots::Look(lastFolder, { "SAVEHDR.SAV", "SAVEDAT.SAV", lastWorld });
  } catch (const std::bad_alloc&) { return {}; }
}
bool finish(Job* j) {
  const double start = now();
  double composed = start;
  bool ok = true;
  Slots::g_trouble = {};
  if (!j->path.empty()) {
    try {
      compose(j->world, j->out);
    } catch (const std::bad_alloc&) { ok = false; }
    composed = now();
    ok = ok && !j->out.lost && Slots::Store(j->path, j->out.data(), j->out.size());
  }
  const Word size = j->out.size();
  j->out.release();
  const double stored = now();
  WaitForSingleObject(rest, INFINITE);
  const double continued = now();
  if (!j->scripts.empty()) ok = Slots::Store(j->scripts, text->buffer, text->size_byte) && ok;
  unsigned copies = 0;
  ok = Slots::CopyRest(j->current, j->folder, j->files, copies) && ok;  // what this save did not write: other worlds, plugins
  const double copied = now();
  ok = ok && Slots::Complete(j->folder, j->files) && Slots::Retire(j->folder);
  log("%s: composed %u bytes in %.1f, written in %.1f, waited %.1f, scripts and %u copies in %.1f, made safe in %.1f ms",
      ok ? "in the background" : "WRONG: the savegame could not be written", size, composed - start, stored - composed, continued - stored, copies,
      copied - continued, now() - copied);
  if (Slots::g_trouble.step) log("  %s failed at first: %s %u", j->folder.c_str(), Slots::g_trouble.step, unsigned(Slots::g_trouble.error));
  return ok;
}
void work(Job* j) {
  try {
    if (finish(j)) {
      safe = true;
      lastFiles = look();
      return;
    }
  } catch (const std::exception&) {}  // no memory
  WaitForSingleObject(rest, INFINITE);
  try {
    Slots::BringBack(j->folder);
  } catch (const std::exception&) {}  // Slots::Repair does it in the next game
  failed = true;
}
bool launch() {
  ResetEvent(rest);
  try {
    worker = new std::thread(work, job.get());
  } catch (const std::exception&) { return false; }  // no room for another thread: its stack takes 8 MB in one piece
  SetThreadPriority(worker->native_handle(), THREAD_PRIORITY_BELOW_NORMAL);
  return true;
}
// The game thread has nothing left to write.
void launchLast() {
  if (launch()) return;
  SetEvent(rest);
  work(job.get());
  job.reset();
}

std::string folderOf(oCSavegameManager* manager, int slot) {
  const std::string path =
      fileOf(zSTRING((std::string(zoptions->GetDirString(zTOptionPaths(2)).ToChar()) + manager->GetSlotDirName(slot).ToChar() + "\\X.SAV").c_str()));
  return path.substr(0, path.find_last_not_of("\\/", path.find_last_of("\\/")) + 1);
}

// oCSavegameManager::CopyFromCurrent. The other thread copies in the end, and only what nobody has written by then.
// The function itself runs, scripts with LeGo save their part at its end.
using First = int(__cdecl*)(const char*, void*);
First firstFile;
bool nothing;  // it finds no file to copy
int __cdecl findFirst(const char* pattern, void* found) { return nothing ? -1 : firstFile(pattern, found); }
using Copy = void(__fastcall*)(oCSavegameManager*, int, int);
Copy copy;
void __fastcall copyFromCurrent(oCSavegameManager* manager, int edx, int slot) {
  join();
  if (!on || !whole || !ogame->GetGameWorld()) return copy(manager, edx, slot);
  std::string folder;
  if (!PreviousSave_Take(slot, folder)) {
    log("  slot %d cannot step aside, the engine writes everything", slot);
    return copy(manager, edx, slot);
  }
  job = std::make_unique<Job>();
  job->current = folderOf(manager, -1);
  job->folder = folder;
  job->files = { "SAVEHDR.SAV", "SAVEINFO.SAV", "SAVEDAT.SAV", lastWorld };
  nothing = true;
  copy(manager, edx, slot);
  nothing = false;
  PreviousSave_Taken();
  extras::begin();  // scripts ran at the end of it, from here on nobody changes a constant text
}

// SAVEDAT.SAV goes into memory, the other thread writes it.
using Create = zCArchiver*(__fastcall*)(void*, int, const zSTRING&, int, int, int);
Create create;
zCArchiver* __fastcall createScripts(void* factory, int edx, const zSTRING& name, int kind, int savegame, int flags) {
  textArchive = nullptr;
  if (!on || !job) return create(factory, edx, name, kind, savegame, flags);
  if (!text) text = new zCBuffer(8 << 20);
  job->scripts = fileOf(name);
  text->pos_byte = text->pos_bit = text->size_byte = text->size_bit = 0;
  return textArchive = zarcFactory->CreateArchiverWrite(text, zTArchiveMode(kind), savegame, flags);
}
void(__fastcall* closeArchive)(zCArchiver*);  // of KmLib.dll
void __fastcall closeScripts(zCArchiver* ar) {
  if (ar && ar == textArchive) {
    ar->Close();  // the buffer is ours and stays
    textArchive = nullptr;
  } else if (closeArchive) closeArchive(ar);
  else ar->Close();
}

using Set = void(__fastcall*)(oCSavegameManager*, int, int, oCSavegameInfo*);
Set setInfo;
void __fastcall writeInfo(oCSavegameManager* manager, int edx, int slot, oCSavegameInfo* info) {
  if (extras::again) return;  // zUtilities does it with the right name
  setInfo(manager, edx, slot, info);
  if (job && !worker) launchLast();
  SetEvent(rest);  // a savegame from the menu ends here
}
}

void compose(const World& world, blocks::Bytes& out) { blocks::compose(blocks::snapshot, world, out); }

bool begin(World&& world, const zSTRING& path) {
  if (!job || worker) return false;
  // Every object is written once, and a reference is longer than what the first one in its place adds.
  if (!job->out.reserve(Word(world.head.size()) + blocks::bytes.size() + 4 * Word(world.nodes.size()) + 4096)) return false;
  job->path = fileOf(path);
  job->world = std::move(world);
  if (launch()) return true;
  job->path.clear();
  job->out.release();
  return false;
}

std::string folderOf(int slot) { return folderOf(gameMan->savegameManager, slot); }
std::string saved(const zSTRING& world) {
  const std::string name = const_cast<zSTRING&>(world).ToChar();
  const size_t begin = name.find_last_of("\\/") + 1;
  return name.substr(begin, name.find_last_of('.') - begin) + ".SAV";
}
void expect(int slot, const zSTRING& world) {
  join();
  safe = false;
  lastFolder = folderOf(slot);
  lastWorld = saved(world);
  lastFiles.clear();
}
void written() {
  if (!job) lastFiles = look();
}
bool unchanged() {
  if (!lastFiles.empty() && look() == lastFiles) return true;
  log("the files in this slot are not the ones we know any more");
  return false;
}
// They name a character by its place among all that were read, and a fast load reads only a few.
bool triggers(int slot) {
  const std::string file = content(folderOf(slot) + "\\TRIGGERS.SAV"), count = "TriggersNum=int:";
  const size_t found = file.find(count);
  if (found == std::string::npos || !std::atoi(file.c_str() + found + count.size())) return false;
  log("this savegame has trigger scripts, the engine loads it");
  return true;
}
void join() {
  if (job && !worker) launchLast();
  if (!worker) return;
  const double start = now();
  SetEvent(rest);
  SetThreadPriority(worker->native_handle(), THREAD_PRIORITY_NORMAL);
  worker->join();
  delete worker;
  worker = nullptr;
  job.reset();
  if (now() - start > 1) log("waited %.1f ms for the savegame", now() - start);
}

// The engine closes these only when the words end, so they stood in the place of the savegame for some seconds.
void hush() {
  if (!ogame) return;
  for (int i : { oCGame::GAME_VIEW_CONVERSATION, oCGame::GAME_VIEW_AMBIENT, oCGame::GAME_VIEW_CINEMA, oCGame::GAME_VIEW_NOISE }) {
    zCView* const view = ogame->array_view[i];
    if (!view || !(view->isOpen || view->continueOpen || view->continueClose)) continue;
    view->Close();
    view->timeClose = 2;  // at once and not smaller with every frame
    view->UpdateClose();
  }
  if (page())
    for (auto* n = page()->textLines.next; n; n = n->next)
      if (n->data->timed) n->data->timer = 0;
}
bool busy() { return job != nullptr; }
void announce() {
  if (safe.exchange(false)) SaveNotice_Done();
}
bool frame() {
  if (job && !worker) launchLast();
  if (worker) SetEvent(rest);
  if (!failed.exchange(false)) return true;
  PreviousSave_ShowFailed(true);
  return false;
}

bool hook() {
  const unsigned char loop[] = { 0x68, 0x00, 0xFA, 0x00, 0x00 },
                      none[] = { 0x83, 0xC4, 0x10, 0x83, 0xFD, 0xFF, 0x89, 0x44, 0x24, 0x14, 0x0F, 0x84, 0xBD, 0x00, 0x00, 0x00 };
  if (!same(0x0044893E, loop, 5) || !same(0x00448948, none, 16)) {
    log("copying a savegame belongs to somebody else");
    return false;
  }
  for (Word site : { 0x006C5374u, 0x0042A5F0u, 0x006C5884u, 0x00448931u })
    if (at<unsigned char>(reinterpret_cast<void*>(site), 0) != 0xE8) {
      log("the call at %08X belongs to somebody else", site);
      return false;
    }
  const unsigned char close[] = { 0xFF, 0x92, 0xE0, 0x00, 0x00, 0x00 };
  if (at<unsigned char>(reinterpret_cast<void*>(0x006C5957), 0) != 0xE8 && !same(0x006C5957, close, 6)) {
    log("closing SAVEDAT.SAV belongs to somebody else");
    return false;
  }
  rest = CreateEventA(nullptr, TRUE, FALSE, nullptr);
  if (!rest) return false;
  firstFile = reinterpret_cast<First>(call(0x00448931, reinterpret_cast<void*>(&findFirst)));
  copy = reinterpret_cast<Copy>(call(0x006C5374, reinterpret_cast<void*>(&copyFromCurrent)));
  setInfo = reinterpret_cast<Set>(call(0x0042A5F0, reinterpret_cast<void*>(&writeInfo)));
  create = reinterpret_cast<Create>(call(0x006C5884, reinterpret_cast<void*>(&createScripts)));
  closeArchive = reinterpret_cast<void(__fastcall*)(zCArchiver*)>(call(0x006C5957, reinterpret_cast<void*>(&closeScripts)));
  const unsigned char nothing = 0x90;
  write(0x006C595C, &nothing, 1);
  return true;
}
}
