#pragma once
#include <ZenGin/zGothicAPI.h>

namespace quickload {
// 0 off, 1 on, 2 on and every load compared with the snapshot. without: bits of the parts to leave out.
void start(int mode, unsigned without = 0);
void deleted(Gothic_II_Addon::zCObject* o);  // every object of the engine, before it is gone
bool saves();                                // the save that runs is written here, not by a clone of the game
void leave();                                // this process is a clone: from now on everything in it is the engine's
}
