// quicktest.exe loads this library into the test copy before the game's first line and gives orders through a pipe, one line each.
// An order runs between two frames, where the engine takes its own messages. Orders with ';' between them run at the same moment.
#include "lab.hpp"
#include "state.hpp"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <psapi.h>

using namespace Gothic_II_Addon;

namespace lab {
std::string results;

double now() {
  LARGE_INTEGER t, f;
  QueryPerformanceCounter(&t);
  QueryPerformanceFrequency(&f);
  return 1000.0 * t.QuadPart / f.QuadPart;
}
std::string text(const char* format, ...) {
  char out[600];
  va_list args;
  va_start(args, format);
  std::vsnprintf(out, sizeof(out), format, args);
  va_end(args);
  return out;
}
void note(const std::string& line) {
  static FILE* out = [] {
    char path[MAX_PATH]{};
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    return _fsopen((std::string(path, std::strrchr(path, '\\') + 1) + "quicklab.log").c_str(), "w", _SH_DENYNO);
  }();
  if (!out) return;
  std::fprintf(out, "%s\n", line.c_str());
  std::fflush(out);
}

namespace {
int firstSlot = -1;

// The longest pause between two frames, and the first frame after it.
namespace frames {
constexpr Word Slot = 0x0083C29C;  // oCGame::Render in the table of oCGame
using Render = void(__fastcall*)(void*, int);
Render render;
double last, gap, next, image;
unsigned count, loading, empty;  // loading: pictures with the loading screen in them. empty: without the world
using RenderViews = void(__fastcall*)(zCView*, int);
RenderViews renderViews;
void __fastcall drawViews(zCView* view, int edx) {
  if (view == screen && ogame && ogame->load_screen) ++loading;
  renderViews(view, edx);
}
void countLoading() {  // zCView::Render in the table of the screen
  auto* const place = reinterpret_cast<RenderViews*>(*reinterpret_cast<Word*>(screen) + 0x2C);
  DWORD old;
  VirtualProtect(place, 4, PAGE_READWRITE, &old);
  renderViews = *place;
  *place = &drawViews;
  VirtualProtect(place, 4, old, &old);
}
void __fastcall draw(void* game, int edx) {
  const double t = now();
  if (last && t - last > gap) gap = t - last, next = image = 0;
  else if (gap && !next) next = t;
  last = t;
  ++count;
  ++drawn;
  zCWorld* const world = ogame->GetGameWorld();
  const int pictures = world ? world->masterFrameCtr : 0;
  render(game, edx);
  if (world && world->masterFrameCtr == pictures) ++empty;
  if (gap && !image && !at<int>(game, 0x144)) image = now();  // while that is set, the engine leaves the picture black after a load
}
void start() {
  DWORD old;
  VirtualProtect(reinterpret_cast<void*>(Slot), 4, PAGE_READWRITE, &old);
  render = *reinterpret_cast<Render*>(Slot);
  *reinterpret_cast<Render*>(Slot) = &draw;
  VirtualProtect(reinterpret_cast<void*>(Slot), 4, old, &old);
  countLoading();
}
std::string take() {
  const std::string out =
      text("OK n=%u gap=%.1f next=%.1f image=%.1f loading=%u empty=%u open=%d", count, gap, next, image, loading, empty, ogame && ogame->load_screen);
  count = loading = empty = 0;
  last = gap = next = image = 0;
  return out;
}
}

// -nomenu starts a new game; the first load becomes one of a savegame instead.
using Load = void(__fastcall*)(void*, int, int, const zSTRING&);
const Load loadGame = reinterpret_cast<Load>(0x006C65A0);
int firstNumber;
std::string firstWorld, firstDump;
void __fastcall startGame(void* game, int edx, int number, const zSTRING& world) {
  const int slot = firstSlot;
  firstNumber = number;
  firstWorld = world.ToChar();
  at<void*>(gameMan, 0x78) = nullptr;  // the player of films: nobody watches, and a new game begins with one
  firstSlot = -1;
  if (slot < 0) return loadGame(game, edx, number, world);
  call<void, int>(0x0042A040, gameMan, slot);  // CGameManager::Read_Savegame
  if (!firstDump.empty()) state::write(results + firstDump + ".txt");
}

// What the menu does for "new game", from 00429B34 on.
std::string newGame() {
  void* game = at<void*>(gameMan, 0xC);
  call<int>(0x00439670, at<void*>(gameMan, 0x24));  // oCSavegameManager::ClearCurrent
  call<void, int>(at(at<void*>(game, 0), 0x80), game, 0);
  at<int>(gameMan, 0x18) = 0;
  loadGame(game, 0, firstNumber, zSTRING(firstWorld.c_str()));
  at<int>(gameMan, 0x90) = 0;
  return "OK map=" + firstWorld;
}

// What the screen says right now, for a player to read.
// What the player can read. zCView::Blit leaves out what is printed into the screen itself, so that does not count.
std::string messages() {
  std::string out = "OK text=", places = " lines=";  // place, end, time that is left
  for (zCView* view = screen->childs.root; view; view = view->next)
    for (auto* n = view->isOpen ? view->textLines.next : nullptr; n; n = n->next) {
      out += std::string(n->data->text.ToChar()) + "/";
      places += text("%d,%d,%d,%.0f/", view->vposx + n->data->posx, view->vposy + n->data->posy, view->vposx + n->data->posx + view->FontSize(n->data->text),
                     n->data->timer);
    }
  for (char& c : out)
    if (c == ' ' && &c > &out[2]) c = '_';
  return out + places;
}

// As when somebody nearby talks, oCNpc::EV_PlaySound, and a script prints. The engine shows both for so many ms.
std::string speak(int time) {
  zCOLOR white(255, 255, 255);
  ogame->array_view[oCGame::GAME_VIEW_NOISE]->DialogMessageCXY(zSTRING("Somebody"), zSTRING("heard before the load"), float(time), white);
  ogame->array_view[oCGame::GAME_VIEW_SCREEN]->PrintTimed(1000, 1000, zSTRING("printed before the load"), float(time), nullptr);
  return "OK";
}

// In MB: what the game uses, the addresses that are free, and the largest piece of them.
std::string memory() {
  PROCESS_MEMORY_COUNTERS_EX used{};
  GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&used), sizeof(used));
  double free = 0, largest = 0;
  MEMORY_BASIC_INFORMATION m;
  for (const char* p = nullptr; VirtualQuery(p, &m, sizeof(m)) == sizeof(m);) {
    if (m.State == MEM_FREE) free += double(m.RegionSize), largest = (std::max)(largest, double(m.RegionSize));
    const char* next = static_cast<const char*>(m.BaseAddress) + m.RegionSize;
    if (next <= p) break;
    p = next;
  }
  return text("OK private=%.1f free=%.1f largest=%.1f ", used.PrivateUsage / 1048576.0, free / 1048576, largest / 1048576) + strays();
}

