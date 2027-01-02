// The archiver behind blocks.hpp: zCArchiverGeneric in BINARY mode with its own functions, straight into memory.
#include "blocks.hpp"
#include <algorithm>
#include <atomic>
#include <memory>
#include <new>
#include <system_error>
#include <array>
#include <thread>

using namespace Gothic_II_Addon;

namespace quickload::blocks {
Blocks snapshot;
Bytes& bytes = snapshot.bytes;
std::vector<Event>& events = snapshot.events;
std::vector<Block>& list = snapshot.list;
int& privates = snapshot.privates;
Index known;

// ---- Index
Index::Item* Index::find(void* key) const {
  if (items.empty()) return nullptr;
  const Word mask = Word(items.size()) - 1;
  for (Word i = hash(key) >> shift;; i = (i + 1) & mask) {
    const Item& it = items[i];
    if (it.first == key) return it.second >= 0 ? const_cast<Item*>(&it) : nullptr;
    if (!it.first) return nullptr;
  }
}
Index::Item& Index::at(void* key) {
  if (filled * 3 >= items.size() * 2) grow();
  const Word mask = Word(items.size()) - 1;
  for (Word i = hash(key) >> shift;; i = (i + 1) & mask) {
    Item& it = items[i];
    if (it.first == key) return it;
    if (it.first) continue;
    ++filled;
    it = { key, None, None, 0 };
    return it;
  }
}
void Index::grow() {
  std::vector<Item> old;
  old.swap(items);
  items.assign(old.empty() ? 1u << 18 : old.size() * 2, Item{ nullptr, None, None, 0 });
  shift = 32;
  for (Word n = Word(items.size()); n > 1; n >>= 1) --shift;
  filled = 0;
  for (const Item& it : old)
    if (it.first && it.first != Gone) at(it.first) = it;
}
void Index::clear() {
  std::fill(items.begin(), items.end(), Item{ nullptr, None, None, 0 });
  filled = 0;
}

namespace {
// ---- What the archive says about a class, found by the table of virtual functions.
struct Shape {
  void* table;
  const Type* type;
  bool leaf, plain;
  void (*own)(zCObject*);
};  // own: does what the engine's Archive does
Shape shapes[1024];
bool knownVob, knownNet;  // the engine's own functions
void vobPart(zCObject* o);
void netPart(zCObject* net);
void pointPart(zCObject* point);

const char* text(const void* string) {  // zSTRING
  const auto* s = at<const char*>(const_cast<void*>(string), 8);
  return s ? s : "";
}
const Type* describe(void* definition) {
  static std::vector<std::unique_ptr<Type>> all;
  for (auto& t : all)
    if (t->definition == definition) return t.get();
  auto t = std::make_unique<Type>();
  t->definition = definition;
  t->name = text(definition);
  for (void* base = at<void*>(definition, 0x3C); base; base = at<void*>(base, 0x3C))
    if (at<void*>(base, 0x40)) (t->name += ':') += text(base);
  t->version = at<unsigned short>(definition, 0x6A);
  t->skip = at<unsigned char>(definition, 0x48) & 2;
  all.push_back(std::move(t));
  return all.back().get();
}
const Shape& shape(zCObject* o) {
  void* table = at<void*>(o, 0);
  for (Word i = (Word(table) >> 2) & 1023;; i = (i + 1) & 1023) {
    Shape& s = shapes[i];
    if (s.table == table) return s;
    if (s.table) continue;
    const Word archive = at(table, 4);
    const bool plain = knownVob && (archive == 0x005FF140 || archive == 0x0077D380);
    s = { table, describe(o->_GetClassDef()), archive == 0x00401ED0, plain,
          plain                               ? &vobPart
          : knownNet && archive == 0x007B11D0 ? &netPart
          : knownNet && archive == 0x007B0260 ? &pointPart
                                              : nullptr };
    return s;
  }
}

// ---- Where the current block goes. One that starts inside another block waits in a buffer of its own.
struct Out {
  Bytes bytes;
  std::vector<Event> events;
  int id = Index::None;  // the finished block in it
};
std::vector<std::unique_ptr<Out>> sides;
bool mainBusy;
Bytes* to;
std::vector<Event>* marks;
Word blockAt;  // where the current block starts in to
int current = Index::None;
int inside;  // how many private objects the current block has
struct Shadow {
  void* object;
  int block, local;
};
std::vector<Shadow> shadows;  // private objects of an open block that a block inside it holds as well
std::vector<Word> chunks;     // open ones, by event
int worldId;                  // the block of the world always waits, the others would have to be moved
bool odd;
void* own;        // the archiver that writes blocks
void* ownBefore;  // its own functions

struct Tail {
  Word from, size, leaf;
};  // name of a visual and its chunk, the same for every object that shows it
std::vector<Tail> tails;  // by private number; size 0: not there
Bytes tailBytes;

template <class T> void put(T value) { *reinterpret_cast<T*>(to->add(sizeof(T))) = value; }
char* text(char* p, const char* s, Word n) {
  std::memcpy(p, s, n);
  p[n] = at<char>(reinterpret_cast<void*>(0x008D482C), 0);
  return p + n + 1;
}
void puts(const char* s) {
  const Word n = Word(std::strlen(s));
  text(to->add(n + 1), s, n);
}

// A chunk without content, or the start of one.
Word begin(const char* name, const char* type, Word typeSize, unsigned short version, int number, Kind kind, int id) {
  if (!*name) name = "%";
  const Word nameSize = Word(std::strlen(name)) + 1, size = 10 + nameSize + typeSize, from = to->used;
  char* p = to->add(size);
  header(p, name, nameSize, type, typeSize, version, number);
  *reinterpret_cast<Word*>(p) = size;
  marks->push_back({ from - blockAt, id, kind, size });
  return Word(marks->size()) - 1;
}
void finish(Word mark) {
  Event& e = (*marks)[mark];
  const Word size = to->used - blockAt - e.at;
  *reinterpret_cast<Word*>(to->start + blockAt + e.at) = size;
  e.size = size;
}
void nothing(const char* name) {  // null, or an object that is never saved
  if (!*name) name = "%";
  const Word nameSize = Word(std::strlen(name)) + 1;
  char* p = to->add(12 + nameSize);
  header(p, name, nameSize, "%", 2, 0, 0);
  *reinterpret_cast<Word*>(p) = 12 + nameSize;
}

void content(zCObject* o, const Shape& s);

void append(Out& side) {
  Block& b = list[side.id];
  b.from = bytes.used;
  b.first = Word(events.size());
  bytes.append(side.bytes.start, side.bytes.used);
  events.insert(events.end(), side.events.begin(), side.events.end());
  side.id = Index::None;
}

// A private object of the current block. Returns its number.
int take(Index::Item& it) {
  if (it.block >= 0 && list[it.block].begun && !list[it.block].size) shadows.push_back({ it.first, it.block, it.local });
  it.block = current;
  return it.local = ++inside;
}

void block(int id, zCObject* o) {
  const auto before = std::make_tuple(to, marks, blockAt, current, inside);
  const size_t shadowsBefore = shadows.size();
  Out* side = nullptr;
  const bool direct = !mainBusy && id != worldId;
  if (direct) {
    mainBusy = true;
    to = &bytes;
    marks = &events;
  } else {
    for (auto& s : sides)
      if (s->id == Index::None) side = s.get();
    if (!side) sides.push_back(std::make_unique<Out>()), side = sides.back().get();
    side->id = id;
    side->bytes.clear();
    side->events.clear();
    to = &side->bytes;
    marks = &side->events;
  }
  current = id;
  blockAt = to->used;
  inside = 0;
  const Word firstMark = Word(marks->size());
  list[id].begun = true;
  const Shape& s = shape(o);
  const Word size = 10 + 2 + Word(s.type->name.size()) + 1;
  header(to->add(size), "%", 2, s.type->name.c_str(), size - 12, s.type->version, 0);
  content(o, s);
  Block& b = list[id];
  b.type = s.type;
  b.size = to->used - blockAt;
  b.count = Word(marks->size()) - firstMark;
  *reinterpret_cast<Word*>(to->start + blockAt) = b.size;
  if (direct) {
    b.from = blockAt;
    b.first = firstMark;
    mainBusy = false;
  }
  if (!mainBusy)  // the ones that waited, and this one
    for (auto& w : sides)
      if (w->id != Index::None && (w.get() == side || list[w->id].size)) append(*w);
  std::tie(to, marks, blockAt, current, inside) = before;
  for (; shadows.size() > shadowsBefore; shadows.pop_back()) {
    Index::Item& it = known.at(shadows.back().object);
    it.block = shadows.back().block;
    it.local = shadows.back().local;
  }
}

void object(const char* name, zCObject* o) {
  if (!o) return nothing(name);
  const Shape& s = shape(o);
  if (s.type->skip) return nothing(name);
  Index::Item& it = known.at(o);
  if (it.second == Index::None) it.second = ~privates++;
  const int id = it.second;
  if (id >= 0 && !list[id].hidden) {
    if (!list[id].begun) block(id, o);
    if (to) begin(name, "\xA7", 2, 0, id == current ? 0 : Base + id, Ref, id);
    return;
  }
  if (it.block == current) {
    begin(name, "\xA7", 2, 0, it.local, Ref, id);
    return;
  }
  const Word mark = begin(name, s.type->name.c_str(), Word(s.type->name.size()) + 1, s.type->version, take(it), s.leaf ? Leaf : Def, id);
  if (s.leaf) return;
  content(o, s);
  finish(mark);
}

// The name of a visual, then its chunk as the first private object of a block. Null when the visual has content.
const Tail* tail(zCVisual* visual) {
  const Shape& s = shape(visual);
  if (!s.leaf || s.type->skip) return nullptr;
  Index::Item& it = known.at(visual);
  if (it.second == Index::None) it.second = ~privates++;
  if (it.second >= 0) return nullptr;
  const size_t number = size_t(~it.second);
  if (number >= tails.size()) tails.resize(number + 1000);
  Tail& t = tails[number];
  if (t.size) return &t;
  const zSTRING name = visual->GetVisualName();
  const char* shown = text(&name);
  t.from = tailBytes.used;
  if (*shown) tailBytes.append(shown, Word(std::strlen(shown)) + 1);
  t.leaf = tailBytes.used - t.from;
  const Word typeSize = Word(s.type->name.size()) + 1, size = 10 + 7 + typeSize;
  char* p = tailBytes.add(size);
  header(p, "visual", 7, s.type->name.c_str(), typeSize, s.type->version, 1);
  *reinterpret_cast<Word*>(p) = size;
  t.size = tailBytes.used - t.from;
  return &t;
}

// zCVob::Archive and ArchivePacked of a savegame: the part that has the same length for every object, and the end.
constexpr Word Packed = 4 + 83;
char* packed(char* p, zCVob* vob, bool preset, bool name, bool showsName) {
  const auto f = [&](Word offset) -> Word& { return at(vob, offset); };
  const auto b = [&](Word offset) { return at<unsigned char>(vob, offset); };
  *reinterpret_cast<int*>(p) = 1;
  Word* w = reinterpret_cast<Word*>(p + 4);
  for (Word i = 0; i < 6; ++i) *w++ = f(0x7C + 4 * i);
  for (Word o : { 0x48u, 0x58u, 0x68u, 0x3Cu, 0x40u, 0x44u, 0x4Cu, 0x50u, 0x54u, 0x5Cu, 0x60u, 0x64u }) *w++ = f(o);
  auto* c = reinterpret_cast<unsigned char*>(w);
  const unsigned flags = b(0x104);
  c[0] =
      static_cast<unsigned char>((flags & 1) | (b(0x110) & 3) << 1 | (flags >> 6 & 1) << 3 | (flags >> 7) << 4 | (flags >> 4 & 1) << 5 | (b(0x105) & 3) << 6);
  c[1] = static_cast<unsigned char>(int(preset) | name << 1 | showsName << 2 | (vob->visual != nullptr) << 3 | (f(0xC0) != 0) << 4 | (f(0xFC) != 0) << 5 |
                                    (flags & 8) << 3);
  c[2] = static_cast<unsigned char>((b(0xD4) & 3) | (b(0xDC) & 0x1F) << 2 | (b(0x114) & 0x40) << 1);
  std::memcpy(c + 3, &f(0xD8), 4);
  std::memcpy(c + 7, &f(0xD0), 4);
  return p + Packed;
}
char* packedEnd(char* p, zCVob* vob) {
  const float timer = at<float>(vob, 0x100),
              left = timer < 3.402823466e+38f ? float(double(timer) - double(at<float>(reinterpret_cast<void*>(0x0099B3DC), 0))) : timer;
  *p = char(at<unsigned char>(vob, 0x10C) & 3);
  std::memcpy(p + 1, &left, 4);
  return p + 5;
}
const char* presetOf(zCVob* vob) { return at<void*>(vob, 0xF8) ? text(at<void*>(vob, 0xF8)) : ""; }
void vobPart(zCObject* o) {
  auto* vob = static_cast<zCVob*>(o);
  zCVisual* visual = vob->visual;
  void *ai = at<void*>(vob, 0xC0), *manager = at<void*>(vob, 0xFC);
  const Tail* t = visual && !ai && !manager && !inside ? tail(visual) : nullptr;
  zSTRING shownName;
  if (visual && !t) shownName = visual->GetVisualName();
  const char *preset = presetOf(vob), *name = text(&at<char>(vob, 0x10));
  const char* shown = t ? tailBytes.start + t->from : visual ? text(&shownName) : "";
  const bool showsName = t ? t->leaf != 0 : *shown != 0;

  packed(to->add(Packed), vob, *preset != 0, *name != 0, showsName);
  if (*preset) puts(preset);
  if (*name) puts(name);
  if (t) {
    const Word from = to->used;
    std::memcpy(to->add(t->size), shown, t->size);
    marks->push_back({ from + t->leaf - blockAt, known.at(visual).second, Leaf, t->size - t->leaf });
    take(known.at(visual));
  } else {
    if (showsName) puts(shown);
    if (visual) object("visual", visual);
  }
  if (ai) object("ai", static_cast<zCObject*>(ai));
  if (manager) object("", static_cast<zCObject*>(manager));
  packedEnd(to->add(5), vob);
  if (at<unsigned char>(vob, 0x104) & 8)
    reinterpret_cast<void(__thiscall*)(void*, void*)>(0x005B6930)(reinterpret_cast<void*(__thiscall*)(void*)>(0x005FE960)(vob), own);
}

// zCWayNet::Archive and zCWaypoint::Archive.
struct Numbered {  // "waypoint0", "waypoint1", ...
  char text[24];
  char* digits;
  explicit Numbered(const char* name) { std::strcpy(text, name), digits = text + std::strlen(name); }
  const char* operator()(int n) {
    _itoa(n, digits, 10);
    return text;
  }
};
void netPart(zCObject* o) {
  put(1);
  std::vector<zCObject*> points, ways;
  for (void* n = at<void*>(o, 0x30); n; n = at<void*>(n, 8)) points.push_back(at<zCObject*>(n, 4));
  points.erase(std::remove_if(points.begin(), points.end(), [](zCObject* p) { return at(p, 0x78) != 0; }), points.end());  // the ones with ways come with them
  put(int(points.size()));
  Numbered point("waypoint"), left("wayl"), right("wayr");
  for (size_t i = 0; i < points.size(); ++i) object(point(int(i)), points[i]);
  for (void* n = at<void*>(o, 0x38); n; n = at<void*>(n, 4))
    for (Word end : { 0x18u, 0x1Cu }) ways.push_back(at<zCObject*>(at<void*>(n, 0), end));
  put(int(ways.size() / 2));
  for (size_t i = 0; i < ways.size(); ++i) {
    if (i + 8 < ways.size()) known.ahead(ways[i + 8]), _mm_prefetch(reinterpret_cast<const char*>(ways[i + 8]) + 0x40, _MM_HINT_T0);
    object((i & 1 ? right : left)(int(i / 2)), ways[i]);
  }
}
void pointPart(zCObject* o) {
  puts(text(&at<char>(o, 0x5C)));
  put(at<int>(o, 0x3C));
  put(char(at<int>(o, 0x40)));
  to->append(&at<char>(o, 0x44), 12);
  to->append(&at<char>(o, 0x50), 12);
}

// The classes above zCVob call its Archive themselves. While the blocks are written they get ours.
using ArchiveVob = void(__thiscall*)(zCVob*, void*);
const ArchiveVob engineVob = reinterpret_cast<ArchiveVob>(0x005FF140);
void takeVobs(bool on);
void __fastcall archiveVob(zCVob* vob, int, void* ar) {
  if (ar == own && to) return vobPart(vob);
  takeVobs(false);
  engineVob(vob, ar);
  takeVobs(true);
}
void takeVobs(bool on) {
  const unsigned char engines[] = { 0x56, 0x8B, 0x74, 0x24, 0x08, 0x8B };
  unsigned char ours[] = { 0xE9, 0, 0, 0, 0, 0x8B };
  *reinterpret_cast<int*>(ours + 1) = reinterpret_cast<int>(&archiveVob) - 0x005FF145;
  if (knownVob && same(0x005FF140, on ? engines : ours, 6)) quickload::write(0x005FF140, on ? ours : engines, 5);
}

void content(zCObject* o, const Shape& s) {
  if (s.own) s.own(o);
  else if (!s.leaf) virt(o, 4, own);
}

// ---- Objects that vobPart() reads alone, on other threads. The names of their visuals are asked for before.
struct Shown {
  zCVisual* visual;
  int id;
  Tail tail;
};
struct Hand {
  struct Item {
    int id;
    Word from, first;
  };
  Bytes bytes;
  std::vector<Event> events;
  std::vector<Item> items;
  std::vector<zCVisual*> visuals;
  std::thread thread;
};
auto& hands = *new std::array<Hand, 4>;  // never destroyed: the game may end while the thread of prepare() was not joined yet
std::vector<unsigned char> plain;        // by block
std::vector<Shown> showns;               // a table by visual, does not change while the hands read it
std::string shownNames;
std::atomic<size_t> nextNode;
Word slotOf(const void* visual) { return (Word(visual) >> 4) * 0x9E3779B1u; }
const Shown* shownOf(zCVisual* visual) {
  const Word mask = Word(showns.size()) - 1;
  for (Word i = slotOf(visual) >> 8;; ++i)
    if (const Shown& s = showns[i & mask]; s.visual == visual || !s.visual) return s.visual ? &s : nullptr;
}
const Shape* knownShape(zCObject* o) {  // any thread
  void* table = at<void*>(o, 0);
  for (Word i = (Word(table) >> 2) & 1023;; i = (i + 1) & 1023)
    if (shapes[i].table == table || !shapes[i].table) return shapes[i].table ? &shapes[i] : nullptr;
}
const std::vector<Node>* treeNodes;  // null: nothing for the hands
zCVob* (*vobOf)(int);
void look(Hand& hand) {
  const auto& nodes = *treeNodes;
  const auto of = vobOf;
  zCVisual* seen[1024]{};
  for (size_t from; (from = nextNode.fetch_add(1024)) < nodes.size();)
    for (size_t i = from; i < (std::min)(from + 1024, nodes.size()); ++i) {
      if (i + 8 < nodes.size()) _mm_prefetch(reinterpret_cast<const char*>(of(nodes[i + 8].id)) + 0xC0, _MM_HINT_T0);
      zCVob* vob = of(nodes[i].id);
      const Shape* s = vob ? knownShape(vob) : nullptr;
      if (!s || !s->plain || at(vob, 0xC0) || at(vob, 0xFC) || at(vob, 0x104) & 8) continue;
      plain[nodes[i].id] = 1;
      if (!vob->visual) continue;
      zCVisual*& last = seen[slotOf(vob->visual) >> 22];
      if (last != vob->visual) hand.visuals.push_back(last = vob->visual);
    }
}
void fill(Hand& hand) {
  const auto& nodes = *treeNodes;
  const auto of = vobOf;
  hand.bytes.reserve(5 << 20);
  for (size_t from; (from = nextNode.fetch_add(256)) < nodes.size();)
    for (size_t i = from; i < (std::min)(from + 256, nodes.size()); ++i) {
      const int id = nodes[i].id;
      if (!plain[id]) continue;
      zCVob* vob = of(id);
      const Type& type = *knownShape(vob)->type;
      const Shown* s = vob->visual ? shownOf(vob->visual) : nullptr;
      const char *preset = presetOf(vob), *name = text(&at<char>(vob, 0x10));
      const Word presetSize = Word(std::strlen(preset)), nameSize = Word(std::strlen(name)), typeSize = Word(type.name.size()) + 1,
                 tailSize = s ? s->tail.size : 0;
      const Word size = 12 + typeSize + Packed + (presetSize ? presetSize + 1 : 0) + (nameSize ? nameSize + 1 : 0) + tailSize + 5;
      hand.items.push_back({ id, hand.bytes.used, Word(hand.events.size()) });
      char *const start = hand.bytes.add(size), *p = header(start, "%", 2, type.name.c_str(), typeSize, type.version, 0);
      *reinterpret_cast<Word*>(start) = size;
      p = packed(p, vob, presetSize != 0, nameSize != 0, s && s->tail.leaf);
      if (presetSize) p = text(p, preset, presetSize);
      if (nameSize) p = text(p, name, nameSize);
      if (s) {
        std::memcpy(p, shownNames.data() + s->tail.from, tailSize);
        hand.events.push_back({ Word(p - start) + s->tail.leaf, s->id, Leaf, tailSize - s->tail.leaf });
      }
      packedEnd(p + tailSize, vob);
    }
}
void waitForHands() {
  for (Hand& h : hands)
    if (h.thread.joinable()) h.thread.join();
}
template <class F> void start(Hand& h, F f) {
  const auto safe = [&h, f] {
    try {
      f();
    } catch (const std::bad_alloc&) { h.bytes.lost = true; }
  };
  try {
    h.thread = std::thread(safe);
  } catch (const std::system_error&) { safe(); }  // no room for another thread
}
bool writing;
void gather() {
  if (!writing) return;
  waitForHands();
  writing = false;
  treeNodes = nullptr;
  Word size = 0, count = 0;
  for (Hand& h : hands) size += h.bytes.used, count += Word(h.events.size()), odd |= h.bytes.lost;
  odd |= !bytes.reserve(bytes.used + size);
  if (odd) return;
  events.reserve(events.size() + count);
  for (Hand& h : hands) {
    const Word from = bytes.used, first = Word(events.size());
    char* const place = bytes.add(h.bytes.used);
    start(h, [&h, place, from, first] {
      std::memcpy(place, h.bytes.start, h.bytes.used);
      for (size_t i = 0; i < h.items.size(); ++i) {
        const auto& item = h.items[i];
        const bool last = i + 1 == h.items.size();
        Block& b = list[item.id];
        b.from = from + item.from;
        b.first = first + item.first;
        b.size = (last ? h.bytes.used : h.items[i + 1].from) - item.from;
        b.count = (last ? Word(h.events.size()) : h.items[i + 1].first) - item.first;
      }
    });
    events.insert(events.end(), h.events.begin(), h.events.end());
  }
  waitForHands();
  for (Hand& h : hands) h.bytes.release();
}

// ---- The functions of the archiver, all of them __fastcall
void __fastcall writeInt(void*, const char*, int v) { put(v); }
void __fastcall writeByte(void*, const char*, int v) { put(char(v)); }
void __fastcall writeWord(void*, const char*, int v) { put(short(v)); }
void __fastcall writeString(void*, const char*, const void* s) { puts(text(s)); }
void __fastcall writeVec3(void*, const char*, const void* v) { to->append(v, 12); }
void __fastcall writeColor(void*, const char*, const void* v) { to->append(v, 4); }
void __fastcall writeRaw(void*, const char*, const void* v, Word n) { to->append(v, n); }
void __fastcall writeEnum(void*, const char*, const char*, int v) { put(char(v)); }
void __fastcall writeUnnamed(void*, zCObject* o) { object("", o); }
void __fastcall writeObject(void*, const char* name, zCObject* o) { object(name, o); }
void __fastcall chunkNamed(void*, const char* name, int version) { chunks.push_back(begin(name, "", 1, static_cast<unsigned short>(version), 0, Chunk, 0)); }
void __fastcall chunkFull(void*, const char*, const char*, int, int) { odd = true; }
void __fastcall chunkEnd(void*) {
  if (chunks.empty()) {
    odd = true;
    return;
  }
  finish(chunks.back());
  chunks.pop_back();
}
void __fastcall storeBuffer(void*, const void* v, Word n) { to->append(v, n); }
void __fastcall storeString(void*, const char* s) { to->append(s, Word(std::strlen(s))); }
void __fastcall group(void*, const char*) {}  // only editors write these
int __fastcall refuse0(void*) {
  odd = true;
  return 0;
}

void* functions[96];
}

bool hook() {
  struct Code {
    std::uintptr_t address;
    unsigned size, hash;
  };
  // The second piece of ArchivePacked: quickload.cpp changes 16 bytes in front of it.
  knownVob = untouched(0x005FF140, 0xBC, 0x751DF83E) && untouched(0x005FE9D0, 0x13E, 0x8EC8EFB1) && untouched(0x005FEB1E, 0x288, 0x9531E55F);
  if (!knownVob) log("blocks: zCVob::Archive belongs to somebody else");
  knownNet = untouched(0x007B11D0, 0x51C, 0x719A9757) && untouched(0x007B0260, 0x5D, 0x29D6FF6A) && untouched(0x007B3FC0, 0x20, 0x7220BBCA);
  std::memcpy(functions, reinterpret_cast<void*>(0x008319DC), 0x180);
  const auto set = [](Word slot, auto* f) { functions[slot / 4] = reinterpret_cast<void*>(f); };
  set(0x10, &writeInt), set(0x14, &writeByte), set(0x18, &writeWord), set(0x1C, &writeInt), set(0x20, &writeByte), set(0x24, &writeString),
      set(0x28, &writeVec3), set(0x2C, &writeColor);
  set(0x30, &writeRaw), set(0x34, &writeRaw), set(0x38, &writeEnum), set(0x3C, &writeObject), set(0x40, &writeObject), set(0x44, &writeUnnamed);
  set(0x48, &chunkFull), set(0x4C, &chunkNamed), set(0x50, &chunkEnd), set(0x120, &storeBuffer), set(0x124, &storeString);
  set(0xD8, &refuse0), set(0x108, &refuse0), set(0x12C, &refuse0), set(0x130, &refuse0), set(0x54, &group), set(0x58, &group);
  return at(reinterpret_cast<void*>(0x008319DC), 0x10) == 0x00522E30;
}

void prepare(Word objects) {
  waitForHands();
  if (bytes.room) return;
  start(hands[0], [objects] {
    bytes.reserve(objects * 260);  // what they take in Archolos, and a little more
    for (Word i = 0; bytes.start && i < bytes.room; i += 4096) bytes.start[i] = 0;
    events.resize(objects * 2);
    events.clear();
    list.resize(objects + objects / 16);
    list.clear();
    known.prepare();
  });
}
void clear() {
  waitForHands();
  writing = false;
  treeNodes = nullptr;
  known.clear();
  list.clear();
  events.clear();
  bytes.clear();
  tailBytes.clear();
  tails.clear();
  privates = 0;
}
int add(zCObject* o, bool hidden) {
  const int id = int(list.size());
  Block b;
  b.hidden = hidden;
  list.push_back(b);
  if (o) known[o] = id;
  return id;
}
const Type* type(zCObject* o) { return shape(o).type; }
void* definition(const Type& named) {
  for (int i = 0; i < zCClassDef::classDefList->GetNum(); ++i)
    if (const Type* t = describe((*zCClassDef::classDefList)[i]); t->name == named.name && t->version == named.version && !t->skip) return t->definition;
  return nullptr;
}
void replace(Blocks& other) {
  clear();
  snapshot.swap(other);
}

// Archive of items and characters takes the visual off and puts it back. The renderer answers by linking the object again, 10 us each
// time, and the engine measures a character again, so that its next archive would differ.
static void __fastcall swapVisual(zCVob* vob, int, zCVisual* visual) {
  if (vob->visual == visual) return;
  if (visual) ++visual->refCtr;
  if (vob->visual) --vob->visual->refCtr;  // the caller holds one more
  vob->visual = visual;
  at(vob, 0x104) = (at(vob, 0x104) & ~1u) | (visual != nullptr);  // showVisual
}
void keepVisuals(bool on) {
  static void* before[2];
  void* const swap = reinterpret_cast<void*>(&swapVisual);
  const Word slots[] = { 0x0083C804 + 0x50, 0x0083D724 + 0x50 };  // SetVisual of oCItem and oCNpc
  for (int i = 0; i < 2; ++i) {
    void* const now = at<void*>(reinterpret_cast<void*>(slots[i]), 0);
    if (on == (now == swap)) continue;
    if (on) before[i] = now;
    quickload::write(slots[i], on ? &swap : &before[i], 4);
  }
}

void open(zCArchiverGeneric* ar, int world) {
  takeVobs(true);
  own = ar;
  ownBefore = at<void*>(ar, 0);
  at<void*>(ar, 0) = functions;
  odd = mainBusy = false;
  to = nullptr;
  marks = nullptr;
  current = Index::None;
  worldId = world;
  shadows.clear();
  chunks.clear();
  inside = 0;
  keepVisuals(true);
}
bool ours(const void* ar) { return ar && ar == own; }
void look(const std::vector<Node>& nodes, zCVob* (*of)(int)) {
  treeNodes = nullptr;
  if (std::thread::hardware_concurrency() < 4) return;
  treeNodes = &nodes;
  vobOf = of;
  plain.assign(list.size(), 0);
  nextNode = 0;
  for (Hand& h : hands) {
    h.bytes.clear(), h.events.clear(), h.items.clear(), h.visuals.clear();
    start(h, [&h] { look(h); });
  }
}
void beside() {
  if (!treeNodes) return;
  waitForHands();
  size_t visuals = 16;
  for (Hand& h : hands) visuals += h.visuals.size();
  size_t room = 1024;
  while (room < visuals * 2) room *= 2;
  showns.assign(room, Shown{});
  const auto add = [&](zCVisual* visual) {
    for (Word i = slotOf(visual) >> 8;; ++i) {
      Shown& s = showns[i & (room - 1)];
      if (s.visual == visual) return;
      if (s.visual) continue;
      const Tail* t = tail(visual);
      s = { visual, t ? known.at(visual).second : 0, t ? *t : Tail{} };
      return;
    }
  };
  for (Hand& h : hands)
    for (zCVisual* visual : h.visuals) add(visual);
  shownNames.assign(tailBytes.data(), tailBytes.size());
  for (const Node& n : *treeNodes) {
    if (!plain[n.id]) continue;
    zCVob* vob = vobOf(n.id);
    const Shown* s = vob->visual ? shownOf(vob->visual) : nullptr;
    if (vob->visual && (!s || !s->tail.size)) plain[n.id] = 0;  // a visual with content, or no memory to note it
    else list[n.id].begun = true, list[n.id].type = knownShape(vob)->type;
  }
  writing = true;
  nextNode = 0;
  for (Hand& h : hands) start(h, [&h] { fill(h); });
}
void write(int id, zCObject* o) {
  if (!list[id].begun && !list[id].hidden) block(id, o);
}
void tree() { marks->push_back({ to->used - blockAt, 0, Tree, 0 }); }
bool close(zCArchiverGeneric* ar) {
  gather();
  takeVobs(false);
  keepVisuals(false);
  at<void*>(ar, 0) = ownBefore;
  own = nullptr;
  for (auto& s : sides) odd |= s->bytes.lost;
  return !odd && !bytes.lost && chunks.empty() && !to;
}
void abandon() {
  waitForHands();
  writing = false;
  if (!own) return;
  takeVobs(false);
  keepVisuals(false);
  at<void*>(own, 0) = ownBefore;
  own = nullptr;
}
void deleted(zCObject* o) {
  if (treeNodes && known.find(o)) {  // the hands may be reading it
    waitForHands();
    if (!writing) treeNodes = nullptr;
  }
  if (!own) return;
  if (Index::Item& it = known.at(o); it.second < 0) it = { o, Index::None, Index::None, 0 };  // the next one at this address is another object
}
}
