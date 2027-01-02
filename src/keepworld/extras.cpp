// What a save does besides the world: quest log, script variables, progress bar, picture.
#include "extras.hpp"
#include "writing.hpp"
#include <charconv>
#include <intrin.h>
#include <string>
#include <thread>
#include <vector>

using namespace Gothic_II_Addon;

namespace quickload::extras {
bool on, again;
namespace {
const char* text(const void* string) {  // zSTRING
  const auto* s = at<const char*>(const_cast<void*>(string), 8);
  return s ? s : "";
}
zCPar_SymbolTable& symbols() { return *reinterpret_cast<zCPar_SymbolTable*>(0x00AB40C0 + 0x10); }

// ---- ZLOCALIZEDLOGENTRIES.DLL looks through all symbols of the scripts for every line of the quest log.
using Find = zCPar_Symbol*(__stdcall*)(zSTRING*, int);
using Equal = Word(__thiscall*)(const void*, const char*);  // Union's CStringA::CompareI
Find find;
Equal equal;
struct Entry {
  Word hash;
  zCPar_Symbol* symbol;
};
std::vector<Entry> index;  // the first of equal texts comes first
double logTook;
unsigned logged;

Word hash(const char* s) {  // the same for texts that differ only in case, whatever the code page says about letters above 7F
  Word h = 2166136261u;
  for (; *s; ++s) h = (h ^ Word(*s < 0 ? 0x80 : *s >= 'A' && *s <= 'Z' ? *s + 32 : *s)) * 16777619u;
  return h ^ h >> 15;
}
void collect() {
  auto& table = symbols().table;
  size_t count = 0;
  std::vector<Entry> found;
  found.reserve(60000);
  for (int i = 0; i < table.GetNum(); ++i) {
    zCPar_Symbol* s = table[i];
    const Word bits = at(s, 0x20);
    if ((bits & 0xF000) != 0x3000 || !(bits & 0x10000) || !at<void*>(s, 0x18)) continue;
    found.push_back({ hash(text(at<void*>(s, 0x18))), s });
  }
  for (count = 1024; count < found.size() * 2; count *= 2) {}
  index.assign(count, Entry{ 0, nullptr });
  for (const Entry& e : found) {
    size_t i = e.hash & (count - 1);
    while (index[i].symbol) i = (i + 1) & (count - 1);
    index[i] = e;
  }
}
std::thread* collector;
void collectBeside() {
  try {
    collect();
  } catch (const std::bad_alloc&) { index.clear(); }
}
void collected() {
  if (collector) collector->join();
  delete collector;
  collector = nullptr;
}
zCPar_Symbol* __stdcall findText(zSTRING* wanted, int x) {
  if (!on) return find(wanted, x);
  const double start = now();
  collected();
  if (index.empty()) collect();
  const Word h = hash(text(wanted));
  zCPar_Symbol* result = nullptr;
  for (size_t i = h & (index.size() - 1); index[i].symbol && !result; i = (i + 1) & (index.size() - 1))
    if (index[i].hash == h && equal(wanted, text(at<void*>(index[i].symbol, 0x18)))) result = index[i].symbol;
  logTook += now() - start;
  ++logged;
  if (checks())
    if (auto* other = find(wanted, x); other != result)
      log("WRONG: quest log '%.60s' is %s, not %s", text(wanted), result ? text(result) : "-", other ? text(other) : "-");
  return result;
}
bool hookLog() {
  auto* dll = reinterpret_cast<char*>(GetModuleHandleA("ZLOCALIZEDLOGENTRIES.DLL"));
  HMODULE shw = GetModuleHandleA("Shw32.dll");
  if (!dll || !shw) return false;
  const auto* pe = reinterpret_cast<IMAGE_NT_HEADERS*>(dll + reinterpret_cast<IMAGE_DOS_HEADER*>(dll)->e_lfanew);
  if (pe->FileHeader.TimeDateStamp != 0x6AC1776C || at<void*>(dll, 0x258B8) != reinterpret_cast<void*>(0x00AB40C0)) return false;
  equal = reinterpret_cast<Equal>(GetProcAddress(shw, "?CompareI@CStringA@Common@@QBEIPBD@Z"));
  for (Word site : { 0x1611u, 0x1719u })
    if (at<unsigned char>(dll, site) != 0xE8 || int(site) + 5 + at<int>(dll, site + 1) != 0x14C0) return false;
  if (!equal || equal != at<Equal>(dll, 0x1C154)) return false;
  for (Word site : { 0x1611u, 0x1719u }) find = reinterpret_cast<Find>(call(Word(dll) + site, reinterpret_cast<void*>(&findText)));
  return true;
}

// ---- zCParser::SaveGlobalVars. The engine puts every name together out of zSTRINGs.
using Variables = int(__fastcall*)(zCParser*, int, zCArchiver*);
Variables variables;
double variablesTook;
struct Name {
  char text[40];
  char* add(char* to, const char* s) { return static_cast<char*>(std::memcpy(to, s, std::strlen(s))) + std::strlen(s); }
  // "symValue", 12, "_", 3
  const char* set(const char* first, int a, const char* second = "", int b = -1) {
    char* end = add(std::to_chars(add(text, first), text + 40, a).ptr, second);
    if (b >= 0) end = std::to_chars(end, text + 40, b).ptr;
    *end = 0;
    return text;
  }
};
// SAVEDAT.SAV in ASCII, as Archolos has it: the lines in one piece.
struct Lines {
  zCArchiver* ar;
  std::string tabs, end, out;
  explicit Lines(zCArchiver* a) : ar(a), tabs(at<int>(a, 0x4C), '\t') {
    if (const char* s = at<const char*>(reinterpret_cast<void*>(0x008D48A0), 0)) end = s;
    out.reserve(1 << 20);
  }
  static bool fits(zCArchiver* ar) { return at(ar, 0) == 0x008319DC && !at<int>(ar, 0x3C) && at(ar, 0x4C) < 100; }
  void start(const char* name, const char* type) { ((out += tabs) += name) += type; }
  void number(const char* name, int v) {
    char digits[12];
    start(name, "=int:");
    out.append(digits, std::to_chars(digits, digits + 12, v).ptr) += end;
  }
  void string(const char* name, const zSTRING& v) {
    start(name, "=string:");
    (out += text(&v)) += end;
  }
  void done() { reinterpret_cast<void(__fastcall*)(void*, const void*, Word)>(at(at<void*>(ar, 0), 0x120))(ar, out.data(), Word(out.size())); }
};
// SAVEDAT.SAV in BIN_SAFE, as the plain game has it. Every name goes into a table of 97 chains that the engine searches twice
// for every value, although each of these names is new.
struct Table {
  struct Node {
    Node* next;
    Word chain;
    int number;
    char** name;
    void* value;
  };
  void* own;
  Node** chains;
  Word size;
  int count;
};
struct Safe {
  zCArchiver* ar;
  Table* table;
  std::string out;
  explicit Safe(zCArchiver* a) : ar(a), table(at<Table*>(a, 0x98)) { out.reserve(6 << 20); }
  static bool fits(zCArchiver* ar) {
    if (at(ar, 0) != 0x008316D4) return false;
    const Table* t = at<Table*>(ar, 0x98);
    if (!t || !t->chains || t->count <= 0) return false;
    for (Word i = 0; i < t->size; ++i)
      for (const Table::Node* n = t->chains[i]; n; n = n->next)
        if (n->name && *n->name && (!std::strncmp(*n->name, "symName", 7) || !std::strncmp(*n->name, "symValue", 8) || !std::strcmp(*n->name, "numSymbols")))
          return false;
    return true;
  }
  template <class T> void put(T v) { out.append(reinterpret_cast<const char*>(&v), sizeof(v)); }
  void name(const char* s) {
    const auto allocate = reinterpret_cast<void*(__cdecl*)(Word)>(0x00565F50), allocateArray = reinterpret_cast<void*(__cdecl*)(Word)>(0x00565F70);
    Word h = 0, length = 0;
    for (; s[length]; ++length) h = h * 33 + Word(int(s[length]));
    h %= table->size;
    auto* n = static_cast<Table::Node*>(allocate(sizeof(Table::Node)));
    *n = { table->chains[h], h, table->count++, static_cast<char**>(allocate(4)), &at<char>(ar, 0x9C) };
    *n->name = static_cast<char*>(std::memcpy(allocateArray(length + 1), s, length + 1));
    table->chains[h] = n;
    put<char>(0x12);
    put(n->number);
  }
  void number(const char* s, int v) {
    name(s);
    put<char>(2);
    put(v);
  }
  void string(const char* s, const zSTRING& v) {
    name(s);
    const Word length = Word(std::strlen(text(&v)));
    put<char>(1);
    put(static_cast<unsigned short>(length));
    out.append(text(&v), length);
  }
  void done() { reinterpret_cast<void(__fastcall*)(void*, const void*, Word)>(at(at<void*>(ar, 0), 0x120))(ar, out.data(), Word(out.size())); }
};
// Whatever else it may be.
struct Values {
  zCArchiver* ar;
  explicit Values(zCArchiver* a) : ar(a) {}
  void number(const char* name, int v) { ar->WriteInt(name, v); }
  void string(const char* name, const zSTRING& v) { ar->WriteString(name, v); }
  void done() {}
};
template <class To> void writeVariables(zCParser* p, To to) {
  auto& table = reinterpret_cast<zCPar_SymbolTable*>(reinterpret_cast<char*>(p) + 0x10)->table;
  std::vector<zCPar_Symbol*> kept;
  kept.reserve(20000);
  for (int i = 0; i < table.GetNum(); ++i)
    if (zCPar_Symbol* s = table[i]; s && (at(s, 0x20) & 0x3FF000) == 0x2000 && at(s, 0x20) & 0xFFF) kept.push_back(s);
  const auto part = [&kept](To& to, size_t from, size_t end) {
    Name name;
    for (int i = int(from); i < int(end); ++i) {
      zCPar_Symbol* s = kept[i];
      const int count = at<int>(s, 0x20) & 0xFFF;
      to.string(name.set("symName", i), *reinterpret_cast<zSTRING*>(s));
      to.number(name.set("symName", i, "cnt"), count);
      const int* values = count > 1 ? at<int*>(s, 0x18) : &at<int>(s, 0x18);
      for (int j = 0; j < count; ++j) to.number(name.set("symValue", i, "_", j), values[j]);
    }
  };
  const size_t count = kept.size();
  to.number("numSymbols", int(count));
  if constexpr (std::is_same_v<To, Lines>) {  // only text: the parts can be made at the same time
    To others[] = { to, to, to };
    std::thread threads[3];
    for (size_t i = 0; i < 3; ++i) {
      others[i].out.clear(), others[i].out.reserve(1 << 20);
      const auto work = [&, i] { part(others[i], count * (i + 1) / 4, count * (i + 2) / 4); };
      try {
        threads[i] = std::thread(work);
      } catch (const std::system_error&) { work(); }
    }
    part(to, 0, count / 4);
    for (auto& t : threads)
      if (t.joinable()) t.join();
    to.done();
    for (auto& other : others) other.done();
  } else {
    part(to, 0, count);
    to.done();
  }
}
void writeVariables(zCParser* p, zCArchiver* ar) {
  if (Lines::fits(ar)) writeVariables(p, Lines(ar));
  else if (Safe::fits(ar)) writeVariables(p, Safe(ar));
  else writeVariables(p, Values(ar));
}
// Mode 2: the engine and we write into memory, in both forms.
void compareVariables(zCParser* p) {
  for (zTArchiveMode kind : { zARC_MODE_ASCII, zARC_MODE_BINARY_SAFE }) {
    zCBuffer buffers[2] = { zCBuffer(8u << 20), zCBuffer(8u << 20) };
    double took[2];
    for (int mine = 0; mine < 2; ++mine) {
      zCArchiver* ar = zarcFactory->CreateArchiverWrite(&buffers[mine], kind, 1, 0);
      ar->WriteInt("day", 1);
      const double start = now();
      if (mine) writeVariables(p, ar);
      else variables(p, 0, ar);
      took[mine] = now() - start;
      ar->WriteInt("guilds", 1);
      ar->Close();
      ar->Release();
    }
    // Without the head: the date has no leading zeros, so its length changes with the time.
    const char* text[2];
    Word sizes[2], head[2];
    for (int k = 0; k < 2; ++k) {
      char* const all = reinterpret_cast<char*>(buffers[k].buffer);
      text[k] = std::strstr(all, "\nEND\n") + 5;
      head[k] = Word(text[k] - all);
      sizes[k] = buffers[k].size_byte - head[k];
      if (kind == zARC_MODE_BINARY_SAFE) *reinterpret_cast<Word*>(all + head[k] + 8) -= head[k];  // where the names are, counted from the start of the file
    }
    const auto [a, b] = text;
    const auto [size, ours] = sizes;
    if (head[0] != head[1])
      log("  the date of the engine and ours: %.19s and %.19s", std::strstr(reinterpret_cast<char*>(buffers[0].buffer), "date ") + 5,
          std::strstr(reinterpret_cast<char*>(buffers[1].buffer), "date ") + 5);
    Word i = 0;
    while (i < size && i < ours && a[i] == b[i]) ++i;
    if (size != ours || i < size)
      log("WRONG: script variables in mode %d, size %u instead of %u, first difference at %u: '%.40s' instead of '%.40s'", kind, ours, size, i, b + i, a + i);
    else log("  script variables compared in mode %d: %u bytes, %.1f ms instead of %.1f", kind, size, took[1], took[0]);
  }
}
int __fastcall saveVariables(zCParser* p, int edx, zCArchiver* ar) {
  collected();
  index.clear();
  if (!on) return variables(p, edx, ar);
  if (checks()) compareVariables(p);
  const double start = now();
  writeVariables(p, ar);
  variablesTook = now() - start;
  return 1;
}

// ---- The bar draws a frame for every step.
using Percent = void(__fastcall*)(void*, int, int, zSTRING);
Percent percent;
double drawn, barTook;
unsigned bars;
void __fastcall bar(void* view, int edx, int value, zSTRING shown) {
  const double start = now();
  if (on && start - drawn < 100) return;
  percent(view, edx, value, shown);
  drawn = now();
  barTook += drawn - start;
  ++bars;
}

// ---- CGameManager::Write_Savegame takes a second picture and writes SAVEINFO; the Quicksave of zUtilities replaces both right after.
Word quick, quickEnd;  // zUtilities.dll
bool fromQuicksave(void* returnAddress, Word offset) {
  const Word caller = at(returnAddress, offset);
  return on && caller >= quick && caller < quickEnd;
}
void __fastcall takePicture(zCRenderer* renderer, int, zCTextureConvert* to) {
  again = writing::frames && fromQuicksave(_AddressOfReturnAddress(), 0xA8);
  if (!again) virt<int>(renderer, 0x120, to);
}
// The box of the save screen would only flash and wait for the display. zUtilities tells about the Quicksave by itself.
int screen;
void __fastcall openScreen(oCGame* game, int, int shown) {
  screen = shown;
  if (!again) virt(game, 0x9C, shown);
}
using Picture = void(__fastcall*)(oCSavegameInfo*, int, zCTextureConvert*);
Picture picture;
void __fastcall writePicture(oCSavegameInfo* info, int edx, zCTextureConvert* from) {
  if (!again) picture(info, edx, from);
}
bool hookPicture() {
  const unsigned char capture[] = { 0xFF, 0x90, 0x20, 0x01, 0x00, 0x00 };
  auto* dll = reinterpret_cast<char*>(GetModuleHandleA("ZUTILITIES.DLL"));
  if (!dll || !same(0x0042A5BC, capture, 6) || at<unsigned char>(reinterpret_cast<void*>(0x0042A5D3), 0) != 0xE8) return false;
  const auto* pe = reinterpret_cast<IMAGE_NT_HEADERS*>(dll + reinterpret_cast<IMAGE_DOS_HEADER*>(dll)->e_lfanew);
  if (pe->FileHeader.TimeDateStamp != 0x6B280963) return false;  // another version may not write them
  quick = Word(dll);
  quickEnd = quick + pe->OptionalHeader.SizeOfImage;
  const unsigned char nothing = 0x90, open[] = { 0xFF, 0x90, 0x9C, 0x00, 0x00, 0x00 };
  if (same(0x006C527D, open, 6)) {
    call(0x006C527D, reinterpret_cast<void*>(&openScreen));
    write(0x006C5282, &nothing, 1);
  }
  call(0x0042A5BC, reinterpret_cast<void*>(&takePicture));
  write(0x0042A5C1, &nothing, 1);
  picture = reinterpret_cast<Picture>(call(0x0042A5D3, reinterpret_cast<void*>(&writePicture)));
  return true;
}
}

// GD3D11 links every item again when its picture is taken off, unless the save screen is there.
void slow() {
  if (again && !ogame->save_screen) virt(ogame, 0x9C, screen);
}
// Nobody changes a constant text while the world is archived.
void begin() {
  if (!on || !find || collector) return;
  try {
    collector = new std::thread(collectBeside);
  } catch (const std::system_error&) {}  // no room for another thread: findText() does it
}
void report() {
  collected();
  index.clear();
  log("  quest log: %u lines, %.1f ms; script variables %.1f ms; bar drawn %u times, %.1f ms", logged, logTook, variablesTook, bars, barTook);
  logTook = variablesTook = barTook = 0;
  logged = bars = 0;
}

void hook() {
  std::string left;
  if (!hookLog()) left += " log";
  const unsigned char save[] = { 0xE8, 0xF9, 0x12, 0x0D, 0x00 }, first[] = { 0x6A, 0xFF, 0x68, 0x6A, 0xAE };  // 00796C40, and nobody in between
  if (!std::memcmp(beneath(0x00796C40), first, 5) && untouched(0x00796C47, 0x522, 0xFFB2C3F4) && same(0x006C5942, save, 5))
    variables = reinterpret_cast<Variables>(call(0x006C5942, reinterpret_cast<void*>(&saveVariables)));
  else left += " variables";
  for (Word site :
       { 0x006C52B2u, 0x006C535Bu, 0x006C53A3u, 0x006C548Au, 0x006C56F7u, 0x006C5833u, 0x006C59B5u, 0x006C5AD0u, 0x00627539u, 0x00627910u, 0x00627B96u })
    if (at<unsigned char>(reinterpret_cast<void*>(site), 0) == 0xE8) percent = reinterpret_cast<Percent>(call(site, reinterpret_cast<void*>(&bar)));
  if (!hookPicture()) left += " picture";
  log("shortcuts of the save%s%s", left.empty() ? ": all" : " that stay with the engine:", left.c_str());
}
}
