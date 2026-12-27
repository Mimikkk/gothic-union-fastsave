#pragma once
#include "Engine.h"
#include <vector>
namespace GOTHIC_ENGINE {
  // SignFont.cpp: the font of the game as pixels, for the sign that another thread draws while the game is busy
  struct Picture { int w = 0, h = 0; std::vector<unsigned> argb; };
  struct SignFont {
    float scale = 1;                       // the interface of the game may be enlarged
    float height = 0;                      // of a line, in pixels of the screen
    float dotX = 0, dotY = 0;              // middle of the letter "." in its cell, in pixels of the screen
  };
  extern const char* const kSignFontName;
  bool SignFont_Read(zCView* view, int screenHeight, SignFont& out);       // main thread only
  bool SignFont_Text(const char* text, Picture& out);      // code page of the game, like all its texts; after SignFont_Read

  // both signs: the text ends at the right, the ring stands in front of it and is as high as the letters
  static const int kSignRight = 7900, kSignTop = 420, kRingDots = 8;
  inline float RingRadius(const SignFont& f) { return f.height * 0.27f; }
  inline float RingDistance(const SignFont& f) { return f.height * 0.72f; }     // from its middle to the text
  inline float RingMiddle(const SignFont& f) { return f.height * 0.52f; }       // below the top of the line
}