std::string where() {
  int hour = 0, minute = 0, menu = 0, day = 0;
  ogame->GetTime(day, hour, minute);
  const int allowed = call<int, int&>(0x0042AAF0, gameMan, menu);  // CGameManager::MenuEnabled: may the player save now?
  auto& talks = oCInformationManager::GetInformationManager();
  std::string world = ogame->GetGameWorld()->worldFilename.ToChar();
  world = world.substr(world.find_last_of("\\/") + 1);
  const zVEC3 p = player->GetPositionWorld();
  const bool choice = talks.IsWaitingForSelection && talks.DlgChoice && !talks.IsDone;
  // Union has to have loaded the plugin, and GD3D11 is a ddraw.dll that does not come from Windows.
  char draw[MAX_PATH]{}, windows[MAX_PATH]{};
  GetModuleFileNameA(GetModuleHandleA("ddraw.dll"), draw, MAX_PATH);
  GetWindowsDirectoryA(windows, MAX_PATH);
  return text("OK mode=%d bag=%d state=%d plugin=%d gd3d11=%d d3d12=%d ", oCNpc::game_mode, player->inventory2.IsOpen(), player->GetBodyState(),
              plugin() != nullptr, _strnicmp(draw, windows, std::strlen(windows)) != 0, GetModuleHandleA("d3d12.dll") != nullptr) +
         text("world=%s day=%d time=%d:%02d hp=%d save=%d talk=%d choices=%d x=%.1f y=%.1f z=%.1f ", world.substr(0, world.find('.')).c_str(), day, hour,
              minute, player->attribute[0], menu && allowed, !talks.IsDone, choice ? at<int>(talks.DlgChoice, 0x104) : 0, p[0], p[1], p[2]) +
         saveOrder("counts", "");
}

