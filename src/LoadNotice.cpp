// zFastSaveLoad - LoadNotice: no loading screen. The last picture of the game stays, with a small sign in the corner.
//
// While a save is loaded the main thread is busy and cannot draw. The sign is a small transparent window of its own, drawn by
// its own thread, so it turns smoothly all the time. It never gets the focus, and clicks go through it.
// In exclusive full screen no other window can be seen: then the normal loading screen is used.

#include <Windows.h>
#include <shellapi.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include <cmath>
#include <vector>
#include "Common.h"
#include "Diag.h"
#include "SignFont.h"

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "shell32.lib")

namespace GOTHIC_ENGINE {

bool g_loadNotice = true;

static HANDLE g_thread = nullptr, g_wake = nullptr;
// 0 = hidden, 1 = loading, 3 = the load is over, but the first pictures still take long: looks like 1, 2 = loaded
static volatile LONG g_show = 0;

// Everything that the thread needs. It is made by the game and never changed afterwards
struct Look {
  SignFont font;
  // "Loading...", "Loaded", "."
  Picture text[2], dot;
  int x = 0, y = 0, w = 0, h = 0;  // the window
  int right = 0, top = 0;          // of the text in it
  bool SameAs(const Look& o) const { return x == o.x && y == o.y && w == o.w && h == o.h && text[0].argb == o.text[0].argb && text[1].argb == o.text[1].argb; }
};
static Look* volatile g_look = nullptr;

struct Canvas {
  int w = 0, h = 0;
  HDC dc = nullptr;
  HBITMAP bitmap = nullptr;
  unsigned* pixels = nullptr;
  bool Create(int width, int height) {
    w = width;
    h = height;
    dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&pixels, nullptr, 0);
    if (!dc || !bitmap) return false;
    SelectObject(dc, bitmap);
    return true;
  }
  ~Canvas() {
    if (dc) DeleteDC(dc);
    if (bitmap) DeleteObject(bitmap);
  }
};

// The window wants colors that are multiplied by their opacity. Color of the text as in SaveNotice.cpp
static void Put(Canvas& c, const Picture& p, float left, float top, float light, float strength) {
  const int x0 = (int)floorf(left + 0.5f), y0 = (int)floorf(top + 0.5f);
  for (int y = 0; y < p.h; y++)
    for (int x = 0; x < p.w; x++) {
      const int tx = x0 + x, ty = y0 + y;
      const unsigned v = p.argb[(size_t)y * p.w + x];
      if (!(v >> 24) || tx < 0 || ty < 0 || tx >= c.w || ty >= c.h) continue;
      const float a = (v >> 24) / 255.0f * strength;
      unsigned& to = c.pixels[(size_t)ty * c.w + tx];
      const float color[4] = { (v & 255) * light * 170 / 255 * a, (v >> 8 & 255) * light * 225 / 255 * a, (v >> 16 & 255) * light * a, 255 * a };
      unsigned r = 0;
      for (int k = 0; k < 4; k++) r |= (unsigned)(color[k] + (to >> k * 8 & 255) * (1 - a)) << k * 8;
      to = r;
    }
}

static void Draw(Canvas& c, const Look& l, bool loaded, float turn, float strength) {
  memset(c.pixels, 0, (size_t)c.w * c.h * 4);
  const Picture& text = l.text[loaded ? 1 : 0];
  const float left = (float)(l.right - text.w);
  Put(c, text, left, (float)l.top, 1, strength);
  if (loaded) return;
  for (int i = 0; i < kRingDots; i++) {
    float behind = turn * kRingDots - i;
    if (behind < 0) behind += kRingDots;
    const float angle = i * 6.2831853f / kRingDots, light = (40 + 215 * (1 - behind / kRingDots)) / 255;
    Put(c, l.dot, left - RingDistance(l.font) + sinf(angle) * RingRadius(l.font) - l.font.dotX,
        l.top + RingMiddle(l.font) - cosf(angle) * RingRadius(l.font) - l.font.dotY, light, strength * light);
  }
}

static DWORD WINAPI NoticeThread(void*) {
  WNDCLASSA wc{};
  wc.lpfnWndProc = DefWindowProcA;
  wc.hInstance = GetModuleHandleA(nullptr);
  wc.lpszClassName = "zFastSaveLoadNotice";
  RegisterClassA(&wc);
  HWND window = nullptr;
  Canvas* canvas = nullptr;
  Look* look = nullptr;
  for (;;) {
    if (!g_show) {
      if (window) {
        DestroyWindow(window);
        window = nullptr;
      }
      delete canvas;
      canvas = nullptr;
      WaitForSingleObject(g_wake, INFINITE);
      continue;
    }
    // another size of the picture
    if (window && look != g_look) {
      DestroyWindow(window);
      window = nullptr;
      delete canvas;
      canvas = nullptr;
    }
    if (!window) {
      look = g_look;
      canvas = new Canvas();
      if (!canvas->Create(look->w, look->h)) {
        InterlockedExchange(&g_show, 0);
        continue;
      }
      window = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, "", WS_POPUP, look->x,
                               look->y, look->w, look->h, nullptr, nullptr, wc.hInstance, nullptr);
      if (!window) {
        InterlockedExchange(&g_show, 0);
        continue;
      }
    }
    const DWORD begin = GetTickCount();
    DWORD loadedAt = 0, overAt = 0;
    bool visible = false;
    while (g_show && look == g_look) {
      MSG m;
      while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
      const DWORD now = GetTickCount();
      if (g_show != 3) overAt = 0;
      else if (!overAt) overAt = now;
      else if (now - overAt > 5000) InterlockedCompareExchange(&g_show, 2, 3);  // no picture comes, or the PC is slow
      const bool loaded = g_show == 2;
      if (loaded && !loadedAt) loadedAt = now;
      float strength = (now - begin) / 150.0f;
      if (loaded) {
        const DWORD age = now - loadedAt;
        if (age > 1400) {
          InterlockedCompareExchange(&g_show, 0, 2);
          break;
        }
        strength = age > 900 ? (1400 - age) / 500.0f : 1;
      }
      Draw(*canvas, *look, loaded, (now % 1000) / 1000.0f, strength > 1 ? 1 : strength);
      POINT from{ 0, 0 };
      SIZE size{ canvas->w, canvas->h };
      BLENDFUNCTION blend{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
      UpdateLayeredWindow(window, nullptr, nullptr, &size, canvas->dc, &from, 0, &blend, ULW_ALPHA);
      if (!visible) {
        visible = true;
        ShowWindow(window, SW_SHOWNOACTIVATE);
      }
      Sleep(15);
    }
  }
}

