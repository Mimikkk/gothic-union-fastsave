// The blocks of a world and the file that is made of them, in both directions. Nothing here knows the game: test/files runs it alone.
#pragma once
#include <climits>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace quickload::blocks {
using Word = unsigned;
constexpr int Base = 0x10000;  // archive numbers below are the private objects of one block, above are blocks

// Keeps its memory when cleared: new pages cost more than the copy into them. Without memory it goes on over what it has, and is lost.
struct Bytes {
  char* start = nullptr;
  Word used = 0, room = 0;
  bool lost = false;
  char* data() const { return start; }
  char* begin() const { return start; }
  Word size() const { return used; }
  void clear() { used = 0, lost = false; }
  void release();
  bool reserve(Word wanted);
  char* add(Word n) {
    if (used + n > room && !reserve((used + n) * 3 / 2)) return again(n);
    used += n;
    return start + used - n;
  }
  char* again(Word n);
  void append(const void* from, Word n) { std::memcpy(add(n), from, n); }
};

struct Type {  // a class as the archive names it
  void* definition;
  std::string name;  // "oCNpc:zCVob"
  unsigned short version;
  bool skip;  // never archived
};
enum Kind : Word { Ref, Leaf, Def, Chunk, Tree };  // Leaf: a private object without content
struct Event {
  Word at;  // in the block
  int id;   // of the object: a block, or negative
  Word kind : 3, size : 29;
};
struct Block {
  Word from = 0, size = 0;    // in bytes
  Word first = 0, count = 0;  // in events
  const Type* type = nullptr;
  bool begun = false, hidden = false;  // hidden: never saved on its own
};
struct Node {
  int id, children;
};  // the tree in the order of the archive

struct Blocks {
  Bytes bytes;
  std::vector<Event> events;
  std::vector<Block> list;  // by the number of the object
  int privates = 0;         // how many private objects there are
  Blocks() = default;
  Blocks(const Blocks&) = delete;
  const char* data(int id) const { return bytes.start + list[id].from; }
  void swap(Blocks& other) {
    std::swap(bytes, other.bytes);
    events.swap(other.events);
    list.swap(other.list);
    std::swap(privates, other.privates);
  }
};
struct Layout {            // what the file has besides the blocks
  std::string head;        // the text in front of the first object
  Word numberAt = 0;       // where the count of objects belongs in it
  int world = 0, top = 0;  // the block of the world, and how many objects of the tree have no parent
  std::vector<Node> nodes;
};
inline char* header(char* p, const char* name, Word nameSize, const char* type, Word typeSize, unsigned short version, int number) {
  std::memset(p, 0, 4);
  std::memcpy(p + 4, &version, 2);
  std::memcpy(p + 6, &number, 4);
  std::memcpy(p + 10, name, nameSize);
  std::memcpy(p + 10 + nameSize, type, typeSize);
  return p + 10 + nameSize + typeSize;
}
void compose(const Blocks& blocks, const Layout& layout, Bytes& out);

// ---- The way back.
constexpr int World = -1, Asleep = -2, Nobody = -3;  // parents that are no object of the world; Nobody: not one itself
struct Spawn {
  int npc;
  float pos[3], timer;
};
struct Split {
  Blocks blocks;  // the tree, whoever sleeps, the sky, the player of cutscenes, the world
  Layout layout;
  std::vector<int> parents;  // of every object of the world, by block
  std::vector<Spawn> spawns;
  int sky = -1, player = -1;
  std::vector<std::unique_ptr<Type>> types;
};
// False when anything in the file is not as expected. exact: with the junk that the engine leaves in the flags, for the test.
bool split(const char* file, Word size, Split& out, bool exact = false);

// Which object of the one is which of the other: the same bytes, or the same name and place, or only the name. A wrong pair costs time and
// nothing else, because what counts is equal().
struct Side {
  const Blocks& blocks;
  const std::vector<int>& parents;
};
struct Pairs {
  std::vector<int> there, back;
};  // a -> b and b -> a, -1: nobody
Pairs match(const Side& a, const Side& b);
// The same bytes, and what they refer to is a pair. butBox: the box may be another one.
bool equal(const Blocks& a, int i, const Blocks& b, int k, const Pairs& pairs, bool butBox = false);
bool alone(const Blocks& blocks, int i);                         // it names no other object of the world
bool settle(Blocks& blocks, int i, const char* now, Word size);  // these bytes instead. False, and nothing done, when what it names is elsewhere in them

// The block of a character in parts, always the same ones, so that two of them can be compared part by part.
enum Part {
  Length,
  Head,
  Box,
  Place,
  Body,
  Heights,
  Whom,
  Modes,
  Mind,
  Events,
  Nature,
  Overlays,
  Numbers,
  Vars,
  WayPoint,
  Links,
  Pack,
  Bag,
  State,
  Rest,
  Parts
};
struct Character {
  const char* at[Parts + 1];
  Word size(int part) const { return Word(at[part + 1] - at[part]); }
};
bool character(const char* block, Character& out);  // false when it is written in a way that we do not know
// A load made read of file. Turns now, another block of the same character, into what a load would make of it: a load sets the box and the moves
// anew and turns some lists round. False when now differs in something else than what set() of the snapshot can give a living one.
bool remake(char* now, const char* file, const char* read);
bool sameCharacter(const char* file, const char* read);  // but for what a load changes
bool inRoutine(const char* block);                       // as oCNpc_States::IsInRoutine 0x76D8A0
std::pair<Word, Word> overlays(const char* block);       // where in it, and how long. 0, 0: it is written in a way that we do not know
void sortOverlays(char* block);  // their order turns round whenever the engine makes the model again, oCNpc::CheckModelOverlays 0x7301D0
struct Point {
  const char *name, *place = nullptr;
};  // place: 12 bytes, then 12 of the direction
inline bool operator<(const Point& a, const Point& b) { return std::strcmp(a.name, b.name) < 0; }
std::vector<Point> points(const Blocks& blocks, int world);                 // of the way net, by name, while the blocks stay
unsigned long long ways(const Blocks& blocks, int world);                   // a number of which points have a way between them
bool samePoints(const std::vector<Point>& a, const std::vector<Point>& b);  // but for the place. False also when two have one name

// ---- What a block says about an object, null when it is packed in a way that we do not know.
struct Vob {
  const char *type, *name, *visual, *box, *place;  // box: 24 bytes, place: 48
  const char* sleep;                               // one byte, then the timer of 4
  const char* rest;                                // what the class itself wrote
  const char* end;                                 // of the block
};
bool vob(const char* block, Vob& out);
bool measured(const char* block);  // it has a visual: a load takes the box from that, zCVob::SetVisual 0x602600
struct Lock {
  bool locked;
  const char *key, *code;
};
Lock lock(const Vob& door);           // of a door or a chest
const char* color(const Vob& light);  // 4 bytes
}
