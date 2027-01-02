// See format.hpp. A chunk: [4 length][2 version][4 number][name\0][class\0] and what is in it.
// The class is "%" for nothing, "\xA7" for an object that was there before, and empty for a part of an object.
#include "format.hpp"
#include <algorithm>
#include <new>

namespace quickload::blocks {
bool Bytes::reserve(Word wanted) {
  if (wanted <= room) return true;
  auto* more = static_cast<char*>(std::realloc(start, wanted));
  if (!more) return false;
  room = wanted;
  start = more;
  return true;
}
char* Bytes::again(Word n) {
  if (n > room) throw std::bad_alloc();
  lost = true;
  used = n;
  return start;
}
void Bytes::release() {
  std::free(start);
  *this = {};
}

namespace {
template <class T> T load(const char* p) {
  T value;
  std::memcpy(&value, p, sizeof(T));
  return value;
}
Word behind(const char* text) { return Word(std::strlen(text)) + 1; }
void putReference(Bytes& out, const char* name, Word nameSize, int number) {
  const Word size = 12 + nameSize;
  char* p = out.add(size);
  header(p, name, nameSize, "\xA7", 2, 0, number);
  std::memcpy(p, &size, 4);
}

struct Composer {
  const Blocks& blocks;
  const Layout& layout;
  Bytes& out;
  std::vector<int> numbers, inner;  // of the archive, -1: not written yet
  int next = 0;