std::string run(const std::string& line) {
  const size_t space = line.find(' ');
  const std::string name = line.substr(0, space), rest = space == std::string::npos ? "" : line.substr(space + 1);
  const int number = std::atoi(rest.c_str());
  if (name == "where") return where();
  if (name == "frames") return frames::take();
  if (name == "check") return checkLists();
  if (name == "beam") {
    zSTRING point(rest.c_str());
    return player->BeamTo(point) ? "OK" : "ERR no such place";
  }
  if (name == "time") {
    int hour = 0, minute = 0;
    sscanf_s(rest.c_str(), "%d %d", &hour, &minute);
    ogame->SetTime(ogame->GetWorldTimer()->GetDay(), hour, minute);
    return "OK";
  }
  if (name == "level") {
    const size_t comma = rest.find(',');
    ogame->TriggerChangeLevel(zSTRING(rest.substr(0, comma).c_str()), zSTRING(rest.substr(comma + 1).c_str()));
    return "OK";
  }
  if (name == "endtalk") {  // the engine never ends a talk that a load has cut off, and then it takes no Quicksave
    auto& talks = oCInformationManager::GetInformationManager();
    if (!player->talkOther) talks.IsDone = 1;
    if (oCNpc::game_mode == NPC_GAME_STEAL) player->CloseSteal();  // an answer opened somebody's pockets
    if (oCNpc::game_mode == NPC_GAME_PLUNDER) player->CloseDeadNpc();
    if (player->inventory2.IsOpen()) player->CloseInventory();
    return "OK";
  }
  if (name == "mess" || name == "death") return mess(number, name == "death");
  if (name == "chaos") return chaos(number);
  if (name == "knock") return knockOut();
  if (name == "clubs") return clubs();
  if (name == "strays") return "OK " + strays();
  if (name == "name") return nameHero();
  if (name == "flames") return flames();
  if (name == "wake") return wake();
  if (name == "doze") return oCSpawnManager::SetRemoveRange(5000), "OK";
  if (name == "lamps") return lamps(rest.find("burn") != std::string::npos, rest.find("use") != std::string::npos);
  if (name == "disk") return failDisk(rest.substr(0, rest.find(' ')), _atoi64(rest.c_str() + rest.find(' ') + 1));
  if (name == "nothreads") return refuseThreads(number != 0);
  if (name == "killclone") return killClone(number);
  if (name == "killgame") return TerminateProcess(GetCurrentProcess(), 99), "OK";
  if (name == "option") return option(rest);
  if (name == "sleep") return Sleep(number), "OK";
  if (name == "messages") return messages();
  if (name == "speak") return speak(number);
  if (name == "memory") return memory();
  if (name == "newgame") return newGame();
  if (name == "quit") {
    call<int>(0x00425780, gameMan);  // CGameManager::ExitGame
    return "OK";
  }
  const std::string answer = saveOrder(name, rest);
  return answer.empty() ? scene(name, number) : answer;
}

std::string order, answer;
HANDLE done;
volatile bool waiting;