// a font of Windows, if the one of the game cannot be read
static Picture WindowsText(const wchar_t* text, int height) {
  Picture p;
  Canvas c;
  if (!c.Create(height * 12, height * 2)) return p;
  HFONT font = CreateFontW(-height * 3 / 4, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Palatino Linotype");
  HGDIOBJ before = SelectObject(c.dc, font);
  SetBkMode(c.dc, TRANSPARENT);
  SetTextColor(c.dc, RGB(255, 255, 255));
  SIZE size{};
  GetTextExtentPoint32W(c.dc, text, (int)wcslen(text), &size);
  TextOutW(c.dc, 0, 0, text, (int)wcslen(text));
  GdiFlush();
  p.w = size.cx < c.w ? size.cx : c.w;
  p.h = size.cy < c.h ? size.cy : c.h;
  for (int y = 0; y < p.h; y++)
    for (int x = 0; x < p.w; x++) p.argb.push_back((c.pixels[(size_t)y * c.w + x] & 255) << 24 | 0xFFFFFF);
  SelectObject(c.dc, before);
  DeleteObject(font);
  return p;
}

static Look* MakeLook(const POINT& corner, const RECT& r) {
  Look* l = new Look();
  if (!SignFont_Read(SaveNotice_View(), r.bottom, l->font)) {
    delete l;
    return nullptr;
  }
  const bool polish = SaveNotice_Polish();
  // code page 1250
  if (!SignFont_Text(polish ? "\xA3"
                              "adowanie..."
                            : "Loading...",
                     l->text[0]) ||
      !SignFont_Text(polish ? "Za\xB3"
                              "adowano"
                            : "Loaded",
                     l->text[1]) ||
      !SignFont_Text(".", l->dot)) {
    const int h = (int)l->font.height;
    l->text[0] = WindowsText(polish ? L"Ładowanie..." : L"Loading...", h);
    l->text[1] = WindowsText(polish ? L"Załadowano" : L"Loaded", h);
    l->dot = WindowsText(L".", h);
  }
  const int side = (int)(l->font.height * 1.5f), wide = l->text[0].w > l->text[1].w ? l->text[0].w : l->text[1].w;
  l->right = side + wide;
  l->top = (int)(l->font.height * 0.5f);
  l->w = l->right + 2;
  l->h = (int)(l->font.height * 2) + 2;
  l->x = corner.x + r.right * kSignRight / 8192 - l->right;
  l->y = corner.y + r.bottom * kSignTop / 8192 - l->top;
  return l;
}

// true = the sign is shown, and the loading screen is not needed
bool LoadNotice_Begin() {
  if (!g_loadNotice) return false;
  HWND game = SelfTest_Active() ? hWndApp : GetActiveWindow();  // tests run without the focus
  if (!game) game = GetForegroundWindow();
  DWORD pid = 0;
  if (!game || !GetWindowThreadProcessId(game, &pid) || pid != GetCurrentProcessId()) return false;
  QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
  if (SHQueryUserNotificationState(&state) == S_OK && state == QUNS_RUNNING_D3D_FULL_SCREEN) return false;
  RECT r{};
  if (!GetClientRect(game, &r) || r.bottom < 200) return false;
  POINT corner{ 0, 0 };
  ClientToScreen(game, &corner);
  Look* look = MakeLook(corner, r);
  if (!look) return false;
  // the thread may still use the old one: it stays in memory. That only happens when the size of the picture changes
  if (g_look && g_look->SameAs(*look)) delete look;
  else g_look = look;
  if (!g_thread) {
    g_wake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    g_thread = CreateThread(nullptr, 0, NoticeThread, nullptr, 0, nullptr);
    if (!g_thread) return false;
  }
  InterlockedExchange(&g_show, 1);
  SetEvent(g_wake);
  return true;
}

// The load is over. In the first pictures the engine and other plugins still read what they need, and nobody can play yet
static DWORD g_lastFrame = 0;
static int g_smooth = 0;
static DWORD g_over = 0;
void LoadNotice_Drawn() {
  g_over = GetTickCount();
  g_lastFrame = 0;
  g_smooth = 0;
  InterlockedCompareExchange(&g_show, 3, 1);
}

// after every picture
void LoadNotice_OnFrame() {
  if (g_show != 3) return;
  const DWORD now = GetTickCount(), before = g_lastFrame;
  g_lastFrame = now;
  if (!before) return;
  g_smooth = now - before < 70 ? g_smooth + 1 : 0;
  if (g_smooth >= 3 && InterlockedCompareExchange(&g_show, 2, 3) == 3)
    Diag::Log("the game runs smoothly %lu ms after the end of the load, and the sign says so", now - g_over);
}

}  // namespace GOTHIC_ENGINE
