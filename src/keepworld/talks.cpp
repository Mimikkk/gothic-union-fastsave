// Dialogs: every one is made again, twice, although a savegame holds only whether it was told. The list stays here, and every
// dialog gets back what its script instance says: scripts change who offers it and its description while the game runs.
#include "common.hpp"
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace Gothic_II_Addon;

namespace quickload {
namespace {
constexpr Word Text = 0x008319DC, BinSafe = 0x008316D4;  // SAVEDAT.SAV: Archolos has text, Gothic II has BinSafe
bool on, fresh;                                          // fresh: the list is as the engine would have made it at the start of this load
std::vector<oCInfo*> live;                               // their instance calls functions, so only the engine can run it
zCPar_Symbol* last;                                      // of the list
double took;
void* destroyed;  // what the engine calls to destroy the list

zCPar_Symbol* symbol(int index) {
  auto& all = parser->symtab.table;
  return index >= 0 && index < all.GetNum() ? all[index] : nullptr;
}
bool equal(const zSTRING& a, const zSTRING& b) { return a.Length() == b.Length() && !std::memcmp(a.ToChar(), b.ToChar(), a.Length()); }

// The dialog as its constructor and its script instance leave it. False when the instance does more than fill in constants.
bool renew(oCInfo* info, zCPar_Symbol* instance) {
  struct Value {
    int number;
    int* place;
    int get() const { return place ? *place : number; }
  } stack[4];
  auto& pd = info->pd;
  pd.npc = pd.nr = pd.conditions = pd.information = -1;
  pd.important = pd.trade = pd.permanent = 0;
  static const zSTRING none;
  const zSTRING* text = &none;
  int depth = 0;
  for (const unsigned char* code = parser->stack.stack + instance->single_intdata;;) {
    const int what = *code++;
    if (what == zPAR_TOK_PUSHINT || what == zPAR_TOK_PUSHVAR) {
      if (depth == 4) return false;
      const int value = *reinterpret_cast<const int*>(code);
      code += 4;
      Value& top = stack[depth++] = { value, nullptr };
      if (what == zPAR_TOK_PUSHINT) continue;
      zCPar_Symbol* from = symbol(value);
      if (!from || from->ele != 1) return false;
      if (from->flags & zPAR_FLAG_CLASSVAR) top.place = reinterpret_cast<int*>(reinterpret_cast<char*>(&pd) + from->offset);
      else if (!(from->flags & zPAR_FLAG_CONST)) return false;
      else if (from->type == zPAR_TYPE_INT) top.place = &from->single_intdata;
      else if (from->type == zPAR_TYPE_STRING) top.place = static_cast<int*>(from->adr);
      else return false;
      continue;
    }
    if (what == zPAR_TOK_RET) {
      if (!equal(pd.description, *text)) pd.description = *text;
      return !depth;
    }
    if (depth < 2) return false;
    const Value to = stack[--depth], from = stack[--depth];
    if (what == zPAR_OP_PLUS) stack[depth++] = { to.get() + from.get(), nullptr };
    else if ((what == zPAR_OP_IS || what == zPAR_TOK_ASSIGNFUNC) && to.place) *to.place = from.get();
    else if (what == zPAR_TOK_ASSIGNSTR && to.place == reinterpret_cast<int*>(&pd.description) && from.place)
      text = reinterpret_cast<const zSTRING*>(from.place);
    else return false;
  }
}

// Unarchive of the engine or of zParserExtender: both only make the list. Somebody else's could do more, so it has to run.
bool understood(oCInfoManager* all) {
  constexpr Word Function = 0x00703240;
  const unsigned char original[] = { 0x64, 0xA1, 0x00, 0x00, 0x00 };
  const Word to = at<Word>(at<void*>(all, 0), 4);  // zParserExtender puts its own function into the virtual table
  if (to == Function) return !std::memcmp(beneath(Function), original, sizeof(original));
  HMODULE owner{};
  return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const char*>(to), &owner) &&
         owner == GetModuleHandleA("zParserExtender.dll");
}

// Instead of the destructor and the constructor of the list in oCGame::ClearGameState.
bool __fastcall keepList(oCInfoManager* all) {
  fresh = false;
  if (!on || !fast() || !understood(all)) return false;
  const double start = now();
  live.clear();
  last = nullptr;
  for (auto* n = all->infoList.next; n; n = n->next) {
    oCInfo* info = n->data;
    zCPar_Symbol* instance = last = symbol(info->instance);
    // A name that only a savegame knows: the engine drops it here.
    if (!instance || instance->type != zPAR_TYPE_INSTANCE || !equal(instance->name, info->name)) return false;
    info->told = 0;
    if (info->listChoices.next) info->RemoveAllChoices();
    instance->offset = int(&info->pd);
    if (!renew(info, instance)) live.push_back(info);
  }
  zCPar_Symbol::SetUseInstance(last);  // as after the constructor
  fresh = true;
  took = now() - start;
  return true;
}
__declspec(naked) void listSite() {
  __asm {
    push ecx
    call keepList
    pop ecx
    test al, al
    jnz kept
    jmp destroyed
  kept:
    mov eax, edi
    mov dword ptr [esp], 0x006C60D1  // behind the constructor, which left the list in eax
    ret
  }
}

// Everything that oCInfoManager::Archive wrote, in one piece. Leaves the archive behind it, or untouched when it is different.
bool readTold(oCInfoManager* all, zCArchiver& ar) {
  const bool text = at<Word>(&ar, 0) == Text;
  if (text ? static_cast<zCArchiverGeneric&>(ar).binaryMode : at<Word>(&ar, 0) != BinSafe) return false;
  const auto entry = [&](const char* name, char type) {
    const int index = static_cast<zCArchiverBinSafe&>(ar).ResolveAndPosEntry(name);
    return char(zARC2_ID_HASH) + std::string(reinterpret_cast<const char*>(&index), 4) + type;
  };
  const std::string flag = text ? "Told=bool:" : entry("Told", zARC2_ID_int), name = text ? "\nInstName=string:" : entry("InstName", zARC2_ID_STRING);
  const Word value = text ? 1 : 4, length = text ? 0 : 2, end = text;  // bytes of the flag, of the length of a name, behind a name
  Word size = 0;
  int count = 0, written = 0;
  for (auto* n = all->infoList.next; n; n = n->next, ++count) size += flag.size() + value + name.size() + length + n->data->name.Length() + end;
  const auto start = ar.RestoreGetPos();
  ar.ReadInt("NumOfEntries", written);
  std::vector<char> data(size + 4);
  if (written == count) ar.RestoreBuffer(data.data(), size);
  const char* p = data.data();
  const auto next = [&](const void* wanted, Word bytes) {
    if (std::memcmp(p, wanted, bytes)) return false;
    p += bytes;
    return true;
  };
  for (auto* n = all->infoList.next; n && written == count; n = n->next) {
    const zSTRING& own = n->data->name;
    const int letters = own.Length();
    if (!next(flag.data(), flag.size())) break;
    const int told = text ? *p - '0' : *reinterpret_cast<const int*>(p);
    p += value;
    if ((told != 0 && told != 1) || !next(name.data(), name.size()) || !next(&letters, length) || !next(own.ToChar(), letters) || !next("\n", end)) break;
    n->data->told = told;
  }
  if (size && p == data.data() + size) return true;
  ar.RestoreSeek(start);
  return false;
}

void compare(oCInfoManager* all, zCArchiver& ar, unsigned start) {
  const auto end = ar.RestoreGetPos();
  ar.RestoreSeek(start);
  auto* wanted = new oCInfoManager(parser);
  wanted->Unarchive(ar);
  if (ar.RestoreGetPos() != end) log("WRONG dialogs: the archive is at %u, the engine leaves it at %u", unsigned(end), unsigned(ar.RestoreGetPos()));
  unsigned count = 0, told = 0, wrong = 0;
  auto *a = all->infoList.next, *b = wanted->infoList.next;
  for (; a && b; a = a->next, b = b->next, ++count) {
    const oCInfo &x = *a->data, &y = *b->data;
    told += y.told;
    const char* what = !equal(x.name, y.name)                       ? "name"
                       : x.told != y.told                           ? "told"
                       : x.instance != y.instance                   ? "instance"
                       : x.pd.npc != y.pd.npc                       ? "npc"
                       : x.pd.nr != y.pd.nr                         ? "nr"
                       : x.pd.important != y.pd.important           ? "important"
                       : x.pd.conditions != y.pd.conditions         ? "condition"
                       : x.pd.information != y.pd.information       ? "information"
                       : x.pd.trade != y.pd.trade                   ? "trade"
                       : x.pd.permanent != y.pd.permanent           ? "permanent"
                       : !equal(x.pd.description, y.pd.description) ? "description"
                       : x.listChoices.next || y.listChoices.next   ? "choices"
                                                                    : nullptr;
    if (what && wrong++ < 20) log("WRONG dialog %u: %s of %s, the engine has %s", count, what, x.name.ToChar(), y.name.ToChar());
  }
  if (a || b) log("WRONG dialogs: %s are left", a ? "ours" : "the engine's");
  delete wanted;
  for (a = all->infoList.next; a; a = a->next) symbol(a->data->instance)->offset = int(&a->data->pd);
  log("  dialogs compared: %u, told %u, different %u", count, told, wrong);
}

// Instead of oCInfoManager::Unarchive in oCGame::LoadSavegame.
void __fastcall readList(oCInfoManager* all, int, zCArchiver& ar) {
  const double start = now();
  const bool ours = fresh;
  fresh = false;
  if (ours)
    for (oCInfo* info : live) parser->CreateInstance(info->instance, &info->pd);
  const double called = now();
  const auto from = ar.RestoreGetPos();
  if (!ours || !fast() || !readTold(all, ar)) {
    all->Unarchive(ar);
    log("  dialogs: the engine reads them, %.1f ms", now() - start);
    return;
  }
  const double read = now();
  if (checks()) compare(all, ar, unsigned(from));
  zCPar_Symbol::SetUseInstance(last);  // as after the engine's last one
  log("  dialogs: list %.1f, %u with functions %.1f, told %.1f ms", took, unsigned(live.size()), called - start, read - called);
}

bool hook() {
  const unsigned char destroy[] = { 0xE8, 0x82, 0xC6, 0x03, 0x00, 0x57 },
                      create[] = { 0xE8, 0x23, 0xC3, 0x03, 0x00, 0xEB, 0x02, 0x33, 0xC0, 0xB9, 0x84, 0x13, 0xAB, 0x00 },
                      read[] = { 0x8B, 0x11, 0x56, 0xFF, 0x52, 0x04, 0x56 };
  if (!same(0x006C6099, destroy, sizeof(destroy)) || !same(0x006C60C8, create, sizeof(create)) || !same(0x006C6D18, read, sizeof(read))) return false;
  destroyed = call(0x006C6099, &listSite);
  const unsigned char argument = 0x56;  // push esi
  write(0x006C6D18, &argument, 1);
  call(0x006C6D19, &readList);
  return true;
}
void begin() { on = true; }
void end() { on = false; }
}
// Only a savegame with text names the number, those of Archolos. Gothic II reads its few dialogs in no time.
bool otherScripts() {
  char start[512]{};
  std::ifstream(savegameFolder() + "/SAVEDAT.SAV", std::ios::binary).read(start, sizeof(start) - 1);
  const char* number = std::strstr(start, "\nNumOfEntries=int:");
  int count = 0;
  for (auto* n = ogame->infoman->infoList.next; n; n = n->next) ++count;
  return number && std::atoi(number + 18) != count;
}
const Part talks{ "talks", hook, nullptr, begin, nullptr, end, end };
}