bool playable() { return ogame && player && ogame->GetGameWorld() && !ogame->inLoadSaveGame && !ogame->inLevelChange; }

void CALLBACK tick(HWND, UINT, UINT_PTR, DWORD) {
  static bool busy, ready;
  static double since;
  if (busy || !playable()) return;  // loading takes messages too
  if (!since) since = now();
  if (!waiting || now() - since < 1000) return;  // the plugin starts in the first frame, and has to do that by itself
  busy = true;
  if (!ready) {
    ready = true;
    frames::start();
    takeKeyboard();
    hookSaves();
    // The engine hands Quicksave and Quickload to CGameManager only while its window is the active one.
    SendMessageA(*reinterpret_cast<HWND*>(0x008D422C), WM_ACTIVATEAPP, TRUE, 0);
  }
  answer.clear();
  for (size_t from = 0; from < order.size();) {
    size_t to = order.find(';', from);
    if (to == std::string::npos) to = order.size();
    std::string one;
    // Windows swallows what leaves a timer, and then the game goes on as if nothing had happened.
    try {
      one = run(order.substr(from, to - from));
    } catch (const std::exception& e) { one = std::string("ERR it threw ") + e.what(); } catch (...) {
      one = "ERR it threw something";
    }
    answer += (answer.empty() ? "" : " | ") + one;
    if (one.compare(0, 2, "OK")) break;
    from = order.find_first_not_of("; ", to);
  }
  busy = false;
  waiting = false;
  SetEvent(done);
}

DWORD WINAPI talk(void* name) {
  const HANDLE pipe = CreateFileA(static_cast<const char*>(name), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  std::string line;
  char c;
  for (DWORD n; ReadFile(pipe, &c, 1, &n, nullptr) && n;) {
    if (c != '\n') {
      line += c;
      continue;
    }
    std::string reply;
    if (!line.compare(0, 5, "keys ")) reply = press(line.substr(5));
    else {
      order = line;
      waiting = true;
      WaitForSingleObject(done, INFINITE);
      reply = answer;
    }
    reply += '\n';
    WriteFile(pipe, reply.data(), DWORD(reply.size()), &n, nullptr);
    line.clear();
  }
  return 0;
}

std::string setting(const char* name) {
  char out[MAX_PATH]{};
  GetEnvironmentVariableA(name, out, sizeof(out));
  return out;
}
}
}

BOOL WINAPI DllMain(HINSTANCE, DWORD why, void*) {
  using namespace lab;
  static std::string pipe;
  if (why != DLL_PROCESS_ATTACH) return TRUE;
  if ((pipe = setting("QUICKLAB_PIPE")).empty()) {
    if (setting("QUICKLAB_QUIET").empty()) return TRUE;
    // A script of tests\ plays, and only the plugin gives orders.
    if (!setting("QUICKLAB_SHARED").empty()) hideWindows();
    ownLock();
    mute();
    leaveClipboard();
    return TRUE;
  }
  results = setting("QUICKLAB_RESULTS") + "\\";
  firstSlot = std::atoi(setting("QUICKLAB_SLOT").c_str());
  firstDump = setting("QUICKLAB_FIRST");
  if (!setting("QUICKLAB_SHARED").empty()) hideWindows();
  catchCrashes();
  ownLock();
  mute();
  leaveClipboard();
  // No hooks of Union before the game runs: from the first one on it reads every new library, and dxcompiler.dll of D3D12 crashes it.
  const int away = reinterpret_cast<int>(&startGame) - 0x00429BF9;  // the only call of oCGame::LoadGame
  patch(reinterpret_cast<void*>(0x00429BF5), &away, sizeof(away));
  done = CreateEventA(nullptr, FALSE, FALSE, nullptr);
  CloseHandle(CreateThread(nullptr, 0, talk, const_cast<char*>(pipe.c_str()), 0, nullptr));
  SetTimer(nullptr, 0, 15, tick);
  return TRUE;
}