  int& number(int id) { return id >= 0 ? numbers[id] : inner[~id]; }
  void length(Word from) {
    const Word size = out.used - from;
    std::memcpy(out.start + from, &size, 4);
  }
  void reference(const char* name, int n) { putReference(out, name, behind(name), n); }
  void object(const char* name, int id) {
    if (numbers[id] >= 0) return reference(name, numbers[id]);
    numbers[id] = next++;
    const Block& b = blocks.list[id];
    const Word from = out.used, nameSize = behind(name), typeSize = Word(b.type->name.size()) + 1;
    header(out.add(10 + nameSize + typeSize), name, nameSize, b.type->name.c_str(), typeSize, b.type->version, numbers[id]);
    const Event* e = blocks.events.data() + b.first;
    range(blocks.data(id), 12 + typeSize, b.size, e, e + b.count);
    length(from);
  }
  void tree() {
    out.append(&layout.top, 4);
    for (const Node& n : layout.nodes) {
      object("%", n.id);
      out.append(&n.children, 4);
    }
  }
  void range(const char* data, Word from, Word end, const Event*& e, const Event* last) {
    while (e < last && (e->at < end || (e->kind == Tree && e->at == end))) {  // the chunk around the tree has nothing else
      const Event& now = *e++;
      const char* chunk = data + now.at;
      const char* name = chunk + 10;
      out.append(data + from, now.at - from);
      from = now.at + now.size;
      if (now.kind == Tree) {
        tree();
        continue;
      }
      if (now.kind == Ref) {
        if (now.id >= 0 && !blocks.list[now.id].hidden) object(name, now.id);
        else reference(name, number(now.id));
        continue;
      }
      if (now.kind != Chunk) {
        int& n = number(now.id);
        if (n >= 0) {  // another block brought it already
          reference(name, n);
          while (e < last && e->at < from) ++e;
          continue;
        }
        n = next++;
      }
      const Word at = out.used;
      if (now.kind == Leaf) out.append(chunk, now.size);
      else {
        const Word head = 10 + behind(name), body = head + behind(chunk + head);
        out.append(chunk, body);
        range(data, now.at + body, from, e, last);
        length(at);
      }
      if (now.kind != Chunk) std::memcpy(out.start + at + 6, &number(now.id), 4);
    }
    out.append(data + from, end - from);
  }
};

struct Broken {};

// Nothing in the bytes tells where a chunk starts. But objects are numbered in the order of the file, so the next one is known by its number.
struct Piece {
  enum What : Word { Object, Again, Nothing, Part };
  Word at, size;
  Word body : 29, what : 3;  // body: of the header with the names
  int number;                // of the object in the archive
  Word next = 0;             // the first piece that is not inside this one
};
class Scan {
  const char* const file;
  const Word size;
  static bool readable(char c) { return c > 0x20 && c < 0x7F; }
  Word nameSize(Word at, Word limit) const {  // without the zero, 0 when there is none
    Word n = 0;
    while (at + 10 + n < limit && n < 60 && readable(file[at + 10 + n])) ++n;
    return n && at + 10 + n < limit && !file[at + 10 + n] ? n : 0;
  }
  bool object(Word at, Word length, Word limit, Word& body) const {
    const Word n = nameSize(at, limit);
    if (!n || at + 13 + n >= limit) return false;
    const char* type = file + at + 11 + n;
    if ((type[0] != 'z' && type[0] != 'o') || type[1] != 'C') return false;
    body = 11 + n + Word(strnlen(type, limit - at - 11 - n)) + 1;
    return body <= length;
  }
  bool referring(Word at, Word length, Word limit, int number, Piece& p) const {  // or nothing
    if (length > 72) return false;
    const Word n = length - 13;
    if (!n || nameSize(at, limit) != n) return false;
    const char* type = file + at + 11 + n;
    if (type[1] || (type[0] != '\xA7' && (type[0] != '%' || number))) return false;
    p.what = type[0] == '%' ? Piece::Nothing : Piece::Again;
    return p.what == Piece::Nothing || (number >= 0 && number < objects);
  }
  bool part(Word at, Word length, Word limit) const {
    const Word n = nameSize(at, limit);
    const char first = char(file[at + 10] | 0x20);
    return n >= 3 && at + 11 + n < limit && !file[at + 11 + n] && first >= 'a' && first <= 'z' && length >= n + 12;
  }
public:
  std::vector<Piece> pieces;
  int objects = 0;
  Scan(const char* from, Word length) : file(from), size(length) {}
  void run(Word start, int expected) {
    pieces.reserve(size_t(expected) * 2);
    std::vector<size_t> open;
    Word limit = size;
    const auto close = [&](Word at) {
      while (!open.empty() && at >= pieces[open.back()].at + pieces[open.back()].size) pieces[open.back()].next = Word(pieces.size()), open.pop_back();
      limit = open.empty() ? size : pieces[open.back()].at + pieces[open.back()].size;
    };
    for (Word at = start; at + 12 <= size;) {
      if (at >= limit) close(at);
      const Word length = load<Word>(file + at);
      if (length < 13 || length > limit - at) {
        ++at;
        continue;
      }
      const int number = load<int>(file + at + 6);
      Word body = 0;
      Piece p{ at, length, 0, Piece::Object, number };
      if (number == objects && object(at, length, limit, body)) p.body = body, ++objects;
      else if (open.empty() || load<unsigned short>(file + at + 4)) {
        ++at;
        continue;
      } else if (referring(at, length, limit, number, p)) {
        p.body = length;
        p.next = Word(pieces.size()) + 1;
        pieces.push_back(p);
        at += length;
        continue;
      } else if (!number && part(at, length, limit)) p.what = Piece::Part, p.body = 12 + nameSize(at, limit);
      else {
        ++at;
        continue;
      }
      open.push_back(pieces.size());
      pieces.push_back(p);
      limit = at + length;
      at += p.body;
    }
    close(size);
    if (objects != expected || !open.empty()) throw Broken();
  }
};

struct Splitter {
  const char* const file;
  const Word size;
  const bool exact;
  Split& out;
  Blocks& blocks = out.blocks;
  Scan scan{ file, size };
  const std::vector<Piece>& pieces = scan.pieces;
  std::vector<size_t> made;        // by archive number: its piece
  std::vector<int> ids;            // by archive number: its block, negative for a private one, INT_MIN: not seen yet
  std::vector<int> holder, local;  // the block that has a private object last, and its number there
  int current = -1, inside = 0;

  const char* name(const Piece& p) const { return file + p.at + 10; }
  const char* typeOf(const Piece& p) const { return name(p) + behind(name(p)); }
  bool is(const Piece& p, const char* part) const { return p.what == Piece::Part && !std::strcmp(name(p), part); }

