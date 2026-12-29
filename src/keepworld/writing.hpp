// The files of a savegame, written while the game goes on.
#pragma once
#include "common.hpp"
#include "blocks.hpp"
#include <string>
#include <vector>

namespace quickload::writing {
using Gothic_II_Addon::zSTRING;
using World = blocks::Layout;   // with the blocks everything the file of the world is put together from
void compose(const World& world, blocks::Bytes& out);

extern bool on;
extern bool whole;                                // CGameManager saves and writes SAVEINFO.SAV in the end; the console and scripts do not
extern bool frames;                                // somebody calls frame() in every turn of the game
bool hook();                                      // once
std::string folderOf(int slot);
std::string saved(const zSTRING& world);            // the file of this map in it
void expect(int slot, const zSTRING& world);        // before a save: where its files will be
void written();                                   // after it: also when the engine wrote them, or has just read them
bool unchanged();                                 // nobody has changed them since. After join()
bool triggers(int slot);                          // the savegame has trigger scripts of zParserExtender
std::string fileOf(const zSTRING& name);           // the full path
bool begin(World&& world, const zSTRING& path);   // writes it on another thread; false: the engine has to
void join();                                      // before anything reads or replaces the blocks or a savegame
bool frame();                                     // the game goes on. False: the last savegame could not be written
bool busy();                                      // the files of the last save are not all written yet
void announce();                                  // once per frame: tells the player that the save is complete
void hush();                                      // a load begins: the words of before go with their speaker
}
