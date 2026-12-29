#pragma once
#include <string>

namespace state {
void write(const std::string& path);   // the whole state of the game, now
}

namespace lab { extern bool probing; }   // crash.cpp