  int add(int number, int parent) {
    if (number < 0 || number >= scan.objects) throw Broken();
    if (ids[number] >= 0) throw Broken();  // twice in the world
    ids[number] = int(blocks.list.size());
    const Piece& p = pieces[made[number]];
    const char* const wanted = typeOf(p);
    const auto version = load<unsigned short>(file + p.at + 4);
    const Type* type = nullptr;
    for (size_t i = out.types.size(); i-- && !type;)
      if (out.types[i]->version == version && out.types[i]->name == wanted) type = out.types[i].get();
    if (!type) out.types.push_back(std::make_unique<Type>(Type{ nullptr, wanted, version, false })), type = out.types.back().get();
    Block b;
    b.type = type;
    b.begun = true;
    blocks.list.push_back(b);
    if (parent != Nobody) out.parents.push_back(parent);
    return ids[number];
  }
  void tree(const Piece& around, size_t i) {
    const Word end = around.at + around.size;
    Word at = around.at + around.body;
    const auto number = [&] {
      if (end - at < 4) throw Broken();
      at += 4;
      return load<int>(file + at - 4);
    };
    struct Open {
      int id, left;
    };
    std::vector<Open> open{ { World, out.layout.top = number() } };
    while (!open.empty()) {
      if (open.back().left < 1) {
        open.pop_back();
        continue;
      }
      --open.back().left;
      if (i >= pieces.size() || at >= end) throw Broken();
      const Piece& p = pieces[i];
      if (p.at != at || p.what > Piece::Again) throw Broken();
      const int id = add(p.number, open.back().id);
      at += p.size;
      const int children = number();
      out.layout.nodes.push_back({ id, children });
      open.push_back({ id, children });
      i = p.next;
    }
    if (at != end) throw Broken();
  }
  // The first object in a part of the world: it gets a block of its own.
  int only(size_t part) {
    const size_t i = part + 1;
    return i < pieces[part].next && pieces[i].what == Piece::Object ? pieces[i].number : -1;
  }

  void reference(const char* called, int number, int id, Word start) {
    const Word n = behind(called);
    blocks.events.push_back({ blocks.bytes.used - start, id, Ref, 12 + n });
    putReference(blocks.bytes, called, n, number);
  }
  void length(Word from, size_t mark) {
    const Word n = blocks.bytes.used - from;
    std::memcpy(blocks.bytes.start + from, &n, 4);
    blocks.events[mark].size = n;
  }
  void object(const char* called, int number, Word start) {
    if (ids[number] == INT_MIN) ids[number] = ~blocks.privates++;
    const int id = ids[number];
    if (id >= 0) return reference(called, id == current ? 0 : Base + id, id, start);
    if (holder[number] == current) return reference(called, local[number], id, start);
    holder[number] = current;
    local[number] = ++inside;
    const Piece& p = pieces[made[number]];
    const Word from = blocks.bytes.used, nameSize = behind(called), typeSize = behind(typeOf(p));
    const size_t mark = blocks.events.size();
    blocks.events.push_back({ from - start, id, p.body == p.size ? Leaf : Def, 0 });
    header(blocks.bytes.add(10 + nameSize + typeSize), called, nameSize, typeOf(p), typeSize, load<unsigned short>(file + p.at + 4), local[number]);
    content(made[number], start);
    length(from, mark);
  }
  void content(size_t i, Word start) {
    const Piece& around = pieces[i];
    const Word begun = blocks.bytes.used;
    Word from = around.at + around.body;
    for (size_t k = i + 1; k < around.next; k = pieces[k].next) {
      const Piece& p = pieces[k];
      if (p.what == Piece::Nothing) continue;  // as plain bytes
      blocks.bytes.append(file + from, p.at - from);
      from = p.at + p.size;
      if (p.what != Piece::Part) {
        object(name(p), p.number, start);
        continue;
      }
      const Word at = blocks.bytes.used;
      const size_t mark = blocks.events.size();
      blocks.events.push_back({ at - start, 0, Chunk, 0 });
      blocks.bytes.append(file + p.at, p.body);
      if (current == out.layout.world && is(p, "VobTree")) blocks.events.push_back({ blocks.bytes.used - start, 0, Tree, 0 });
      else content(k, start);
      length(at, mark);
    }
    blocks.bytes.append(file + from, around.at + around.size - from);
    // One bit of every object is what was on the stack of the engine. The mod writes 0 there.
    if (around.what == Piece::Object && !exact && packed(around)) blocks.bytes.start[begun + 77] &= 0x7F;
  }
  bool packed(const Piece& p) const {
    const char* type = typeOf(p);
    const Word n = behind(type);
    return n >= 6 && !std::strcmp(type + n - 6, "zCVob") && p.size - p.body >= 87 && load<int>(file + p.at + p.body) == 1;
  }
  void block(int number) {
    const size_t i = made[number];
    const Piece& p = pieces[i];
    current = ids[number];
    inside = 0;
    const Word start = blocks.bytes.used, first = Word(blocks.events.size()), typeSize = behind(typeOf(p));
    header(blocks.bytes.add(12 + typeSize), "%", 2, typeOf(p), typeSize, load<unsigned short>(file + p.at + 4), 0);
    content(i, start);
    const Word n = blocks.bytes.used - start;
    std::memcpy(blocks.bytes.start + start, &n, 4);
    Block& b = blocks.list[current];
    b.from = start, b.size = n;
    b.first = first, b.count = Word(blocks.events.size()) - first;
  }

