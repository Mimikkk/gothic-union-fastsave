// Every object of the world as a block of its own, written once by the game thread. The same blocks are the snapshot of Quickload
// and everything that is needed to put the world part of the savegame together on another thread.
#pragma once
#include "common.hpp"
#include "format.hpp"
#include <climits>
#include <xmmintrin.h>
#include <string>
#include <vector>

namespace quickload::blocks {
using namespace Gothic_II_Addon;
// Living object -> number of its block. While the blocks are written it also knows the private objects, with negative numbers.
class Index {
public:
  static constexpr int None = INT_MIN;
  struct Item { void* first; int second, block, local; };
  Item* find(void* key) const;   // null when it has no block
  Item* end() const { return nullptr; }
  size_t count(void* key) const { return find(key) != nullptr; }
  int& operator[](void* key) { return at(key).second; }
  Item& at(void* key);           // added with None when it is new; valid until the next call
  void erase(Item* i) { i->first = Gone; i->second = None; }
  void clear();
  void prepare() { if (items.empty()) grow(); }
  void ahead(void* key) const {
    if (!items.empty()) _mm_prefetch(reinterpret_cast<const char*>(&items[hash(key) >> shift]), _MM_HINT_T0);
  }
private:
  static inline void* const Gone = reinterpret_cast<void*>(1);
  static Word hash(void* key) { return (Word(key) >> 3) * 0x9E3779B1u; }
  void grow();
  std::vector<Item> items;
  Word shift = 0, filled = 0;
};

extern Blocks snapshot;
extern Bytes& bytes;   // its parts
extern std::vector<Event>& events;
extern std::vector<Block>& list;
extern int& privates;
extern Index known;

void keepVisuals(bool on);               // while objects are archived
bool hook();                             // once; false when the code of the engine is not the one we know
void prepare(Word objects);              // memory for so many, on another thread
void clear();
int add(zCObject* o, bool hidden);       // returns the number of its block
const Type* type(zCObject* o);
void* definition(const Type& named);     // the class of that name and version, null when the game has none
void replace(Blocks& other);              // the snapshot is another one now, and nobody is known
void open(zCArchiverGeneric* ar, int world);   // from here on ar writes blocks. world: the block of the world
bool ours(const void* ar);
// Plain objects of the tree, on other threads: look() finds them, beside() starts with them, close() waits. Between look() and beside() the
// game thread leaves the blocks alone.
void look(const std::vector<Node>& nodes, zCVob* (*of)(int));
void beside();
void write(int id, zCObject* o);         // unless it is there already
void tree();                             // the place of the tree in the block that is being written
bool close(zCArchiverGeneric* ar);       // false: the engine used something that we do not know
void abandon();                          // instead of close(), when open() to close() did not come to its end
void deleted(zCObject* o);
}
