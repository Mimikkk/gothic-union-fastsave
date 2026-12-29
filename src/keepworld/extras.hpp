// Shortcuts for every save, also one from the menu or before a level change. They need neither the snapshot nor the other thread.
#pragma once
#include "common.hpp"

namespace quickload::extras {
extern bool on;
extern bool again;   // zUtilities called Write_Savegame and writes the picture and the name again afterwards
void hook();         // once; every shortcut that does not fit stays with the engine
void begin();        // a save begins
void report();       // it is over: the times go to the log
void slow();         // the engine writes the world after all: its save screen comes back
}
