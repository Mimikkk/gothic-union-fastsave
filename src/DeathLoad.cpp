// zFastSaveLoad - DeathLoad: after the player has died, one key loads the newest save.
//
//   space   loads the save that is shown      right   the save before it      left   back to the newest one
//
// The list comes from the files on the disk: a save written by the clone (BackgroundSave.cpp) is not in the list of the engine.
// While the player lives none of these keys is looked at.

#include <Windows.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "Common.h"
#include "Diag.h"
#include "SignFont.h"

namespace GOTHIC_ENGINE {

bool g_deathLoad = true;

static const DWORD kAfterDeath = 1200, kFadeIn = 500;

struct Save { int slot = 0; long long when = 0; std::string line; };
static std::vector<Save> g_saves;
static size_t g_chosen = 0;
static DWORD g_diedAt = 0;
static bool g_dead = false;
static zCView* g_deathView = nullptr;
static int g_testKey = 0;

void DeathLoad_TestKey(int key) { g_testKey = key; }

// SAVEINFO.SAV is text: "date 28.12.2026 2:5:2" in its head, and "Title=string:NAME"
static bool ReadInfo(const std::string& path, Save& out) {
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return false;
  char line[512];
  int d = 0, m = 0, y = 0, h = 0, n = 0, s = 0;
  std::string title;
  bool known = false, titled = false;
  while (fgets(line, sizeof(line), f) && !titled) {
    line[strcspn(line, "\r\n")] = 0;
    if (!known && sscanf(line, "date %d.%d.%d %d:%d:%d", &d, &m, &y, &h, &n, &s) == 6) known = true;
    if (const char* t = strstr(line, "Title=string:")) { title = t + 13; titled = true; }
  }
  fclose(f);
  if (!known || !titled) return false;
  out.when = ((((y * 12LL + m) * 31 + d) * 24 + h) * 60 + n) * 60 + s;
  char at[32];
  _snprintf(at, sizeof(at), "%02d.%02d %02d:%02d", d, m, h, n);
  at[sizeof(at) - 1] = 0;
  out.line = at;
  // the game writes --- for a save without a name
  const size_t from = title.find_first_not_of(" \t"), to = title.find_last_not_of(" \t");
  title = from == std::string::npos ? "" : title.substr(from, to - from + 1);
  if (title.find_first_not_of("-") != std::string::npos) out.line += " - " + title.substr(0, 60);
  return true;
}

static void ReadList() {
  BackgroundSave_Wait();
  g_saves.clear();
  g_chosen = 0;
  if (!zoptions) return;
  char exe[MAX_PATH] = {};
  GetModuleFileNameA(nullptr, exe, MAX_PATH);
  std::string root = exe;
  for (int i = 0; i < 2; i++) root = root.substr(0, root.find_last_of("/\\"));
  const char* folder = zoptions->GetDirString(DIR_SAVEGAMES).ToChar();
  const std::string saves = root + "\\" + (folder ? folder : "") + "\\";
  for (int slot = 0; slot < 100; slot++) {
    Save s;
    s.slot = slot;
    if (ReadInfo(saves + (slot ? "savegame" + std::to_string(slot) : std::string("quicksave")) + "\\SAVEINFO.SAV", s)) g_saves.push_back(s);
  }
  std::stable_sort(g_saves.begin(), g_saves.end(), [](const Save& a, const Save& b) { return a.when > b.when; });
  Diag::Log("the player died: %u saves, the newest is slot %d (%s)", (unsigned)g_saves.size(), g_saves.empty() ? -1 : g_saves[0].slot, g_saves.empty() ? "" : g_saves[0].line.c_str());
}

// only a key that goes down now counts, not one that is still held from the fight
static bool Pressed(int key) {
  static bool held[256];
  static bool known[256];
  if (g_testKey == key) { g_testKey = 0; return true; }
  DWORD process = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &process);
  const bool down = process == GetCurrentProcessId() && (GetAsyncKeyState(key) & 0x8000) != 0;
  const bool now = down && !held[key] && known[key];
  held[key] = down;
  known[key] = true;
  return now;
}

// one line that looks like the signs for loading and saving: "Load - time - name >". The arrows are only there when they lead somewhere
static void Show(DWORD age) {
  if (!g_deathView && screen) {
    g_deathView = new zCView(0, 0, 8192, 8192);
    g_deathView->SetFont(kSignFontName);
    screen->InsertItem(g_deathView);
  }
  if (!g_deathView) return;
  g_deathView->ClrPrintwin();
  zSTRING text(((SaveNotice_Polish() ? "Wczytaj - " : "Load - ") + g_saves[g_chosen].line).c_str()), older(">"), newest("<"), gap("  ");
  const int alpha = age < kFadeIn ? (int)(255 * age / kFadeIn) : 255, y = 6600;
  g_deathView->SetFontColor(zCOLOR(255, 225, 170, (unsigned char)alpha));
  // the text stays in the middle, whatever arrows there are
  g_deathView->SetFont(kSignFontName);
  const int wide = g_deathView->FontSize(text), x = 4096 - wide / 2, space = g_deathView->FontSize(gap), middle = y + g_deathView->FontY() / 2;
  g_deathView->Print(x, y, text);
  // arrows of the small font can hardly be seen
  g_deathView->SetFont("FONT_OLD_20_WHITE_HI.TGA");
  const int top = middle - g_deathView->FontY() / 2;
  if (g_chosen + 1 < g_saves.size()) g_deathView->Print(x + wide + space, top, older);
  if (g_chosen) g_deathView->Print(x - space - g_deathView->FontSize(newest), top, newest);
}

void DeathLoad_OnFrame() {
  if (InClone() || InSession()) return;
  oCNpc* const player = oCNpc::player;
  const bool dead = g_deathLoad && player && gameMan && player->IsDead();
  if (!dead) {
    if (g_dead && g_deathView) g_deathView->ClrPrintwin();
    g_dead = false;
    return;
  }
  const DWORD now = GetTickCount();
  if (!g_dead) { g_dead = true; g_diedAt = now; g_saves.clear(); return; }
  if (now - g_diedAt < kAfterDeath) return;
  static DWORD listed = 0;
  if (listed != g_diedAt) { listed = g_diedAt; ReadList(); }
  if (g_saves.empty()) return;
  // the game may have opened its menu
  if (zCMenu::GetActive()) { if (g_deathView) g_deathView->ClrPrintwin(); return; }
  const bool space = Pressed(VK_SPACE), right = Pressed(VK_RIGHT), left = Pressed(VK_LEFT);
  if (right && g_chosen + 1 < g_saves.size()) g_chosen++;
  if (left) g_chosen = 0;
  if (space) {
    const Save s = g_saves[g_chosen];
    Diag::Log("DeathLoad: slot %d (%s)", s.slot, s.line.c_str());
    if (g_deathView) g_deathView->ClrPrintwin();
    g_dead = false;
    gameMan->Read_Savegame(s.slot);
    return;
  }
  Show(now - g_diedAt - kAfterDeath);
}

} // namespace GOTHIC_ENGINE
