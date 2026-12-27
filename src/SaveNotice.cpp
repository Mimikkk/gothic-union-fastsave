// zFastSaveLoad - a small sign in the corner while a save is written, instead of a frozen screen.
//
// A ring of dots turns while the clone works (see BackgroundSave.cpp). "Game saved" only appears after the clone has reported
// that the save is complete, or after the normal save that replaces a failed one.
// The dots and the text use the font of the game, so no texture has to be installed.

#include <Windows.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include <cmath>
#include "Common.h"
#include "Diag.h"
#include "SignFont.h"

namespace GOTHIC_ENGINE {

bool g_saveNotice = true;

static const DWORD kLeastTurning = 900, kSavedFor = 2200, kFade = 600;


static enum { N_NONE, N_SAVING, N_SAVED } g_state = N_NONE;
static DWORD g_since = 0;
static bool g_finished = false;
static zCView* g_view = nullptr;

// code page 1250, like all texts of the game
static bool Polish();
bool SaveNotice_Polish() { return Polish(); }
// "Doświadczenie +" in the Polish scripts of both Gothics. Archolos is in English with a package of its own for Polish.
static bool PolishScripts() {
  if (!parser) return false;
  for (const char* name : { "PRINT_XPGAINED", "NAME_XPGAINED" }) {
    zCPar_Symbol* s = parser->GetSymbol(zSTRING(name));
    if (s && s->type == zPAR_TYPE_STRING && s->stringdata && s->stringdata->ToChar() && strstr(s->stringdata->ToChar(), "wiadczenie")) return true;
  }
  return false;
}
static bool Polish() {
  static const bool archolos = [] {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string s = exe;
    for (int i = 0; i < 2; i++) s = s.substr(0, s.find_last_of("/\\"));
    return GetFileAttributesA((s + "/Data/KM_LocalizationPL.mod").c_str()) != INVALID_FILE_ATTRIBUTES;
  }();
  // the first question comes when a game is loaded: the scripts are there
  static const bool scripts = PolishScripts();
  return archolos || scripts;
}

void SaveNotice_Begin() { g_state = N_SAVING; g_since = GetTickCount(); g_finished = false; }
void SaveNotice_Done() { if (g_state == N_SAVING) g_finished = true; }

// for a new world, and so that the sign is not on the picture of the next save
void SaveNotice_Hide() {
  g_state = N_NONE;
  if (g_view) g_view->ClrPrintwin();
}

static void Dot(int x, int y, const char* text, int light, int alpha) {
  g_view->SetFontColor(zCOLOR((unsigned char)(255 * light / 255), (unsigned char)(225 * light / 255), (unsigned char)(170 * light / 255), (unsigned char)alpha));
  g_view->Print(x, y, text);
}

void SaveNotice_OnFrame() {
  if (g_state == N_NONE || !screen || InSession()) return;
  if (!g_saveNotice) { g_state = N_NONE; return; }
  const DWORD now = GetTickCount();
  if (g_state == N_SAVING && g_finished && now - g_since >= kLeastTurning) { g_state = N_SAVED; g_since = now; }
  const DWORD age = now - g_since;
  if (g_state == N_SAVED && age >= kSavedFor) { SaveNotice_Hide(); return; }
  if (!SaveNotice_View()) return;
  g_view->ClrPrintwin();
  int alpha = 255;
  if (g_state == N_SAVED && age > kSavedFor - kFade) alpha = (int)(255 * (kSavedFor - age) / kFade);
  if (g_state == N_SAVING && age < 200) alpha = (int)(255 * age / 200);

  const char* text = g_state == N_SAVING ? (Polish() ? "Zapisywanie..." : "Saving...") : (Polish() ? "Gra zapisana" : "Game saved");
  zSTRING line(text);
  const int width = g_view->FontSize(line);
  Dot(kSignRight - width, kSignTop, text, 255, alpha);
  if (g_state != N_SAVING) return;

  // 8192 units are the whole screen in both directions
  const int xdim = zrenderer ? zrenderer->vid_xdim : 0, ydim = zrenderer ? zrenderer->vid_ydim : 0;
  SignFont f;
  if (xdim <= 0 || !SignFont_Read(g_view, ydim, f)) return;
  const float ux = 8192.0f / xdim, uy = 8192.0f / ydim, turn = (now % 1000) / 1000.0f * kRingDots;
  for (int i = 0; i < kRingDots; i++) {
    const float angle = i * 6.2831853f / kRingDots;
    // the dot at the front of the turn is the brightest, the ones behind it fade away
    float behind = turn - i;
    if (behind < 0) behind += kRingDots;
    const int light = 40 + (int)(215 * (1.0f - behind / kRingDots));
    const float x = sinf(angle) * RingRadius(f) - RingDistance(f) - f.dotX, y = RingMiddle(f) - cosf(angle) * RingRadius(f) - f.dotY;
    Dot(kSignRight - width + (int)(x * ux), kSignTop + (int)(y * uy), ".", light, alpha * light / 255);
  }
}

// also for LoadNotice.cpp, which draws the same letters
zCView* SaveNotice_View() {
  if (!g_view && screen) {
    g_view = new zCView(0, 0, 8192, 8192);
    g_view->SetFont(kSignFontName);
    screen->InsertItem(g_view);
  }
  return g_view;
}

} // namespace GOTHIC_ENGINE
