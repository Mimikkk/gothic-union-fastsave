// Variables of the scripts: the engine reads them back as text, name by name. Here they come from memory.
#include "common.hpp"
#include "extras.hpp"
#include "variables.hpp"
#include <algorithm>
#include <string>
#include <vector>

using namespace Gothic_II_Addon;

namespace quickload {
namespace {
constexpr Word SaveSite = 0x006C5942, LoadSite = 0x006C6D5D;

struct Memory {
  std::vector<int> symbols, values;   // places in the symbol table; as many values per symbol as it has elements
  std::vector<zCPar_Symbol*> owners;
  std::vector<Word> kinds;            // number of elements, type and flags
  Word from = 0, to = 0;              // where they are in SAVEDAT.SAV
} taken, kept;

using Pass = int(__fastcall*)(zCParser*, int, zCArchiver&);
Pass save, load;

// What SaveGlobalVars picks: numbers without any flag. Texts, floats and instances are never in a savegame.
Word kind(zCPar_Symbol* s) { return at(s, 0x20) & 0x3FFFFF; }
bool variable(zCPar_Symbol* s) { return s && (kind(s) & 0x3FF000) == 0x2000 && s->ele; }
int* place(zCPar_Symbol* s) { return s->ele > 1 ? s->intdata : &s->single_intdata; }   // as zCPar_Symbol::SetValue

// SAVEDAT.SAV is BinSafe in Gothic II, the scripts of Archolos make it ASCII. Both hold one entry after another and have
// the functions for the position in the same slots of the virtual table.
constexpr Word Ascii = 0x008319DC, BinSafe = 0x008316D4;
zCArchiverGeneric* known(zCArchiver& ar) {
  auto* a = static_cast<zCArchiverGeneric*>(&ar);
  return at(a, 0) == BinSafe || (at(a, 0) == Ascii && !a->binaryMode) ? a : nullptr;
}

// The first bytes of an entry: a number with its value, or raw data.
std::string entry(zCArchiverGeneric* in, const char* name, const int* number) {
  if (at(in, 0) == Ascii) return std::string(name) + (number ? "=int:" + std::to_string(*number) + "\n" : "=raw:");
  Word unused = 0;
  const int index = reinterpret_cast<int(__thiscall*)(void*, const char*, Word*, int)>(0x00521800)(at<void*>(in, 0x98), name, &unused, -1);   // the names are listed once
  std::string out(1, char(zARC2_ID_HASH));
  out.append(reinterpret_cast<const char*>(&index), 4);
  out += char(number ? zARC2_ID_INTEGER : zARC2_ID_RAW);
  if (number) out.append(reinterpret_cast<const char*>(number), 4);
  return out;
}

// The engine finds every variable by its name, so each name has to lead to its own symbol. Looked up once for a table.
bool named(zCPar_SymbolTable& table) {
  static void* seen;
  static int size;
  static bool fine;
  if (seen != table.table.parray || size != table.table.GetNum()) {
    seen = table.table.parray;
    size = table.table.GetNum();
    fine = std::all_of(table.table.parray, table.table.parray + size, [&](zCPar_Symbol* s) {
      if (!variable(s)) return true;
      zSTRING name = s->name;
      return table.GetSymbol(name.Upper()) == s;   // as the engine does
    });
    if (!fine) log("variables: a name leads to another symbol, the engine reads them");
  }
  return fine;
}

int __fastcall saveVariables(zCParser* scripts, int edx, zCArchiver& ar) {
  taken = {};
  auto* out = extras::on ? known(ar) : nullptr;
  const Word from = out ? out->StoreGetPos() : 0;
  const int result = save(scripts, edx, ar);
  if (!out) return result;
  const double start = now();
  auto& table = scripts->symtab;
  if (!named(table)) return result;
  taken.from = from;
  taken.to = out->StoreGetPos();
  for (int i = 0; i < table.table.GetNum(); ++i)
    if (auto* s = table.table[i]; variable(s)) {
      taken.symbols.push_back(i);
      taken.owners.push_back(s);
      taken.kinds.push_back(kind(s));
      taken.values.insert(taken.values.end(), place(s), place(s) + s->ele);
    }
  log("  variables: %u symbols kept in %.2f ms", unsigned(taken.symbols.size()), now() - start);
  return result;
}

// LoadGlobalVars of the engine or of zParserExtender: both only read values. Somebody else's could do more, so it has to run.
bool understood() {
  constexpr Word Function = 0x00797170;
  const unsigned char original[] = {0x6A, 0xFF, 0x68, 0x3B, 0xAF}, *first = beneath(Function);
  if (!std::memcmp(first, original, sizeof(original))) return true;
  if (*first != 0xE9) return false;
  HMODULE owner{};
  const Word to = Function + 5 + *reinterpret_cast<const int*>(first + 1);
  return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const char*>(to), &owner) && owner == GetModuleHandleA("zParserExtender.dll");
}

bool begins(zCArchiverGeneric* in, Word where, const std::string& wanted) {
  std::string there(wanted.size(), 0);
  in->RestoreSeek(where);
  in->RestoreBuffer(there.data(), there.size());
  return there == wanted;
}

// Nothing is kept when the engine loaded this savegame before. The file lists the variables in the order of the symbol table.
bool collect(zCPar_SymbolTable& table, zCArchiverGeneric* in) try {
  const std::string file = content(savegameFolder() + "/SAVEDAT.SAV");
  variables::List list;
  Memory found;
  found.from = in->RestoreGetPos();
  if (!variables::read(file.data(), Word(file.size()), found.from, at(in, 0) == Ascii, list)) {
    if (checks()) log("WRONG variables: this savegame cannot be read");
    return false;
  }
  if (!named(table)) return false;
  found.to = list.to;
  const auto older = [&] { return log("  variables: other scripts wrote this savegame, with %u of them", unsigned(list.names.size())), false; };
  size_t next = 0;
  for (int i = 0; i < table.table.GetNum(); ++i) {
    auto* s = table.table[i];
    if (!variable(s)) continue;
    if (next == list.names.size() || list.names[next] != s->name.ToChar() || list.counts[next] != int(s->ele)) return older();
    ++next;
    found.symbols.push_back(i);
    found.owners.push_back(s);
    found.kinds.push_back(kind(s));
  }
  if (next != list.names.size()) return older();
  found.values = std::move(list.values);
  kept = std::move(found);
  return true;
} catch (const std::bad_alloc&) { return false; }   // the engine reads them

// The same savegame and the same symbols as when they were kept?
bool fits(zCPar_SymbolTable& table, zCArchiverGeneric* in) {
  if (!in || !understood() || (kept.symbols.empty() && !collect(table, in)) || in->RestoreGetPos() != kept.from) return false;
  const int count = int(kept.symbols.size());
  const bool found = begins(in, kept.from, entry(in, "numSymbols", &count)) && begins(in, kept.to, entry(in, "guildTable", nullptr));
  in->RestoreSeek(kept.from);
  if (!found) return false;
  for (size_t i = 0; i < kept.symbols.size(); ++i) {
    const int n = kept.symbols[i];
    if (n >= table.table.GetNum() || table.table[n] != kept.owners[i] || kind(kept.owners[i]) != kept.kinds[i]) return false;
  }
  return true;
}

void put(const std::vector<int>& values) {
  const int* from = values.data();
  for (auto* s : kept.owners) {
    std::copy_n(from, s->ele, place(s));
    from += s->ele;
  }
}

// Test only: every symbol of any kind with all it holds.
struct Contents {
  std::vector<char> bytes;
  std::vector<size_t> ends;
  explicit Contents(zCPar_SymbolTable& table) {
    const auto add = [&](const void* data, size_t size) { bytes.insert(bytes.end(), static_cast<const char*>(data), static_cast<const char*>(data) + size); };
    for (int i = 0; i < table.table.GetNum(); ++i) {
      if (auto* s = table.table[i]) {
        add(&s->next, sizeof(*s) - offsetof(zCPar_Symbol, next));
        const bool own = !(s->flags & zPAR_FLAG_CLASSVAR) && s->adr;
        if (own && s->ele > 1 && (s->type == zPAR_TYPE_INT || s->type == zPAR_TYPE_FLOAT)) add(s->intdata, s->ele * 4);
        if (own && s->type == zPAR_TYPE_STRING)
          for (unsigned k = 0; k < s->ele; ++k) add(s->stringdata[k].ToChar(), s->stringdata[k].Length() + 1);
      }
      ends.push_back(bytes.size());
    }
  }
  std::pair<const char*, size_t> of(size_t i) const { return {bytes.data() + (i ? ends[i - 1] : 0), ends[i] - (i ? ends[i - 1] : 0)}; }
};

// Mode 2: fast way, back to where it began, the engine's way. Nothing in the whole symbol table may differ.
int compare(zCParser* scripts, int edx, zCArchiver& ar, zCArchiverGeneric* in) {
  auto& table = scripts->symtab;
  std::vector<int> before;
  for (auto* s : kept.owners) before.insert(before.end(), place(s), place(s) + s->ele);
  const double start = now();
  put(kept.values);
  const double done = now();
  const Contents mine(table);
  put(before);
  const double again = now();
  const int result = load(scripts, edx, ar);
  const double end = now();
  const Contents engine(table);
  unsigned wrong = 0;
  for (size_t i = 0; i < (std::max)(mine.ends.size(), engine.ends.size()); ++i) {
    const bool there = i < mine.ends.size() && i < engine.ends.size();
    if (there && mine.of(i).second == engine.of(i).second && !std::memcmp(mine.of(i).first, engine.of(i).first, mine.of(i).second)) continue;
    if (++wrong <= 20) log("WRONG variable %s", there ? table.table[int(i)]->name.ToChar() : "count");
  }
  if (in->RestoreGetPos() != kept.to) log("WRONG place in SAVEDAT.SAV after the variables: %u, not %u", unsigned(in->RestoreGetPos()), kept.to);
  unsigned changed = 0;
  for (size_t i = 0; i < before.size(); ++i) changed += before[i] != kept.values[i];
  log("  variables: %u wrong of %u symbols, %u bytes compared, %u of %u values were not right before; %.2f ms, the engine %.1f ms", wrong, unsigned(engine.ends.size()), unsigned(engine.bytes.size()), changed,
    unsigned(before.size()), done - start, end - again);
  return result;
}

int __fastcall loadVariables(zCParser* scripts, int edx, zCArchiver& ar) {
  const double start = now();
  auto* in = known(ar);
  if (!fast() || !fits(scripts->symtab, in)) {
    if (fast() && checks() && !kept.symbols.empty()) log("WRONG variables: what was kept does not fit this savegame");
    const int result = load(scripts, edx, ar);
    log("  variables: read by the engine in %.1f ms", now() - start);
    return result;
  }
  if (checks()) return compare(scripts, edx, ar, in);
  put(kept.values);
  variablesRead();
  in->RestoreSeek(kept.to);   // the guilds are next
  log("  variables: %u values in %.2f ms", unsigned(kept.values.size()), now() - start);
  return 1;
}

bool hook() {
  const unsigned char loadCall[] = {0xE8, 0x0E, 0x04, 0x0D, 0x00};
  if (at<unsigned char>(reinterpret_cast<void*>(SaveSite), 0) != 0xE8 || !same(LoadSite, loadCall, 5)) return false;
  named(parser->symtab);
  save = reinterpret_cast<Pass>(call(SaveSite, reinterpret_cast<void*>(&saveVariables)));
  load = reinterpret_cast<Pass>(call(LoadSite, reinterpret_cast<void*>(&loadVariables)));
  return true;
}
void saved() {
  kept = std::move(taken);
  taken = {};
}
void forget() { kept = {}; }
}

const Part globals{"globals", &hook, &saved, nullptr, nullptr, nullptr, &forget};
}
