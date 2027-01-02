// zFastSaveLoad - the letters of the game as pixels.
//
// The engine draws text with a texture and a table of widths. The sign for loading is drawn by another thread in a window of its own,
// so it needs the pixels: they come from the compiled texture of the font (NAME-C.TEX), the table from the engine.
//   file: "ZTEX", version, format, width, height, number of sizes, width and height of the original, color; then the smallest size first

#include <Windows.h>
#include <Union/Hook.h>
#include "DevOverride.h"
#include <ZenGin/zGothicAPI.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include "Common.h"
#include "Diag.h"
#include "SignFont.h"

namespace GOTHIC_ENGINE {

const char* const kSignFontName = "FONT_OLD_10_WHITE_HI.TGA";

static zCFont* g_font = nullptr;
static Picture g_letters;
static float g_scale = 1;

static unsigned From565(unsigned v) { return (v >> 11 & 31) * 255 / 31 << 16 | (v >> 5 & 63) * 255 / 63 << 8 | (v & 31) * 255 / 31; }
static unsigned Blend(unsigned a, unsigned b, int part, int of) {
  unsigned r = 0;
  for (int s = 0; s < 24; s += 8) r |= ((a >> s & 255) * (of - part) + (b >> s & 255) * part) / of << s;
  return r;
}

// one block of 4 x 4 pixels. kind: 1, 3 or 5
static void Block(const unsigned char* p, int kind, unsigned out[16]) {
  unsigned char alpha[16];
  memset(alpha, 255, sizeof(alpha));
  if (kind == 3)
    for (int i = 0; i < 16; i++) alpha[i] = (unsigned char)((p[i / 2] >> (i & 1) * 4 & 15) * 17);
  if (kind == 5) {
    unsigned char a[8] = { p[0], p[1] };
    for (int i = 2; i < 8; i++)
      a[i] = (unsigned char)(p[0] > p[1] ? ((8 - i) * p[0] + (i - 1) * p[1]) / 7 : i < 6 ? ((6 - i) * p[0] + (i - 1) * p[1]) / 5 : i == 6 ? 0 : 255);
    unsigned long long bits = 0;
    memcpy(&bits, p + 2, 6);
    for (int i = 0; i < 16; i++) alpha[i] = a[bits >> i * 3 & 7];
  }
  if (kind != 1) p += 8;
  const unsigned c0 = *(const unsigned short*)p, c1 = *(const unsigned short*)(p + 2), bits = *(const unsigned*)(p + 4);
  const unsigned a = From565(c0), b = From565(c1);
  const bool four = kind != 1 || c0 > c1;
  const unsigned color[4] = { a, b, four ? Blend(a, b, 1, 3) : Blend(a, b, 1, 2), four ? Blend(a, b, 2, 3) : 0 };
  for (int i = 0; i < 16; i++) {
    const int n = bits >> i * 2 & 3;
    out[i] = color[n] | (unsigned)(n == 3 && !four ? 0 : alpha[i]) << 24;
  }
}

static bool ReadTexture(const std::string& name, Picture& out) {
  zSTRING path(("\\_WORK\\DATA\\TEXTURES\\_COMPILED\\" + name).c_str());
  zFILE* f = zfactory->CreateZFile(path);
  if (!f) return false;
  std::vector<unsigned char> data;
  if (f->Exists() && f->Open(false) == 0) {
    data.resize(f->Size() > 0 && f->Size() < (32 << 20) ? f->Size() : 0);
    if (!data.empty() && f->Read(data.data(), (long)data.size()) != (long)data.size()) data.clear();
    f->Close();
  }
  delete f;
  if (data.size() < 36 || memcmp(data.data(), "ZTEX", 4) != 0) return false;
  const int* head = (const int*)data.data();
  const int format = head[2], w = head[3], h = head[4];
  if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return false;
  const int kind = format == 10 ? 1 : format == 12 ? 3 : format == 14 ? 5 : 0;
  size_t size = 0;
  if (kind) size = (size_t)((w + 3) / 4) * ((h + 3) / 4) * (kind == 1 ? 8 : 16);
  else if (format == 6 || format == 7) size = (size_t)w * h * 2;
  else if (format >= 0 && format <= 3) size = (size_t)w * h * 4;
  if (!size || data.size() < 36 + size) {
    Diag::Log("LoadNotice: the font has the unknown format %d", format);
    return false;
  }
  // the largest size is the last one
  const unsigned char* p = data.data() + data.size() - size;
  out.w = w;
  out.h = h;
  out.argb.assign((size_t)w * h, 0);
  if (kind) {
    for (int y = 0; y < h; y += 4)
      for (int x = 0; x < w; x += 4, p += kind == 1 ? 8 : 16) {
        unsigned pixels[16];
        Block(p, kind, pixels);
        for (int i = 0; i < 16; i++)
          if (x + i % 4 < w && y + i / 4 < h) out.argb[(size_t)(y + i / 4) * w + x + i % 4] = pixels[i];
      }
    return true;
  }
  for (size_t i = 0; i < out.argb.size(); i++) {
    unsigned v = 0;
    if (format == 6) {
      const unsigned s = ((const unsigned short*)p)[i];
      v = (s >> 12) * 17 << 24 | (s >> 8 & 15) * 17 << 16 | (s >> 4 & 15) * 17 << 8 | (s & 15) * 17;
    } else if (format == 7) {
      const unsigned s = ((const unsigned short*)p)[i];
      v = (s >> 15) * 255u << 24 | (s >> 10 & 31) * 255 / 31 << 16 | (s >> 5 & 31) * 255 / 31 << 8 | (s & 31) * 255 / 31;
    } else {
      const unsigned char* c = p + i * 4;
      static const int order[4][4] = { { 2, 1, 0, 3 }, { 0, 1, 2, 3 }, { 3, 2, 1, 0 }, { 1, 2, 3, 0 } };
      const int* o = order[format];
      v = (unsigned)c[o[3]] << 24 | c[o[0]] << 16 | c[o[1]] << 8 | c[o[2]];
    }
    out.argb[i] = v;
  }
  return true;
}

static unsigned Letter(float x, float y) {
  // between four pixels, as the renderer does it
  const int x0 = (int)floorf(x), y0 = (int)floorf(y);
  const float fx = x - x0, fy = y - y0;
  float sum[4] = {};
  for (int i = 0; i < 4; i++) {
    const int px = std::clamp(x0 + (i & 1), 0, g_letters.w - 1), py = std::clamp(y0 + (i >> 1), 0, g_letters.h - 1);
    const float part = ((i & 1) ? fx : 1 - fx) * ((i >> 1) ? fy : 1 - fy);
    const unsigned v = g_letters.argb[(size_t)py * g_letters.w + px];
    for (int k = 0; k < 4; k++) sum[k] += part * (v >> k * 8 & 255);
  }
  return (unsigned)(sum[3] + 0.5f) << 24 | (unsigned)(sum[2] + 0.5f) << 16 | (unsigned)(sum[1] + 0.5f) << 8 | (unsigned)(sum[0] + 0.5f);
}

bool SignFont_Text(const char* text, Picture& out) {
  if (!g_font || g_letters.argb.empty()) return false;
  float width = 0;
  for (const char* c = text; *c; c++) width += (g_font->width[(unsigned char)*c] + 1) * g_scale;
  out.w = (int)ceilf(width) + 1;
  out.h = (int)ceilf(g_font->height * g_scale) + 1;
  out.argb.assign((size_t)out.w * out.h, 0);
  float left = 0;
  for (const char* c = text; *c; c++) {
    const unsigned char n = (unsigned char)*c;
    const float w = g_font->width[n] * g_scale, h = g_font->height * g_scale;
    const float u = g_font->fontuv1[n][0] * g_letters.w, v = g_font->fontuv1[n][1] * g_letters.h;
    for (int y = 0; y < out.h; y++)
      for (int x = (int)left; x < out.w; x++) {
        const float px = x + 0.5f - left, py = y + 0.5f;
        if (px < 0 || px >= w || py >= h) continue;
        const unsigned pixel = Letter(u + px / g_scale - 0.5f, v + py / g_scale - 0.5f);
        if (pixel >> 24) out.argb[(size_t)y * out.w + x] = pixel;
      }
    left += w + g_scale;
  }
  return true;
}

bool SignFont_Read(zCView* view, int screenHeight, SignFont& out) {
  if (!view || screenHeight <= 0) return false;
  zCFont* font = view->GetFont();
  if (!font || font->height <= 0) return false;
  if (font != g_font) {
    g_font = font;
    std::string name = font->name.ToChar() ? font->name.ToChar() : "";
    name = name.substr(0, name.find_last_of('.')) + "-C.TEX";
    if (!ReadTexture(name, g_letters)) {
      g_letters = Picture{};
      Diag::Log("LoadNotice: %s cannot be read, using a font of Windows", name.c_str());
    }
  }
  out.height = view->FontY() * screenHeight / 8192.0f;
  if (out.height < 4) out.height = (float)font->height;
  out.scale = g_scale = out.height / font->height;
  // where is the dot in its cell?
  out.dotX = font->width[(unsigned char)'.'] * out.scale / 2;
  out.dotY = out.height * 0.75f;
  Picture dot;
  if (SignFont_Text(".", dot)) {
    float sum = 0, sx = 0, sy = 0;
    for (int y = 0; y < dot.h; y++)
      for (int x = 0; x < dot.w; x++) {
        const float a = (float)(dot.argb[(size_t)y * dot.w + x] >> 24) * (dot.argb[(size_t)y * dot.w + x] >> 8 & 255);
        sum += a;
        sx += a * (x + 0.5f);
        sy += a * (y + 0.5f);
      }
    if (sum > 0) {
      out.dotX = sx / sum;
      out.dotY = sy / sum;
    }
  }
  return true;
}

}  // namespace GOTHIC_ENGINE