  void run() {
    const std::string head(file, (std::min)(size, 400u));
    const size_t count = head.find("\nobjects "), stop = head.find("\nEND\n\n", count);
    if (count == std::string::npos || stop == std::string::npos) throw Broken();
    const Word start = Word(stop) + 6;
    const int expected = std::atoi(head.c_str() + count + 9);
    if (expected < 1 || Word(expected) > size / 13) throw Broken();
    scan.run(start, expected);
    if (pieces.empty() || pieces[0].what != Piece::Object || pieces[0].at != start || pieces[0].size != size - start) throw Broken();
    made.assign(scan.objects, 0);
    ids.assign(scan.objects, INT_MIN);
    for (size_t i = 0; i < pieces.size(); ++i)
      if (pieces[i].what == Piece::Object) made[pieces[i].number] = i;
    blocks.list.reserve(expected);

    // Who has a block, in the order of a snapshot.
    int sky = -1, player = -1;
    bool planted = false;
    for (size_t i = 1; i < pieces.size(); i = pieces[i].next) {
      const Piece& p = pieces[i];
      if (is(p, "VobTree") && !planted) planted = true, tree(p, i + 1);
      else if (is(p, "SkyCtrl")) sky = only(i);
      else if (is(p, "CutscenePlayer")) player = only(i);
    }
    if (!planted) throw Broken();
    for (size_t i = 1; i < pieces.size(); i = pieces[i].next) {
      const Piece& p = pieces[i];
      if (p.what > Piece::Again || std::strncmp(name(p), "npc", 3)) continue;
      if (ids[p.number] < 0) add(p.number, Asleep);
      if (name(p)[3]) continue;
      Spawn s{ ids[p.number] };
      if (size - p.at - p.size < 16) throw Broken();
      std::memcpy(s.pos, file + p.at + p.size, 16);
      out.spawns.push_back(s);
    }
    if (sky >= 0) out.sky = add(sky, Nobody);
    if (player >= 0) out.player = add(player, Nobody);
    out.layout.world = add(0, Nobody);

    holder.assign(scan.objects, -1);
    local.assign(scan.objects, 0);
    // In 36 savegames the blocks take up to 1.020 of the file, and there are up to 0.62 events for a piece.
    if (!blocks.bytes.reserve(size + size / 32 + 4096)) throw std::bad_alloc();
    blocks.events.reserve(pieces.size() / 3 * 2 + 64);
    for (int number = 0; number < scan.objects; ++number)
      if (ids[number] >= 0) block(number);
    out.layout.head.assign(file, start);
    out.layout.numberAt = Word(count) + 9;
  }
};
}

void compose(const Blocks& blocks, const Layout& layout, Bytes& out) {
  Composer c{ blocks, layout, out };
  c.numbers.assign(blocks.list.size(), -1);
  c.inner.assign(blocks.privates, -1);
  out.append(layout.head.data(), Word(layout.head.size()));
  c.object("%", layout.world);
  const std::string count = std::to_string(c.next);
  if (layout.numberAt) std::memcpy(out.start + layout.numberAt, count.data(), count.size());
}

bool split(const char* file, Word size, Split& out, bool exact) {
  Splitter s{ file, size, exact, out };
  try {
    s.run();
  } catch (const Broken&) { return false; }
  return !out.blocks.bytes.lost;
}

namespace {
struct Walk {  // through a block: a damaged file must not lead out of it
  const char* p;
  const char* end;
  Word left() const { return Word(end - p); }
  void skip(Word n) { p += (std::min)(n, left()); }
  const char* text() {
    const char* const from = p;
    const Word n = Word(strnlen(p, left()));
    const bool whole = n < left();
    skip(n + 1);
    return whole ? from : "";
  }
};
}
// zCVob::ArchivePacked, see packed() in blocks.cpp.
bool vob(const char* block, Vob& out) {
  out.type = block + 12;
  out.end = block + load<Word>(block);
  Walk w{ out.type + behind(out.type), out.end };
  if (w.p + 92 > w.end || load<int>(w.p) != 1) return false;
  out.box = w.p + 4;
  out.place = w.p + 28;
  out.name = out.visual = "";
  const char has = w.p[77];
  w.skip(87);
  if (has & 1) w.text();
  if (has & 2) out.name = w.text();
  if (has & 4) out.visual = w.text();
  for (char bit : { '\x08', '\x10', '\x20' })  // visual, controls, event manager
    if (has & bit) w.skip(w.left() < 4 ? 4 : load<Word>(w.p));
  const Word body = 5 + (has & 64 ? 30 : 0);  // the state of its body
  if (w.left() < body) return false;
  out.sleep = w.p;
  out.rest = w.p + body;
  return true;
}

bool measured(const char* block) {
  Vob v;
  return vob(block, v) && *v.visual;
}

// The fields of oCMOB, oCMobInter and oCMobLockable in the order of their Archive.
Lock lock(const Vob& door) {
  Walk w{ door.rest, door.end };
  w.text(), w.skip(12);                  // name; hit points, damage, three flags, material
  for (int i = 0; i < 3; ++i) w.text();  // destroyed visual, owner, guild
  w.skip(5);                             // destroyed; state
  for (int i = 0; i < 4; ++i) w.text();  // target, item, condition, function
  w.skip(1);                             // rewind
  const bool locked = w.left() && *w.p;
  w.skip(1);
  const char* const key = w.text();
  return { locked, key, w.text() };
}
const char* color(const Vob& light) {  // behind preset; type, range
  Walk w{ light.rest, light.end };
  w.text(), w.skip(5);
  return w.left() < 4 ? "\xFF\xFF\xFF\xFF" : w.p;
}

namespace {
using Hash = unsigned long long;
Hash hash(const void* from, size_t n, Hash h) {
  const char* p = static_cast<const char*>(from);
  for (; n >= 8; n -= 8, p += 8) h = (h ^ load<Hash>(p)) * 0x9E3779B97F4A7C15ull, h ^= h >> 32;
  for (; n; --n, ++p) h = (h ^ static_cast<unsigned char>(*p)) * 1099511628211ull;
  return h ^ h >> 29;
}
Hash hash(const char* text, Hash h) { return hash(text, std::strlen(text) + 1, h); }
Hash first(int parent) { return Hash(parent + 7) * 0x9E3779B97F4A7C15ull; }

Hash byBytes(const Blocks& blocks, int id, Hash h) {  // without the numbers of other blocks
  const Block& b = blocks.list[id];
  const char* data = blocks.data(id);
  Word from = 0;
  for (Word i = b.first; i < b.first + b.count; ++i) {
    const Event& e = blocks.events[i];
    if (e.kind != Ref || e.id < 0) continue;
    h = hash(data + from, e.at + 6 - from, h);
    from = e.at + 10;
  }
  return hash(data + from, b.size - from, h);
}
Hash byName(const Blocks& blocks, int id, Hash h, bool place) {
  Vob v;
  if (!vob(blocks.data(id), v)) return hash(blocks.data(id) + 12, h);
  h = hash(v.type, hash(v.name, hash(v.visual, h)));
  if (!std::strncmp(v.type, "oCNpc:", 6) || !std::strncmp(v.type, "oCItem:", 7)) h = hash(Walk{ v.rest, v.end }.text(), h);  // the name of the instance
  return place ? hash(v.place, 48, h) : h;
}
std::vector<std::vector<int>> levels(const std::vector<int>& parents) {
  std::vector<std::vector<int>> out;
  std::vector<int> depth(parents.size());
  for (int i = 0; i < int(parents.size()); ++i) {
    if (parents[i] == Nobody) continue;
    depth[i] = parents[i] < 0 ? 0 : depth[parents[i]] + 1;
    if (size_t(depth[i]) >= out.size()) out.resize(depth[i] + 1);
    out[depth[i]].push_back(i);
  }
  return out;
}
}

Pairs match(const Side& a, const Side& b) {
  Pairs pairs{ std::vector<int>(a.blocks.list.size(), -1), std::vector<int>(b.blocks.list.size(), -1) };
  const auto as = levels(a.parents), bs = levels(b.parents);
  using Keys = std::vector<std::pair<Hash, int>>;
  const auto keys = [](const Side& side, const std::vector<int>& level, const std::vector<int>& taken, const std::vector<int>* names, int how) {
    Keys out;
    for (int id : level) {
      if (taken[id] >= 0) continue;
      int parent = side.parents[id];
      if (parent >= 0 && names && (parent = (*names)[parent]) < 0) continue;  // the pair of the parent
      const Hash h = first(parent);
      out.emplace_back(how ? byName(side.blocks, id, h, how == 1) : byBytes(side.blocks, id, h), id);
    }
    std::sort(out.begin(), out.end());
    return out;
  };
  for (size_t level = 0; level < (std::min)(as.size(), bs.size()); ++level)
    for (int how = 0; how < 3; ++how) {
      const Keys x = keys(a, as[level], pairs.there, nullptr, how), y = keys(b, bs[level], pairs.back, &pairs.back, how);
      for (size_t i = 0, k = 0; i < x.size() && k < y.size();) {
        if (x[i].first < y[k].first) ++i;
        else if (y[k].first < x[i].first) ++k;
        else {
          pairs.there[x[i].second] = y[k].second;
          pairs.back[y[k++].second] = x[i++].second;
        }
      }
    }
  return pairs;
}

bool alone(const Blocks& blocks, int i) {
  const Block& b = blocks.list[i];
  return std::none_of(blocks.events.begin() + b.first, blocks.events.begin() + b.first + b.count,
                      [&](const Event& e) { return e.kind == Ref && e.id >= 0 && e.id != i; });
}

bool settle(Blocks& blocks, int i, const char* now, Word size) {
  const Block& b = blocks.list[i];
  char* const was = blocks.bytes.start + b.from;
  if (size != b.size) return false;
  for (Word k = b.first; k < b.first + b.count; ++k)
    if (const Event& e = blocks.events[k]; e.kind == Ref && e.id >= 0 && std::memcmp(was + e.at, now + e.at, 10)) return false;
  std::memcpy(was, now, size);
  return true;
}

// oCNpc::Archive 0x746470 and what it calls, in their order.
bool character(const char* block, Character& out) {
  Vob v;
  if (!vob(block, v)) return false;
  Walk w{ v.place + 48, v.end };
  const auto part = [&](int which) { out.at[which] = w.p; };
  const auto number = [&] {
    w.skip(4);
    return load<int>(w.p - 4);
  };
  const auto chunk = [&] { w.skip(w.left() < 4 ? 4 : load<Word>(w.p)); };
  out.at[Length] = block, out.at[Head] = block + 4, out.at[Box] = v.box, out.at[Place] = v.place;
  part(Body);
  const char has = w.p[1];
  w.skip(11);
  if ((has & 34) != 34) return false;  // name, event manager
  for (char bit : { '\x01', '\x02', '\x04' })
    if (has & bit) w.text();
  if (has & 8) chunk();
  part(Heights), part(Whom), part(Modes);
  if (has & 16) {  // the engine puts the controls of some away
    // oCAIHuman::Archive: water level and 7 heights, whom it is about, 6 modes of walking and weapons; one of them is a byte.
    const char* const controls = w.p + (w.left() < 4 ? 0 : load<Word>(w.p));
    w.skip(10), w.text();
    if (std::strncmp(w.text(), "oCAIHuman:", 10)) return false;
    part(Heights), w.skip(32);
    part(Whom), w.skip(10), w.text(), w.text();
    part(Modes), w.skip(21);
    if (w.p != controls) return false;
  }
  part(Mind);
  if (w.left() < 40) return false;
  const char* const events = w.p + load<Word>(w.p);
  w.skip(10), w.text(), w.text();
  part(Events), w.skip(2);
  part(Nature), chunk();
  if (w.p != events) return false;
  w.skip(5 + (has & 64 ? 30 : 0)), w.text(), w.skip(16);  // sleep, body; instance, scale, fatness
  part(Overlays);
  for (int n = number(); n > 0 && w.left(); --n) w.text();
  part(Numbers), w.skip(28);                               // flags, guild, true guild, level, experience, points
  for (int n = number(); n > 0 && w.left(); --n) chunk();  // talents
  w.skip(15 + 68), w.text();                               // ways of fighting; attributes, chances, missions; first state
  part(Vars), w.skip(400);
  part(WayPoint), w.text();
  part(Links), w.skip(16);                       // attitudes, name, spells
  if (w.left() < 100 || number()) return false;  // news
  chunk(), chunk(), w.skip(1);
  part(Pack), w.text();
  part(Bag);
  const int things = number();
  const auto slots = [&] {
    const Walk before = w;
    const int n = number();
    for (int i = 0; i < n && i < 30; ++i) {
      const bool used = w.left() && *w.p;
      w.skip(1);
      if (std::strncmp(w.text(), "ZS_", 3)) {
        w = before;
        return false;
      }
      if (used) chunk(), w.skip(1);
    }
    return n > 0 || !things;
  };
  for (int i = 0; i < things && w.left() > 4; ++i) {
    const auto thing = [&] { return w.left() > 20 && !std::strncmp(w.p + 10 + behind(w.p + 10), "oCItem:", 7); };
    if (!thing()) w.skip(4);  // a rune in the spell book has its key behind it
    if (!thing()) return false;
    chunk();
  }
  if (!slots() && (w.skip(4), !slots())) return false;
  part(State);
  for (int i = 0; i < 2; ++i) w.skip(1), w.text(), w.skip(5);  // this state and the next
  w.skip(7);
  if (w.left() < 60 || number()) return false;  // routines on top of the daily one
  w.skip(22);
  part(Rest), w.text();
  out.at[Parts] = v.end;
  return w.left() == 49;
}

namespace {
enum Kind : char { Own, Same, Turned, Made, Given };  // Turned: a load may change the order in it. Given: see set() of the snapshot
constexpr Kind kinds[Parts] = {
  Own, Same, Made, Given, Same, Made, Same, Made, Same, Given, Same, Turned, Same, Given, Given, Same, Given, Turned, Given, Same
};
bool samePart(const Character& a, const Character& b, int part) { return a.size(part) == b.size(part) && !std::memcmp(a.at[part], b.at[part], a.size(part)); }
}
bool inRoutine(const char* block) {
  Character c;
  if (!character(block, c)) return false;
  const char* const now = c.at[State];
  const char* const next = now + 1 + behind(now + 1) + 5;
  return *now ? next[-1] != 0 : !*next;
}
bool remake(char* now, const char* file, const char* read) {
  Character to, was, made;
  if (!character(now, to) || !character(file, was) || !character(read, made)) return false;
  bool known[Parts];
  for (int i = 0; i < Parts; ++i) {
    known[i] = kinds[i] == Made || (kinds[i] != Own && samePart(to, was, i));
    if ((!known[i] && kinds[i] != Own && kinds[i] != Given) || (known[i] && to.size(i) != made.size(i))) return false;
  }
  for (int i = 0; i < Parts; ++i)
    if (known[i]) std::memcpy(now + (to.at[i] - now), made.at[i], made.size(i));
  return true;
}
bool sameCharacter(const char* file, const char* read) {
  Character a, b;
  if (!character(file, a) || !character(read, b)) return false;
  for (int i = 0; i < Parts; ++i)
    if (kinds[i] == Same || kinds[i] == Given ? !samePart(a, b, i) : a.size(i) != b.size(i)) return false;
  return true;
}
std::pair<Word, Word> overlays(const char* block) {
  Character c;
  return character(block, c) ? std::pair{ Word(c.at[Overlays] - block), c.size(Overlays) } : std::pair<Word, Word>{ 0, 0 };
}
void sortOverlays(char* block) {
  Character c;
  if (!character(block, c)) return;
  std::vector<std::string> names;
  char* const first = block + (c.at[Overlays] - block) + 4;
  for (const char* p = first; p < c.at[Numbers]; p += behind(p)) names.emplace_back(p);
  std::sort(names.begin(), names.end());
  char* to = first;
  for (const auto& name : names) std::memcpy(to, name.c_str(), name.size() + 1), to += name.size() + 1;
}

bool equal(const Blocks& a, int i, const Blocks& b, int k, const Pairs& pairs, bool butBox) {
  const Block &x = a.list[i], &y = b.list[k];
  if (x.size != y.size) return false;
  const char *p = a.data(i), *q = b.data(k);
  Word from = 0;
  if (butBox) {
    Vob vob;
    if (!blocks::vob(p, vob) || std::memcmp(p, q, vob.box - p)) return false;
    from = Word(vob.place - p);  // nothing in front of it refers to another object
  }
  Word n = y.first;
  const Word last = y.first + y.count;
  for (Word e = x.first; e < x.first + x.count; ++e) {
    const Event& r = a.events[e];
    if (r.kind != Ref || r.id < 0) continue;
    while (n < last && (b.events[n].kind != Ref || b.events[n].id < 0)) ++n;
    if (n == last || b.events[n].at != r.at || pairs.there[r.id] != b.events[n].id || std::memcmp(p + from, q + from, r.at + 6 - from)) return false;
    from = r.at + 10;
    ++n;
  }
  while (n < last && (b.events[n].kind != Ref || b.events[n].id < 0)) ++n;
  return n == last && !std::memcmp(p + from, q + from, x.size - from);
}

namespace {
// f(event, its name, whether it brings a waypoint) for the net in the block of the world: "waypoint7", or "wayl7" and "wayr7" for the two ends of a way.
template <class F> void net(const Blocks& blocks, int world, F f) {
  const Block& b = blocks.list[world];
  for (Word i = b.first; i < b.first + b.count; ++i) {
    const Event& e = blocks.events[i];
    if ((e.kind != Def && e.kind != Ref) || e.id >= 0) continue;
    Walk w{ blocks.data(world) + e.at + 10, blocks.data(world) + e.at + e.size };
    const char* const name = w.text();
    if (std::strncmp(name, "way", 3)) continue;
    const bool brings = !std::strcmp(w.text(), "zCWaypoint");
    f(e, name, brings, w);
  }
}
}
std::vector<Point> points(const Blocks& blocks, int world) {
  std::vector<Point> out;
  net(blocks, world, [&](const Event&, const char*, bool brings, Walk w) {
    if (!brings) return;
    const char* const name = w.text();
    w.skip(5);  // depth of the water, under water
    if (w.left() >= 24) out.push_back({ name, w.p });
  });
  std::sort(out.begin(), out.end());
  return out;
}
unsigned long long ways(const Blocks& blocks, int world) {
  std::vector<Hash> names(blocks.privates);
  Hash left = 0, sum = 0;
  net(blocks, world, [&](const Event& e, const char* name, bool brings, Walk w) {
    Hash& point = names[~e.id];
    if (brings) point = hash(w.text(), 0);
    if (name[3] == 'l') left = point;
    else if (name[3] == 'r') sum += hash(&point, 8, left) + hash(&left, 8, point);  // from either end, and in any order
  });
  return sum;
}
bool samePoints(const std::vector<Point>& a, const std::vector<Point>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (std::strcmp(a[i].name, b[i].name) || std::memcmp(a[i].place - 5, b[i].place - 5, 5) || std::memcmp(a[i].place + 12, b[i].place + 12, 12) ||
        (i && !std::strcmp(a[i - 1].name, a[i].name)))
      return false;
  return true;
}
}
