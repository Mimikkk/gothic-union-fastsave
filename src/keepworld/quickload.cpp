// Quickload that keeps the world and puts back only what changed since the last Quicksave. The engine's own load runs as always
// (scripts, quests, plugins, EnterWorld); only oCWorld::LoadWorld inside it is replaced, and only while the snapshot fits.
#include "quickload.hpp"
#include "common.hpp"
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <windows.h>
#include <xmmintrin.h>
#include <Union/Hook.h>
#include <ZenGin/zGothicAPI.h>
#include "blocks.hpp"
#include "extras.hpp"
#include "writing.hpp"
#include "sparse.hpp"

using namespace Gothic_II_Addon;

namespace quickload {
unsigned skipped;
namespace {
const Part* const parts[] = { &fires, &ways, &globals, &talks, &view };
bool working[std::size(parts)];
bool keeping;  // the load that runs keeps the world
template <class... A> void tell(void (*Part::*what)(A...), A... args) {
  for (size_t i = 0; i < std::size(parts); ++i)
    if (working[i] && !(skipped >> i & 1) && parts[i]->*what) (parts[i]->*what)(args...);
}
int mode;  // 0 off, 1 on, 2 on and compared with the snapshot after every load, 3 on with a profile of every load, 4 only the times of the engine's way, 5 the snapshot always fails

bool derived(void* type, Word wanted) {
  for (void* c = type; c; c = at<void*>(c, 0x3C))
    if (Word(c) == wanted) return true;
  return false;
}
bool is(zCObject* o, Word wanted) { return derived(o->_GetClassDef(), wanted); }
constexpr Word Fire = 0x00AB1698, Npc = 0x00AB1E20, MobInter = 0x00AB19A0, Item = 0x00AB1168, Spot = 0x00AB6648, Camera = 0x008D0FB8;

// ---- One archive that is rewound after every object: each object becomes a block of its own.
// Other objects of the world are written as a reference to their entry, everything else a vob owns goes into its block.
using blocks::Base;  // numbers below are the private objects of one block, above are entries
struct Writer {
  zCArchiverGeneric* ar = nullptr;
  zCBuffer* buffer = nullptr;
  Word start = 0;
  int number = -1;  // the object being written, as others refer to it
  std::vector<char> header;

  sparse::Table* table() { return reinterpret_cast<sparse::Table*>(&ar->writeObjectList); }
  void open(unsigned expected) {
    ar = static_cast<zCArchiverGeneric*>(zarcFactory->CreateArchiverWrite(zARC_MODE_BINARY, 1, 0));
    buffer = ar->cbuffer;
    start = buffer->pos_byte;
    header.assign(buffer->buffer, buffer->buffer + start);
    sparse::grow(table(), expected * 3 + 1000);
    resume();
  }
  void resume() { blocks::keepVisuals(true); }
  void pause() {
    rewind();
    number = -1;
    blocks::keepVisuals(false);
  }
  // sparse::find() stops at an entry that was taken out, and the object may be behind it.
  static sparse::Entry* look(sparse::Table* t, void* key) {
    for (sparse::Probe probe(key, t->size);; probe.next()) {
      auto& e = t->entries[probe.slot];
      if (!(e.refs & ~sparse::Used)) return nullptr;
      if (e.refs & sparse::Used && e.key == key) return &e;
    }
  }
  void announce(zCObject* o, int entry) {
    auto* t = table();
    auto* e = look(t, o);
    if (!e) {
      const Word slot = sparse::insert(t, o);  // may give the table new entries
      e = &t->entries[slot];
    }
    e->object = o;
    e->index = Base + entry;
  }
  static void erase(sparse::Table* t, void* key) {
    for (sparse::Probe probe(key, t->size);; probe.next()) {
      auto& e = t->entries[probe.slot];
      const bool found = e.refs & sparse::Used && e.key == key;
      --e.refs;
      if (found) e.refs &= ~sparse::Used;
      if (!(e.refs & ~sparse::Used)) --t->filled;
      if (found) return;
    }
  }
  void rewind() {
    for (int i = ar->objectList.numInArray; i--;) {
      zCObject* o = ar->objectList[i];
      if (!i && number >= 0) announce(o, number);
      else erase(table(), o);
      --o->refCtr;
    }
    ar->objectList.numInArray = 0;
    buffer->pos_byte = buffer->size_byte = start;
    buffer->pos_bit = buffer->size_bit = start * 8;
  }
  // The block stays valid until the next call. entry: the number under which the object was announced, or -1.
  std::pair<const char*, Word> write(zCObject* o, int entry) {
    rewind();
    number = entry;
    reinterpret_cast<void(__fastcall*)(void*, const char*, zCObject*)>(0x00524C10)(ar, "", o);  // even though it is known already
    return { reinterpret_cast<char*>(buffer->buffer) + start, buffer->pos_byte - start };
  }
  void drop(zCObject* o) {
    if (ar && look(table(), o)) erase(table(), o);
  }
  void close() {  // after pause()
    if (!ar) return;
    auto* t = table();  // the engine would take the objects out one by one
    t->entries[0].refs = t->filled = 0;
    t->size = 1;
    ar->Close();
    ar->Release();
    ar = nullptr;
  }
  static void patch(Word address, void* value) {
    DWORD old;
    VirtualProtect(reinterpret_cast<void*>(address), 4, PAGE_READWRITE, &old);
    *reinterpret_cast<void**>(address) = value;
    VirtualProtect(reinterpret_cast<void*>(address), 4, old, &old);
  }
};

// The entries that a block refers to: chunks of the class "\xA7", [4 length][2 version][4 number][name\0][class\0].
void references(const char* data, Word size, std::vector<int>& out) {
  for (const char* p = data; (p = static_cast<const char*>(std::memchr(p, '\xA7', data + size - p))); ++p) {
    if (p + 1 >= data + size || p[1] || p - data < 12 || p[-1]) continue;
    const char* name = p - 1;
    while (name > data && name[-1] >= 0x20 && p - name < 64) --name;
    for (; name < p - 1; ++name) {
      const char* chunk = name - 10;
      if (chunk < data) continue;
      Word length;
      int index;
      std::memcpy(&length, chunk, 4);
      std::memcpy(&index, chunk + 6, 4);
      if (length != Word(p + 2 - chunk) || index < Base || index > Base + 0x100000) continue;
      out.push_back(index - Base);
      break;
    }
  }
}

Writer pen;  // open as long as there is a snapshot, so that it knows every object of it

struct Entry {
  zCVob* vob = nullptr;
  unsigned char awake = 0;  // zTVobSleepingMode
  int parent = -1;          // -1 = child of the world, -2 = asleep, not in the tree
  Word from = 0, size = 0;  // block in the blob
  bool hidden = false;      // never saved (effects, camera); only its presence is known
  bool npc = false, spot = false;
  bool renew = false;  // never stays: it may have something of another time that no savegame holds
  zCClassDef* type = nullptr;
  unsigned long long print = 0;  // of the state that the block holds
};
constexpr Word Awake = 0x10C;
struct Spawn {
  int npc;
  zVEC3 pos;
  float timer;
};

std::vector<Entry> entries;  // parents come before their children
blocks::Bytes& blob = blocks::bytes;
std::string head;  // of an archive without objects
std::vector<Spawn> spawns;
std::pair<Word, Word> sky, player2;               // sky and cutscene player, blocks in the blob
int worldId;                                      // the block of the world itself
blocks::Index& known = blocks::known;             // living object -> entry
std::unordered_map<int, std::vector<int>> links;  // entry -> the entries its block refers to
oCWorld* home;
const void* homeNet;            // its way net: a new game keeps the world and its name, but not this
auto& homeFile = *new zSTRING;  // the same object may hold another map later
int slot = -1;
bool saving, armed;
double began;  // of the load
int loadingSlot = -1;

// ---- What changes often and is plain data goes back into the living object. The bytes are compared again afterwards.
constexpr Word StateFields[] = { 0x94, 0x98, 0x9C, 0xAC, 0xB0, 0xB4, 0xB8, 0xBC, 0xC0 };
constexpr Word BodyFields[] = { 0x7C, 0x80, 0x88, 0x9C, 0xA0, 0x14C, 0x150, 0x154, 0x158, 0x15C, 0x160 };  // of oCAniCtrl_Human, the ones it archives
constexpr Word Ai = 0xC0, Events = 0xFC, Collision = 0x11C, Floor = 0xC0;  // Floor: floorY, waterY and ceilY of the collision object
constexpr Word ScriptFields[] = {
  0x20C, 0x210, 0x214, 0x218, 0x21C, 0x220, 0x224, 0x228, 0x22C, 0x254, 0x258, 0x25C, 0x280, 0x284, 0x43C
};  // damage, its type, voice, pitch, mass, senses, their range, noFocus
struct Instance {    // what the script of a character gives it and no savegame holds
  zSTRING texts[7];  // name, slot, effect
  int plain[std::size(ScriptFields)];
  float alpha;
  bool faded;
  unsigned long long looks;  // body and head: only the engine can give them back
};
unsigned long long looks(oCNpc* npc);
struct Moves {
  int body[std::size(BodyFields)], floor[3];
};  // a load makes them anew, see blocks::movedOnly()
struct Asleep {  // daily routine, place and controls of a character that is not in the tree
  Moves moves;
  int cleared, active;  // of its event manager
  zSTRING point;
  zMAT4 where;
  zTBBox3D box;
  zTBSphere3D sphere;
  TNpcAIState now, next;
  int plain[9];  // oCNpc_States from lastAIState to aiStatePosition, without the pointers
  zVEC3 place;
  int changes;
  oCRtnEntry *before, *current;
  Instance as;
  bool moved;          // scripts gave it another daily routine
  bool other = false;  // of another savegame: only its block tells, see set()
};
struct Lock {
  int flags;
  zSTRING key, code;
};
// Never destroyed: the engine's memory is gone before this library is.
auto& sleepers = *new std::unordered_map<int, Asleep>;
auto& expected = *new std::unordered_map<int, std::string>;   // see compareExpected()
auto& originals = *new std::unordered_map<int, std::string>;  // of the blocks that remake() changed, as they are in the file
auto& orders = *new std::unordered_map<int, std::string>;     // see keepOrder()
auto& locks = *new std::unordered_map<int, Lock>;
std::unordered_map<int, zCOLOR> flames;                              // lights that flicker; GD3D11 bakes them all again when one of them is a new object
auto& frames = *new std::unordered_map<int, std::vector<zTBBox3D>>;  // of the keys of a camera after a load, see keepFrames()
constexpr Word Lockable = 0x234;

// The camera of the last talk stays in the world. A load gives its keys other places, and only the engine knows which.
bool ofTalk(zCVob* vob) { return is(vob, Camera) && !std::strncmp(vob->GetObjectName().ToChar(), "DIALOGCAM", 9); }
template <class F> void eachKey(zCVob* camera, F f) {
  for (Word list : { 0x17C, 0x188 }) {  // zCCSCamera::posKeys, targetKeys
    auto& keys = at<zCArray<zCVob*>>(camera, list);
    for (int i = 0; i < keys.GetNum(); ++i) f(keys[i]);
  }
}
// A key that went along with a ship: zCCSCamera::Unarchive 0x4BFE44 puts each one back to its first place.
bool keysMoved(zCVob* vob) {
  if (!is(vob, Camera)) return false;
  bool moved = false;
  eachKey(vob, [&](zCVob* key) {
    const zMAT4* place = &at<zMAT4>(key, 0x150);
    zMAT4 beside;
    if (at(vob, 0x124) == 1)
      place = reinterpret_cast<const zMAT4*(__cdecl*)(zMAT4*, const zMAT4*, const zMAT4*)>(0x00478210)(&beside, &vob->trafoObjToWorld, place);
    moved |= std::memcmp(place, &key->trafoObjToWorld, sizeof(zMAT4)) != 0;
  });
  return moved;
}
// zCCSCamera::Unarchive moves a key after its box is made. Read again from a snapshot of that moment, the key would have a box at the new place.
void keepFrames(int i, zCVob* vob) {
  if (!is(vob, Camera)) return;
  auto& kept = frames[i];
  kept.clear();
  eachKey(vob, [&](zCVob* key) { kept.push_back(key->bbox3D); });
}
void putFrames(int i, zCVob* vob) {
  const auto kept = frames.find(i);
  size_t k = 0;
  if (kept != frames.end())
    eachKey(vob, [&](zCVob* key) {
      if (k < kept->second.size()) key->bbox3D = kept->second[k++];
    });
}

// What a loaded character does not have yet: the way it is on, whom its state is about, and what it heard last.
void clearState(oCNpc* npc) {
  if (npc->state.rtnRoute) delete npc->state.rtnRoute;
  npc->state.rtnRoute = nullptr;
  npc->SetRoute(nullptr);                                                // of a walk after the save
  npc->soundVob = nullptr;                                               // not counted, like the two of its last fight, so they may be gone with this load
  if (void* ai = at<void*>(npc, Ai)) at(ai, 0x134) = at(ai, 0x1C4) = 0;  // oCAniCtrl_Human::stopTurnVob, hitTarget
  npc->state.ClearParserReferences();                                    // they are counted: without it the hero of the game before the load would never go
}

// The daily routine that the script instance of a character begins with.
int firstRoutine(oCNpc* npc) {
  static const int field = parser->GetIndex(zSTRING("C_NPC.DAILY_ROUTINE"));
  static std::unordered_map<int, int> known;  // the scripts stay the same
  const auto [entry, added] = known.try_emplace(npc->GetInstance(), 0);
  zCPar_Symbol* instance = parser->GetSymbol(npc->GetInstance());
  if (!added || field < 0 || !instance || instance->type != zPAR_TYPE_INSTANCE) return entry->second;
  int first = 0, number = 0;
  bool ours = false;
  for (const unsigned char* code = parser->stack.stack + instance->single_intdata; *code != zPAR_TOK_RET;) {
    const int what = *code++;
    if (what == zPAR_TOK_ASSIGNFUNC && ours) first = number;
    ours = false;
    if (what < 61 || (what > 69 && what < 75) || (what > 76 && what < 80)) continue;
    const int value = *reinterpret_cast<const int*>(code);
    code += what == 245 ? 5 : 4;  // an array has its index behind it
    if (what == zPAR_TOK_PUSHINT) number = value;
    ours = what == zPAR_TOK_PUSHVAR && value == field;
  }
  return entry->second = first;
}
zSTRING& textOf(oCNpc* npc, int i) { return i < 5 ? npc->name[i] : i == 5 ? npc->slot : npc->effect; }
const char* chars(const zSTRING& text) { return const_cast<zSTRING&>(text).ToChar(); }
// Not in the archive, so equal bytes do not tell that a script changed them.
void keepInstance(oCNpc* npc, Instance& a) {
  for (int i = 0; i < 7; ++i) a.texts[i] = textOf(npc, i);
  for (size_t i = 0; i < std::size(ScriptFields); ++i) a.plain[i] = at<int>(npc, ScriptFields[i]);
  a.alpha = npc->visualAlpha;
  a.faded = npc->visualAlphaEnabled;
  a.looks = looks(npc);
}
void putInstance(oCNpc* npc, const Instance& a) {
  if (npc->spawnPoint.Length()) npc->spawnPoint = "";  // a savegame forgets it, only a new spawn sets it
  for (int i = 0; i < 7; ++i)
    if (zSTRING& now = textOf(npc, i); std::strcmp(now.ToChar(), chars(a.texts[i]))) now = a.texts[i];
  for (size_t i = 0; i < std::size(ScriptFields); ++i) at<int>(npc, ScriptFields[i]) = a.plain[i];
  npc->visualAlpha = a.alpha;
  npc->visualAlphaEnabled = a.faded;
}
// f(place in the character, place in the copy, bytes); parts that the character does not have are left out.
template <class F> void moveParts(oCNpc* npc, Moves& m, F f) {
  void* ai = at<void*>(npc, Ai);
  if (!ai) return;
  for (size_t i = 0; i < std::size(BodyFields); ++i) f(&at(ai, BodyFields[i]), &m.body[i], 4);
  if (void* solid = at<void*>(npc, Collision)) f(&at(solid, Floor), m.floor, sizeof(m.floor));
}
Moves movesOf(oCNpc* npc) {
  Moves m{};
  moveParts(npc, m, [](void* there, void* here, Word size) { std::memcpy(here, there, size); });
  return m;
}
template <class F> void plainParts(oCNpc* npc, Asleep& a, F f) {
  moveParts(npc, a.moves, f);
  if (void* events = at<void*>(npc, Events)) f(&at(events, 0x24), &a.cleared, 4);
  for (int i = 0; i < 9; ++i) f(&at(&npc->state, StateFields[i]), &a.plain[i], 4);
}

void keepPlain(int entry, zCVob* vob, bool asleep) {
  if (asleep) {
    auto* npc = static_cast<oCNpc*>(vob);
    Asleep& a = sleepers[entry];
    plainParts(npc, a, [](void* there, void* here, Word size) { std::memcpy(here, there, size); });
    a.active = npc->eventManager && at(npc->eventManager, 0x28);
    a.point = npc->wpname;
    a.where = npc->trafoObjToWorld;
    a.box = npc->bbox3D;
    a.sphere = npc->bsphere3D;
    a.now = npc->state.curState;
    a.next = npc->state.nextState;
    a.place = npc->state.aiStatePosition;
    a.changes = npc->state.rntChangeCount;
    a.before = npc->state.rtnBefore;
    a.current = npc->state.rtnNow;
    keepInstance(npc, a.as);
    const int first = firstRoutine(npc);
    a.moved = first > 0 && npc->daily_routine > 0 && npc->daily_routine != first;
  } else if (is(vob, MobInter)) {
    if (auto* mob = zDYNAMIC_CAST<oCMobLockable>(vob)) locks[entry] = { at<int>(mob, Lockable), mob->keyInstance, mob->pickLockStr };
  } else if (vob->type == zVOB_TYPE_LIGHT) {
    const auto& light = static_cast<zCVobLight*>(vob)->lightData;
    if (light.colorAniList.GetNum()) flames[entry] = light.lightColor;
  }
}

// The frame of an object in its block: behind length 4, version 2, number 4, %, class name and packed form 4.
const char* frame(const Entry& e) {
  const char* name = blob.data() + e.from + 12;
  return name + std::strlen(name) + 1 + 4;
}

using Routines = std::unordered_map<oCRtnEntry*, oCNpc*>;
Routines routines() {
  Routines out;
  for (auto* i = reinterpret_cast<oCRtnManager*>(0x00AB31C8)->rtnList.next; i; i = i->next) out[i->data] = i->data->npc;
  return out;
}
bool set(oCNpc* npc, const char* block);
bool putBack(int entry, zCVob* vob, const Routines& living) {
  if (const auto found = sleepers.find(entry); found != sleepers.end()) {
    Asleep& a = found->second;
    auto* npc = static_cast<oCNpc*>(vob);
    if (a.other) return set(npc, blob.data() + entries[entry].from);
    const auto valid = [&](oCRtnEntry* r) {
      if (!r) return true;
      const auto owner = living.find(r);
      return owner != living.end() && owner->second == npc;
    };
    if (!valid(a.before) || !valid(a.current)) return false;
    npc->trafoObjToWorld = a.where;
    npc->bbox3D = a.box;
    npc->bsphere3D = a.sphere;
    npc->state.curState = a.now;
    npc->state.nextState = a.next;
    plainParts(npc, a, [](void* there, void* here, Word size) { std::memcpy(there, here, size); });
    if (npc->eventManager) virt(npc->eventManager, 0x44, a.active);  // SetActive: the engine has a list of the active ones
    npc->wpname = a.point;
    npc->state.aiStatePosition = a.place;
    npc->state.rntChangeCount = a.changes;
    npc->state.rtnBefore = a.before;
    npc->state.rtnNow = a.current;
    return true;
  }
  const Entry& e = entries[entry];
  if (e.parent == -2) return false;
  // A load measures the frame again from the visual, so a saved one is only a passing state of its animation.
  if (vob->visual) std::memcpy(&vob->bbox3D, frame(e), sizeof(zTBBox3D));
  if ((at<unsigned char>(vob, Awake) & 3) != e.awake) virt(vob, 0x3C, int(e.awake));  // SetSleepingMode, as zCVob::Unarchive
  if (const auto found = locks.find(entry); found != locks.end()) {
    auto* mob = static_cast<oCMobLockable*>(vob);
    at<int>(mob, Lockable) = found->second.flags;
    mob->keyInstance = found->second.key;
    mob->pickLockStr = found->second.code;
  }
  if (const auto found = flames.find(entry); found != flames.end()) {
    auto& light = static_cast<zCVobLight*>(vob)->lightData;
    light.lightColor = found->second;
    light.colorAniActFrame = 0;
  }
  return true;
}

// The meshes of what goes stay until it is back. Reading them again takes time, and the D3D12 renderer still draws from the old ones.
std::vector<zCObject*> meshes;
std::vector<zCModelPrototype*> prototypes;
void hold(zCVob* vob) {
  if (!vob->visual) return;
  const auto keep = [](zCObject* o) {
    if (o) ++o->refCtr, meshes.push_back(o);
  };
  if (auto* model = zDYNAMIC_CAST<zCModel>(vob->visual)) {
    for (int i = 0; i < model->modelProtoList.GetNum(); ++i) ++model->modelProtoList[i]->refCtr, prototypes.push_back(model->modelProtoList[i]);
    for (int i = 0; i < model->meshLibList.GetNum(); ++i) keep(model->meshLibList[i]->meshLib);
  } else if (zDYNAMIC_CAST<zCProgMeshProto>(vob->visual)) keep(vob->visual);
}
void letGo() {
  for (auto* o : meshes) o->Release();
  for (auto* p : prototypes) p->Release();
  meshes.clear();
  prototypes.clear();
}

// Mode 2: how every object of the snapshot looked right after the engine had read it, see shown().
auto& pattern = *new std::unordered_map<int, std::string>;
void drop() {
  pattern.clear();
  pen.close();
  letGo();
  sleepers.clear();
  expected.clear();
  originals.clear();
  orders.clear();
  frames.clear();
  locks.clear();
  flames.clear();
  entries.clear();
  spawns.clear();
  links.clear();
  blocks::clear();
  armed = false;
  slot = -1;
}
void forget() {
  writing::join();      // it still reads the blocks
  tell(&Part::forget);  // also when a snapshot failed: a part may still hold something of the one before
  drop();
}

// ---- A number made of everything that Archive reads of an object. The same number again means the same bytes, without writing them.
// Whatever is not known to the last field has no number (0), then the bytes decide.
class Print {
  Word a = 0x9E3779B9, b = 0x85EBCA6B;
  bool sure = true;
  static Word archive(void* o) {
    const Word f = at(at<void*>(o, 0), 4);
    for (auto [wrapper, engine] : wrapped)
      if (f == wrapper) return engine;
    return f;
  }
  unsigned long long number() const { return static_cast<unsigned long long>(a) << 32 | b; }
  void add(Word w) {
    a = (_rotl(a, 5) ^ w) * 0x9E3779B1;
    b = (_rotl(b, 13) + w) * 0xC2B2AE35;
  }
  void plain(void* o, Word from, Word to) {
    for (; from < to; from += 4) add(at(o, from));
  }
  void plain(void* o, std::initializer_list<Word> fields) {
    for (Word field : fields) add(at(o, field));
  }
  void text(void* o, Word field) {
    const char* from = at<const char*>(o, field + 8);
    const Word size = at(o, field + 12);
    add(size);
    for (Word i = 0, w = 0; i < size; i += 4, w = 0) std::memcpy(&w, from + i, (std::min)(4u, size - i)), add(w);
  }
  void texts(void* o, std::initializer_list<Word> fields) {
    for (Word field : fields) text(o, field);
  }
  void overlays(oCNpc* npc) {
    add(at(npc, 0x930));
    for (int i = 0; i < at<int>(npc, 0x930); ++i) text(at<char*>(npc, 0x928) + 0x14 * i, 0);
  }
  void array(void* o, Word field, Word each = 4) {  // zCArray of plain things
    add(at(o, field + 8));
    if (at<int>(o, field + 8) > 0) plain(at<void*>(o, field), 0, at(o, field + 8) * each);
  }

  void visual(void* v) {
    const bool decal = archive(v) == 0x00556D70;
    if (!decal && archive(v) != 0x00401ED0) sure = false;  // the second one writes nothing
    const Word name = at(at<void*>(v, 0), 0x20);           // GetVisualName
    add(name);
    if (name == 0x005C7130) text(v, 0x10);                                                                     // zCProgMeshProto
    else if (name == 0x005ADD30) text(at<void*>(v, 0x54), 0x268);                                              // zCParticleFX, its emitter
    else if (name == 0x005A6290) text(at<void*>(v, 0x34), 0xC);                                                // zCMorphMesh
    else if (name == 0x0057DF60) add(at(v, 0x6C)), add(at<int>(v, 0x6C) > 0 ? at(at<void*>(v, 0x64), 0) : 0);  // zCModel, its first prototype
    else if (decal) {
      void* material = at<void*>(v, 0x34);
      plain(v, 0x38, 0x50);
      plain(material, { 0x38, 0x54 });
      add(at<char>(material, 0x74));
      if (void* texture = at<void*>(material, 0x34)) text(texture, 0x10);
    } else sure = false;
  }
  void base(zCVob* vob) {  // zCVob::Archive
    add(at(vob, 0));
    plain(vob, 0x3C, 0x6C);  // place
    plain(vob, 0x7C, 0x94);  // frame
    plain(vob, 0xD0, 0xE0);
    const Word flags = at(vob, 0x104);
    add(flags & 0x3F9);
    add((at(vob, Awake) & 3) | (at(vob, 0x110) & 3) << 2 | (at(vob, 0x114) & 0x40));
    text(vob, 0x10);
    if (void* preset = at<void*>(vob, 0xF8)) text(preset, 0);
    if (void* v = vob->visual) visual(v);
    else add(0);
    if (void* events = at<void*>(vob, Events)) {
      if (archive(events) != 0x00787F00 || at(events, 0x2C)) sure = false;
      plain(events, 0x24, 0x2C);
    }
    if (flags & 8) {
      void* body = at<void*>(vob, 0xE0);
      if (!body) return void(sure = false);
      plain(body, { 0xBC, 0xC0, 0xC4, 0xEC, 0xF0, 0xF4, 0xF8 });
      add(at(body, 0x100) & 5);
    }
    if (at<float>(vob, 0x100) < 3.4e38f) sure = false;  // written as the time that is left
  }
  void item(void* o) {
    auto* item = static_cast<oCItem*>(o);
    if (archive(item) != 0x00713D70 || at<void*>(item, Ai)) return void(sure = false);
    base(item);
    plain(item, { 0x32C, 0x158, 0x330 });
    if (item->globalVobTreeNode) add(Word(item));  // then others write only its number
  }
  void trigger(zCVob* vob) {
    texts(vob, { 0x120, 0x138 });
    plain(vob, { 0x134, 0x14C, 0x150, 0x154, 0x158, 0x164 });
    if (at(vob, 0x160) || at<float>(vob, 0x15C) > *reinterpret_cast<float*>(0x0099B3DC)) sure = false;  // waits for its next turn
  }
  void mob(zCVob* vob) {
    texts(vob, { 0x120, 0x138, 0x14C, 0x160 });
    add(at(vob, 0x134));
  }
  void mobInter(zCVob* vob) {
    mob(vob);
    texts(vob, { 0x190, 0x1A4, 0x1CC, 0x1E0 });
    plain(vob, { 0x1F8, 0x200 });
  }
  void lockable(zCVob* vob) {
    mobInter(vob);
    texts(vob, { 0x238, 0x24C });
    add(at(vob, Lockable));
  }
  void npc(oCNpc* npc) {
    plain(npc, 0x1B0, 0x254);
    plain(npc, { 0x260, 0x264, 0x27C, 0x42C, 0x430, 0x434, 0x438, 0x574, 0x75C, 0x768, 0x770, 0x7E4, 0x7E8 });
    plain(npc, 0x288, 0x418);
    plain(npc, 0x7B0, 0x7C4);
    add(at<char>(npc, 0x766));
    text(npc, 0x418);
    overlays(npc);
    add(at(npc, 0x570));
    for (int i = 0; i < at<int>(npc, 0x570); ++i) {  // talents, some have none
      void* talent = at<void**>(npc, 0x568)[i];
      add(talent != nullptr);
      if (talent) plain(talent, 0x24, 0x30);
    }
    const void* enemy = at<void*>(npc, 0x498);
    if ((enemy && enemy != oCNpc::player) || at(npc, 0x954 + 8) || at(npc, 0x960) || at(npc, 0x968)) sure = false;  // enemy, news, carried and used object

    text(npc, 0x668 + 0xB4);  // what is packed of the inventory, then what is not
    for (void* node = at<void*>(npc, 0x668 + 0xB0); node; node = at<void*>(node, 8)) {
      void* o = at<void*>(node, 4);
      if (!o || (at(o, 0x154) == 0x200 && at(npc, 0x914))) return void(sure = false);  // a rune has a key in the spell book
      add(1);
      item(o);
    }
    add(at(npc, 0x9B8));
    for (int i = 0; i < at<int>(npc, 0x9B8); ++i) {
      void* slot = at<void**>(npc, 0x9B0)[i];
      void* o = at<void*>(slot, 0x30);
      text(slot, 0);
      plain(slot, { 0x14, 0x18, 0x30 });
      if (o) item(o);
    }

    void* state = &npc->state;
    texts(state, { 0x38, 0x74 });
    plain(state, { 0x34, 0x50, 0x54, 0x70, 0x94, 0x98, 0x9C });
    plain(state, 0x8C, 0x94);
    plain(state, 0xAC, 0xD0);
    if (at<int>(state, 0xB0) > 0) sure = false;  // writes its daily routine as well

    if (void* ai = at<void*>(npc, Ai)) {
      if (archive(ai) != 0x006B7270 && archive(ai) != 0x0069DCC0) return void(sure = false);
      add(at(ai, 0x12C));
      plain(ai, 0x14C, 0x164);
      void* owner = at<void*>(ai, 0x64);
      if (void* solid = owner ? at<void*>(owner, Collision) : nullptr) {
        plain(ai, { 0x7C, 0x80, 0x88, 0x9C, 0xA0 });
        plain(solid, Floor, Floor + 12);
      }
    }
  }

public:
  // Functions of plugins that call the engine's one and, as knowWrappers() has seen, add nothing to it.
  static inline std::vector<std::pair<Word, Word>> wrapped;
  // Only reads, so several threads may do this while the game waits.
  unsigned long long of(zCVob* vob) {
    const Word how = archive(vob);
    if (how != 0x00746470 && at<void*>(vob, Ai)) return 0;
    base(vob);
    switch (how) {
      case 0x005FF140: break;
      case 0x00746470: npc(static_cast<oCNpc*>(vob)); break;
      case 0x00713D70: item(vob); break;
      case 0x006090B0:  // zCVobLight
        text(vob, 0x174);
        plain(vob, { 0x138, 0x13C, 0x140, 0x14C, 0x154, 0x15C, 0x160 });
        add(at(vob, 0x164) & 0xFFFFFF);
        array(vob, 0x120);
        array(vob, 0x12C);
        break;
      case 0x004BE100: plain(vob, 0x120, 0x190); break;  // zCCamTrj_KeyFrame
      case 0x004BF9A0:                                   // zCCSCamera
        plain(vob, 0x120, 0x148);
        text(vob, 0x148);
        plain(vob, { 0x15C, 0x160, 0x164, 0x194, 0x1AC, 0x1B0, 0x1D4 });
        array(vob, 0x17C);
        array(vob, 0x188);
        break;
      case 0x0063E3D0:  // zCVobSound
        text(vob, 0x124);
        plain(vob, { 0x138, 0x13C, 0x140, 0x144, 0x148, 0x14C, 0x150 });
        break;
      case 0x0071C560: mob(vob); break;
      case 0x00722310: mobInter(vob); break;
      case 0x007253B0: lockable(vob); break;
      case 0x00722C60: mobInter(vob), texts(vob, { 0x234, 0x248 }); break;  // oCMobFire
      case 0x00726680:                                                      // oCMobContainer
        lockable(vob);
        text(vob, 0x260);
        for (void* node = at<void*>(vob, 0x280); node; node = at<void*>(node, 8)) {
          if (!at<void*>(node, 4)) return 0;
          add(1);
          item(at<void*>(node, 4));
        }
        break;
      case 0x006107E0: trigger(vob); break;
      case 0x006137E0:  // zCMover
        trigger(vob);
        plain(vob, 0x174, 0x1A0);
        plain(vob, { 0x1AC, 0x1B0, 0x1B4, 0x1B8, 0x1C0, 0x1C8, 0x1CC });
        texts(vob, { 0x1D0, 0x1E4, 0x1F8, 0x20C, 0x220, 0x234, 0x248, 0x25C });
        array(vob, 0x168, 0x1C);
        break;
      default: return 0;
    }
    return sure ? number() | 1 : 0;
  }
  unsigned long long looks(oCNpc* npc) {
    for (zSTRING* name : { &npc->mds_name, &npc->body_visualName, &npc->head_visualName }) text(name, 0);
    for (int which : { int(npc->body_TexVarNr), int(npc->body_TexColorNr), int(npc->head_TexVarNr), int(npc->teeth_TexVarNr) }) add(which);
    return number();
  }
  // What the engine takes from the script of the instance with every load.
  unsigned long long script(oCNpc* npc) {
    for (int i = 0; i < 7; ++i) text(&textOf(npc, i), 0);
    for (Word field : ScriptFields) add(at(npc, field));
    add(at(&npc->visualAlpha, 0)), add(npc->visualAlphaEnabled);
    overlays(npc);  // in the archive as well, but a load adds those of the script to them: 0x747542
    return looks(npc);
  }
  unsigned long long worn(oCNpc* npc) {
    overlays(npc);
    return number();
  }
  // And everything else that no savegame holds and that a load sets anew.
  unsigned long long unsaved(oCNpc* npc) {
    plain(npc, { 0x444, 0x448, 0x44C, 0x450, 0x47C, 0x480, 0x484, 0x488, 0x48C, 0x490, 0x49C });            // blood, hits, flags
    add(at(npc, 0x75C) & 0x3FFFFFFF), plain(npc, { 0x760, 0x764 }), add(at(npc, 0x768) & 0xFFFF);           // true guild, drunk, mad
    plain(npc, { 0x7CC, 0x7D0, 0x7D4, 0x7D8, 0x7DC, 0x7F0, 0x904, 0x908, 0x90C, 0x910, 0x920, 0x924 });     // breath, fire, perception, falls
    plain(npc, 0x938, 0x954), plain(npc, 0x96C, 0x97C), plain(npc, { 0x988, 0x9D4, 0x9D8, 0x9DC, 0x9E4 });  // spells, talks, items in use, ranges
    return script(npc);
  }
  // Somebody else at the start of one of these functions may write more than they do.
  static bool allowed() {
    for (Word f : { 0x005FE9D0u, 0x005FF140u, 0x005B6930u, 0x00746470u, 0x0076EE70u, 0x0070D210u, 0x00710040u, 0x0072A140u, 0x0072C7B0u,
                    0x00713D70u, 0x006090B0u, 0x00609A90u, 0x004BE100u, 0x004BF9A0u, 0x0063E3D0u, 0x0071C560u, 0x00722310u, 0x007253B0u,
                    0x00722C60u, 0x00726680u, 0x006107E0u, 0x006137E0u, 0x00787F00u, 0x00511E60u, 0x006B7270u, 0x0069DCC0u, 0x00556D70u })
      if (const auto first = *reinterpret_cast<unsigned char*>(f);
          first == 0xE9 || first == 0xE8 || first == 0xEB || (first == 0xFF && reinterpret_cast<unsigned char*>(f)[1] == 0x25)) {
        log("  %06X was changed by somebody, so every object is compared byte by byte", f);
        return false;
      }
    return true;
  }
};
bool printable;
unsigned long long print(zCVob* vob) { return printable ? Print().of(vob) : 0; }
unsigned long long looks(oCNpc* npc) { return Print().looks(npc); }

// Every character right after the engine or restore() has read it. Whoever was awake since then may hold more that nobody has looked at.
// armed: this reading gave a model to what it holds in its hand, and since then nobody has saved it.
struct AsRead {
  unsigned long long script, unsaved, overlays;
  bool awake, armed;
  zTBSphere3D sphere;
  Moves moves;
};
auto& asRead = *new std::unordered_map<void*, AsRead>;
constexpr Word Active = 0x40000000, Flags = 0x158;  // of an item
bool inInventory(oCNpc* npc, void* item) {
  for (void* node = at<void*>(npc, 0x668 + 0xB0); node; node = at<void*>(node, 8))
    if (at<void*>(node, 4) == item) return true;
  return false;
}
// What is worn is in the inventory as well and gets its model there. Without ACTIVE it would be packed and freed, so it never comes here.
template <class F> void inHands(oCNpc* npc, F f) {
  for (int i = 0; i < npc->invSlot.GetNum(); ++i)
    if (auto* slot = npc->invSlot[i];
        slot->inInventory && slot->vob && slot->vob->visual && is(slot->vob, Item) && at(slot->vob, Flags) & Active && !inInventory(npc, slot->vob))
      f(slot->vob);
}
AsRead& seen(oCNpc* npc) {
  const auto [found, first] = asRead.try_emplace(npc);
  if (first) inHands(npc, [&](void*) { found->second.armed = true; });
  return found->second;
}
void learn(oCNpc* npc, bool awake) {
  AsRead& was = seen(npc);
  was.script = Print().script(npc), was.unsaved = Print().unsaved(npc), was.overlays = Print().worn(npc), was.awake = awake, was.sphere = npc->bsphere3D,
  was.moves = movesOf(npc);
}
// oCNpc::Unarchive 0x7482DA gives a weapon in a hand its model only as long as it is not ACTIVE, and makes it ACTIVE. A sound starts only if it was
// running. Written like that right after a load, the next one would give neither. As long as this lives, both are as in the savegame.
class AsInFile {
  std::vector<std::pair<void*, Word>> changed;
  void flip(void* place, Word bits) { at(place, 0) ^= bits, changed.push_back({ place, bits }); }
public:
  AsInFile() {
    for (auto& [npc, was] : asRead)
      if (was.armed) inHands(static_cast<oCNpc*>(npc), [&](void* item) { flip(&at(item, Flags), Active); });
  }
  void sound(zCVob* vob) {
    if (vob->type == zVOB_TYPE_SOUND && (at(vob, 0x140) & 0x42) == 0x40) flip(&at(vob, 0x140), 2);
  }  // soundAutoStart, soundIsRunning
  ~AsInFile() {
    for (auto [place, bits] : changed) at(place, 0) ^= bits;
  }
  AsInFile(const AsInFile&) = delete;
};
enum class Since { Same, Awake, Changed };  // Changed: or nobody has seen it being read
Since sinceRead(oCNpc* npc) {
  const auto was = asRead.find(npc);
  if (was != asRead.end() && was->second.awake) return Since::Awake;
  return was != asRead.end() && was->second.unsaved == Print().unsaved(npc) ? Since::Same : Since::Changed;
}
// A load makes the same of the same bytes. Of characters asleep, and of chests, where it turns equal things round.
struct Loaded {
  std::string file, read;
};  // the block in the savegame and right after the load
auto& loads = *new std::unordered_map<void*, Loaded>;
void remember(zCVob* vob, bool asleep, std::string file, std::string read) {
  if (file.size() != read.size()) return void(loads.erase(vob));
  if (asleep) {  // without a model a load does take the box and the moves of the file
    if (static_cast<oCNpc*>(vob)->mds_name.Length() < 1 || !blocks::sameCharacter(file.data(), read.data())) return void(loads.erase(vob));
  } else {
    if (file == read) return void(loads.erase(vob));
    std::string a = file, b = read;
    std::sort(a.begin(), a.end()), std::sort(b.begin(), b.end());
    if (a != b) return void(loads.erase(vob));
  }
  loads[vob] = { std::move(file), std::move(read) };
}
// The engine forgets with a load what a script did to a name, a face or noFocus.
bool scripted(oCNpc* npc) {
  const auto was = asRead.find(npc);
  return was != asRead.end() && was->second.script != Print().script(npc);
}
// A load puts the overlays of the script on again. Taken off after it, they are as in a savegame without them, so the bytes do not tell.
bool undressed(oCNpc* npc) {
  const auto was = asRead.find(npc);
  return was != asRead.end() && was->second.overlays != Print().worn(npc);
}
// All of them fall asleep here. A new time of day calls it for everybody, also for those who sleep already.
bool inTree(zCVob* vob) { return vob->homeWorld && vob->globalVobTreeNode; }
using Disable = void(__fastcall*)(oCNpc*);
Disable disable;
void __fastcall fallAsleep(oCNpc* npc) {
  if (inTree(npc))
    if (const auto was = asRead.find(npc); was != asRead.end()) was->second.awake = true;
  disable(npc);
}

// zUtilities and zParserExtender put their own function into the tables of the classes. A few objects are written with it and without it.
struct Table {
  Word address, archive;
};
constexpr Table tables[] = { { 0x0083997C, 0x005FF140 }, { 0x00839B4C, 0x005FF140 }, { 0x0083E434, 0x005FF140 }, { 0x0083E4AC, 0x005FF140 },
                             { 0x0083D724, 0x00746470 }, { 0x0083C804, 0x00713D70 }, { 0x00839A74, 0x006090B0 }, { 0x00830874, 0x004BE100 },
                             { 0x008308EC, 0x004BF9A0 }, { 0x0083ACEC, 0x0063E3D0 }, { 0x0083D4D4, 0x0071C560 }, { 0x0083C914, 0x00722310 },
                             { 0x0083CE04, 0x00722310 }, { 0x0083CF2C, 0x00722310 }, { 0x0083D58C, 0x00722310 }, { 0x0083CCBC, 0x007253B0 },
                             { 0x0083D054, 0x007253B0 }, { 0x0083D19C, 0x00722C60 }, { 0x0083CB64, 0x00726680 }, { 0x0083A3FC, 0x006107E0 },
                             { 0x0083A47C, 0x006137E0 } };
// They stay the same as long as nobody changes the tables.
bool wrappersKnown() {
  static std::vector<Word> last;
  std::vector<Word> now;
  for (const Table& t : tables) now.push_back(*reinterpret_cast<Word*>(t.address + 4));
  const bool same = now == last;
  last = std::move(now);
  return same && mode != 2;
}
void knowWrappers() {
  Print::wrapped.clear();
  std::map<Word, std::pair<Word, int>> seen;  // the plugin's function, the engine's, objects that were the same or -1
  for (Word step = 0; step < 4000 && step < entries.size(); ++step) {
    const int i = int(step * 7919ull % entries.size());
    if (entries[i].hidden || !entries[i].vob) continue;
    const Word table = at(entries[i].vob, 0), now = *reinterpret_cast<Word*>(table + 4);
    const auto known = std::find_if(std::begin(tables), std::end(tables), [&](const Table& t) { return t.address == table; });
    if (known == std::end(tables) || known->archive == now) continue;
    auto& [engine, same] = seen.try_emplace(now, known->archive, 0).first->second;
    if (same < 0 || same >= 16) continue;
    const auto [data, size] = pen.write(entries[i].vob, i);
    const std::string with(data, size);
    Writer::patch(table + 4, reinterpret_cast<void*>(known->archive));
    const auto [plain, length] = pen.write(entries[i].vob, i);
    Writer::patch(table + 4, reinterpret_cast<void*>(now));
    same = engine == known->archive && with == std::string(plain, length) ? same + 1 : -1;
  }
  for (auto& [wrapper, what] : seen) {
    if (what.second > 0) Print::wrapped.emplace_back(wrapper, what.first);
    if (mode == 2) log("  %06X is written by %08X, the same %d times", what.first, wrapper, what.second);
  }
}

// f(0) to f(count - 1) on a few threads, this one included. Throws bad_alloc when one of them had no memory.
template <class F> void spread(size_t count, F f, size_t part = 1024, unsigned threads = 4) {
  std::atomic<size_t> next{ 0 };
  std::atomic<bool> starved{ false };
  const auto work = [&] {
    try {
      for (size_t from; (from = next.fetch_add(part)) < count;)
        for (size_t i = from; i < (std::min)(from + part, count); ++i) f(i);
    } catch (const std::bad_alloc&) { starved = true; }
  };
  std::vector<std::thread> helpers;
  try {
    for (unsigned i = 1; i < (std::min)(threads, std::thread::hardware_concurrency()); ++i) helpers.emplace_back(work);
  } catch (const std::system_error&) {}  // no room for another thread: the ones that are there do it all
  work();
  for (auto& helper : helpers) helper.join();
  if (starved) throw std::bad_alloc();
}

// f on another thread until the end of this object.
struct Beside {
  static inline std::atomic<bool> starved;  // one of them had no memory
  std::thread thread;
  template <class F> explicit Beside(F f) {
    const auto work = [f] {
      try {
        f();
      } catch (const std::bad_alloc&) { starved = true; }
    };
    try {
      thread = std::thread(work);
    } catch (const std::system_error&) { work(); }
  }
  ~Beside() {
    if (thread.joinable()) thread.join();
  }
  Beside(const Beside&) = delete;
};

// The engine asks for the world too: a sleeping character may still have the node that it had in the tree.
struct Living {
  zCVob* vob;
  int parent;
  bool hidden;
};  // parent: index in the same list, -1 world, -2 asleep
void walk(zCTree<zCVob>* node, int parent, bool hidden, std::vector<Living>& out) {
  if (!node->firstChild) return;
  const void* flame = node->data && is(node->data, Fire) ? static_cast<oCMobFire*>(node->data)->fireVobtree : nullptr;
  for (auto* child = node->firstChild; child; child = child->next) {
    const int self = int(out.size());
    const bool gone = hidden || child->data->dontWriteIntoArchive || child->data == flame;
    out.push_back({ child->data, parent, gone });
    walk(child, self, gone, out);
  }
}
std::vector<Living> living(oCWorld* world) {
  std::vector<Living> out;
  out.reserve(entries.size() + 1000);
  walk(&world->globalVobTree, -1, false, out);
  for (auto* n = world->voblist_npcs->GetNextInList(); n; n = n->GetNextInList())
    if (auto* npc = n->GetData(); !inTree(npc)) out.push_back({ npc, -2, false });
  return out;
}

// Most of the time of a snapshot is waiting for memory.
void ahead(const void* o, Word from, Word to) {
  for (; from < to; from += 64) _mm_prefetch(static_cast<const char*>(o) + from, _MM_HINT_T0);
}
struct Kind {
  zCClassDef* type;
  bool npc, spot, mob, light;
};
const Kind& kind(zCVob* vob, zCClassDef* type) {
  static std::vector<Kind> all;
  static size_t last;
  if (last < all.size() && all[last].type == type) return all[last];
  for (last = 0; last < all.size() && all[last].type != type; ++last) {}
  if (last == all.size()) all.push_back({ type, is(vob, Npc), is(vob, Spot), is(vob, MobInter), vob->type == zVOB_TYPE_LIGHT }), blocks::type(vob);
  return all[last];
}

void verify(const char* when);
void packInventories(oCWorld* world);
// ---- The snapshot. The world is archived for real, only the archive is ours: see blocks.hpp.
struct Tree {
  std::vector<blocks::Node> nodes;
  int top;
  bool seen;
} tree;
using Traverse = void(__fastcall*)(oCWorld*, zCArchiverGeneric*, zCTree<zCVob>*, int);  // two in registers
Traverse traverse;
void __fastcall writeTree(oCWorld* world, zCArchiverGeneric* ar, zCTree<zCVob>* root, int top) {
  if (!blocks::ours(ar)) return traverse(world, ar, root, top);
  const auto& nodes = tree.nodes;
  for (size_t i = 0; i < nodes.size(); ++i) {
    if (i + 8 < nodes.size() && !blocks::list[nodes[i + 8].id].begun) ahead(entries[nodes[i + 8].id].vob, 0, 0x120);
    zCVob* vob = entries[nodes[i].id].vob;
    if (!vob) return;  // deleted since: no snapshot
    blocks::write(nodes[i].id, vob);
  }
  blocks::tree();
  tree.seen = true;
}
std::pair<Word, Word> place(int id) { return id < 0 ? std::pair<Word, Word>{ 0, 0 } : std::pair<Word, Word>{ blocks::list[id].from, blocks::list[id].size }; }

// Mode 2: the entries that a block names are the ones in its bytes.
void checkLinks() {
  std::vector<int> found;
  for (int i = 0; i < int(entries.size()); ++i, found.clear()) {
    references(blob.data() + entries[i].from, entries[i].size, found);
    const auto noted = links.find(i);
    if (noted == links.end() ? !found.empty() : noted->second != found)
      log("WRONG: object %d refers to %u others, not %u", i, unsigned(found.size()), noted == links.end() ? 0 : unsigned(noted->second.size()));
  }
}

void keepPlaces(oCWorld* world);
// Something in the world that PreSaveGameProcessing puts away before a save.
bool holds(oCNpc* npc) {
  for (int k = 0; k < npc->invSlot.GetNum(); ++k)
    if (auto* slot = npc->invSlot[k]; slot->vob && slot->vob->homeWorld && (slot->vob == at<zCVob*>(npc, 0x968) || at<int>(slot, 0x18) > 0)) return true;
  return false;
}
// file: gets what the file of the world is made of. news: the world has just been read. False when something in the world is unknown to us.
bool shoot(oCWorld* world, writing::World* file, bool news) {
  const double start = now();
  drop();
  keepPlaces(world);
  const auto all = living(world);
  entries.reserve(all.size() + 1024);
  tree = {};
  tree.nodes.reserve(all.size());
  std::vector<int> node(all.size(), -1);
  for (size_t i = 0; i < all.size(); ++i) {
    if (i + 16 < all.size()) ahead(all[i + 16].vob, 0, 64), ahead(all[i + 16].vob, Awake, Awake + 1), known.ahead(all[i + 16].vob);
    const Living& l = all[i];
    const int number = blocks::add(l.vob, l.hidden);
    const Kind& k = kind(l.vob, l.vob->_GetClassDef());
    Entry e;
    e.vob = l.vob;
    e.parent = l.parent;
    e.hidden = l.hidden;
    e.awake = at<unsigned char>(l.vob, Awake) & 3;
    e.type = k.type;
    e.npc = k.npc;
    e.spot = k.spot;
    entries.push_back(e);
    if (l.hidden || l.parent == -2) continue;
    node[number] = int(tree.nodes.size());
    ++(l.parent < 0 ? tree.top : tree.nodes[node[l.parent]].children);
    tree.nodes.push_back({ number, 0 });
  }
  blocks::look(tree.nodes, [](int id) { return entries[id].vob; });
  std::optional<AsInFile> before;
  if (news) {
    for (const Entry& e : entries)
      if (e.npc && e.vob) seen(static_cast<oCNpc*>(e.vob));
    before.emplace();
    for (const Entry& e : entries)
      if (e.vob) before->sound(e.vob);
  } else
    for (auto& [npc, was] : asRead) was.armed = false;  // the savegame holds it as it is now
  packInventories(world);
  const double listed = now();
  // zCWorld::Archive makes this one the active sky before it writes it.
  auto* sky = at<zCObject*>(world, at(world, 0x204) ? 0xE4 : 0xE0);
  zCObject* player = world->csPlayer;
  const int skyBlock = sky ? blocks::add(sky, false) : -1, playerBlock = player ? blocks::add(player, false) : -1, worldBlock = blocks::add(world, false);
  auto* ar = static_cast<zCArchiverGeneric*>(zarcFactory->CreateArchiverWrite(zARC_MODE_BINARY, 1, 0));
  head.assign(reinterpret_cast<char*>(ar->cbuffer->buffer), ar->cbuffer->pos_byte);
  at<int>(reinterpret_cast<void*>(0x009A436C), 0) = 1;  // without it zCWorld::Archive 0x627B17 leaves out the way net, and only a save sets it
  blocks::open(ar, worldBlock);
  blocks::beside();
  blocks::write(worldBlock, world);
  for (int i = 0; i < int(entries.size()); ++i)  // characters that the savegame leaves out
    if (entries[i].vob) blocks::write(i, entries[i].vob);
  if (skyBlock >= 0) blocks::write(skyBlock, sky);
  if (playerBlock >= 0) blocks::write(playerBlock, player);
  const bool fits = blocks::close(ar) && tree.seen;
  ar->Close();
  ar->Release();
  const double written = now();
  if (!fits) {
    log("the world holds something that the snapshot cannot");
    drop();
    return false;
  }
  pen.open(unsigned(all.size()));
  const auto announce = [] {
    for (int i = 0; i < int(entries.size()); ++i)
      if (!entries[i].hidden && entries[i].vob) pen.announce(entries[i].vob, i);
  };
  const bool learnt = wrappersKnown();
  if (!learnt) announce(), knowWrappers();
  const double announced = now();
  // Beside this thread, which only reads the objects in the meantime.
  constexpr size_t Part = 1024;
  std::vector<std::vector<std::pair<int, int>>> refs(entries.size() / Part + 1);
  std::optional<Beside> names, numbers;
  if (learnt) names.emplace(announce);
  numbers.emplace([&] {
    spread(
        entries.size(),
        [&](size_t i) {
          Entry& e = entries[i];
          if (e.hidden || !e.vob) return;
          const blocks::Block& b = blocks::list[i];
          e.from = b.from, e.size = b.size;
          for (Word k = b.first; k < b.first + b.count; ++k)
            if (const blocks::Event& to = blocks::events[k]; to.kind == blocks::Ref && to.id >= 0 && to.id != int(i) && !blocks::list[to.id].hidden)
              refs[i / Part].push_back({ int(i), to.id });
          e.print = print(e.vob);
        },
        Part, 8);
  });
  for (int i = 0; i < int(entries.size()); ++i) {
    Entry& e = entries[i];
    if (e.hidden || !e.vob) continue;
    if (const Kind& k = kind(e.vob, e.type); e.parent == -2 || k.light || k.mob) keepPlain(i, e.vob, e.parent == -2);
  }
  const double kept = now();
  names.reset(), numbers.reset();
  if (Beside::starved.exchange(false)) throw std::bad_alloc();
  for (const auto& part : refs)
    for (const auto& [from, to] : part) links[from].push_back(to);
  const double printed = now();
  pen.pause();
  if (mode == 2) checkLinks();
  quickload::sky = place(skyBlock);
  player2 = place(playerBlock);
  worldId = worldBlock;
  if (mode == 2 && world->wayNet->wplist.GetNextInList() && blocks::points(blocks::snapshot, worldId).empty()) log("WRONG: the snapshot has no way net");
  if (auto* spawner = ogame->GetSpawnManager())
    for (int i = 0; i < spawner->spawnList.GetNum(); ++i) {
      const auto* node = spawner->spawnList[i];
      const auto npc = known.find(node->npc);
      spawns.push_back({ npc == known.end() ? -1 : npc->second, node->spawnPos, node->timer });
    }
  home = world;
  homeNet = world->wayNet;
  homeFile = world->worldFilename;
  armed = std::none_of(spawns.begin(), spawns.end(), [](const Spawn& s) { return s.npc < 0; });
  if (file) {
    const size_t count = head.find("\nobjects ");
    *file = { head, count == std::string::npos ? 0 : Word(count) + 9, worldBlock, tree.top, std::move(tree.nodes) };
  }
  unsigned again = 0;
  for (Entry& e : entries) {
    if (!e.npc || !e.vob) continue;
    auto* npc = static_cast<oCNpc*>(e.vob);
    if (news) learn(npc, e.parent != -2);
    else if (e.parent == -2 && scripted(npc)) e.renew = true, ++again;
    if (news && mode == 2 && holds(npc)) log("WRONG: '%s' holds something for a moment right after a load", npc->GetObjectName().ToChar());
  }
  if (mode == 2) verify(saving ? "in the save" : "of the world that was loaded");
  log("snapshot: objects=%u bytes=%u spawns=%u linked=%u scripted=%u list=%.1f write=%.1f announce=%.1f keep=%.1f numbers=%.1f rest=%.1f total=%.1f ms",
      unsigned(entries.size()), blob.size(), unsigned(spawns.size()), unsigned(links.size()), again, listed - start, written - listed, announced - written,
      kept - announced, printed - kept, now() - printed, now() - start);
  return true;
}
bool take(oCWorld* world, writing::World* file = nullptr, bool news = false) {
  try {
    return shoot(world, file, news);
  } catch (const std::bad_alloc&) {}
  log("no memory for a snapshot");
  blocks::abandon();
  drop();
  return false;
}

// Gives a character asleep what its block says. The state is read by the engine, so it also gets what no savegame holds.
bool set(oCNpc* npc, const char* block) {
  blocks::Character c;
  const auto was = asRead.find(npc);
  if (was == asRead.end() || !blocks::character(block, c)) return false;
  const auto* place = c.at[blocks::Place];
  for (int row = 0; row < 3; ++row) {
    std::memcpy(&npc->trafoObjToWorld.v[row][3], place + 4 * row, 4);
    std::memcpy(&npc->trafoObjToWorld.v[row], place + 12 + 12 * row, 12);
  }
  std::memcpy(&npc->bbox3D, c.at[blocks::Box], sizeof(zTBBox3D));
  moveParts(npc, was->second.moves, [](void* there, void* here, Word size) { std::memcpy(there, here, size); });
  if (!npc->eventManager) return false;
  at<int>(npc->eventManager, 0x24) = c.at[blocks::Events][0];
  virt(npc->eventManager, 0x44, int(c.at[blocks::Events][1]));  // SetActive: the engine has a list of the active ones
  std::memcpy(&at(npc, 0x288), c.at[blocks::Vars], 400);
  npc->wpname = c.at[blocks::WayPoint];
  at<zSTRING>(npc, 0x668 + 0xB4) = c.at[blocks::Pack];

  auto& state = npc->state;
  for (Word field : { 0x28, 0x2C, 0x4C, 0x64, 0x68, 0x88 }) at(&state, field) = 0;  // as its constructor 0x76BB60; the archive leaves them out
  static std::vector<char> bytes;
  bytes.assign(head.begin(), head.end());
  bytes.insert(bytes.end(), c.at[blocks::State], c.at[blocks::Rest]);
  zCBuffer buffer(bytes.data(), Word(bytes.size()));
  zCArchiver* in = zarcFactory->CreateArchiverRead(&buffer, 0);
  reinterpret_cast<void(__thiscall*)(void*, zCArchiver*)>(0x0076EFF0)(&state, in);  // oCNpc_States::Unarchive
  const bool whole = buffer.pos_byte == bytes.size();
  in->Close();
  in->Release();
  return whole;
}

struct Reader {
  std::vector<zCObject*> list;  // what the archive numbers mean
  std::vector<char> bytes;
  int entry = -1;                              // whose block is read
  std::vector<std::pair<int, oCNpc*>> within;  // characters of no list that only its block holds, such as the owner of a sword that still falls; counted
  ~Reader() {
    for (auto& [holder, npc] : within) npc->Release();
  }
  void open() { list.assign(Base + entries.size(), nullptr); }
  bool ready(int entry) {
    const auto found = links.find(entry);
    if (found != links.end())
      for (int to : found->second)
        if (!list[Base + to]) return false;
    return true;
  }
  zCObject* read(std::pair<Word, Word> block, zCObject* into) {
    bytes.assign(head.begin(), head.end());
    bytes.insert(bytes.end(), blob.begin() + block.first, blob.begin() + block.first + block.second);
    zCBuffer buffer(bytes.data(), Word(bytes.size()));
    auto* in = static_cast<zCArchiverGeneric*>(zarcFactory->CreateArchiverRead(&buffer, 0));
    const auto own = in->objectList;
    in->objectList.parray = list.data();
    in->objectList.numAlloc = in->objectList.numInArray = int(list.size());
    zCObject* made = in->ReadObject(into);
    in->objectList.parray = own.parray;
    in->objectList.numAlloc = own.numAlloc;
    in->objectList.numInArray = own.numInArray;
    for (int i = 0; i < Base && list[i]; ++i) {
      if (list[i]->refCtr > 1 && entry >= 0 && is(list[i], Npc)) within.emplace_back(entry, static_cast<oCNpc*>(list[i]));
      else list[i]->Release();
      list[i] = nullptr;
    }
    in->Close();
    in->Release();
    return made;
  }
};

// The engine walks a list from its start for every object it adds or removes. Meanwhile only the nodes that matter are in it.
// At the end the others come back and new nodes go where the engine would have put them: KmLib does not sort the lists of the world.
class Narrow {
  const ListsCutShort others;
  void* list;
  std::vector<void*> nodes;  // null: shown
  std::vector<void*> shown;
  bool sorted;
  static void*& next(void* node) { return at<void*>(node, 8); }  // zCList and zCListSort
  int compare(void* a, void* b) { return at<int(__cdecl*)(void*, void*)>(list, 0)(at<void*>(a, 4), at<void*>(b, 4)); }
public:
  // The first node always stays: VobLists of igorpatch takes a list without any for a new world.
  template <class F> Narrow(void* where, F wanted, bool keepFirst = true) : list(where), sorted(at<void*>(where, 0) != nullptr) {
    void* last = list;
    for (void *node = next(list), *before = nullptr, *after; node; before = node, node = after) {
      after = next(node);
      if (before && sorted) sorted = compare(node, before) >= 0 || compare(before, node) < 0;  // equals may count as less both ways
      const bool stays = (keepFirst && !before) || wanted(at<void*>(node, 4));
      nodes.push_back(stays ? nullptr : node);
      if (!stays) continue;
      shown.push_back(node);
      last = next(last) = node;
    }
    next(last) = nullptr;
  }
  ~Narrow() {
    const std::unordered_set<void*> old(shown.begin(), shown.end());
    std::unordered_set<void*> left;
    std::vector<void*> fresh;
    for (void* node = next(list); node; node = next(node))
      if (old.count(node)) left.insert(node);
      else fresh.push_back(node);
    void* last = list;
    size_t added = 0, seen = 0;
    const auto put = [&](void* node) { last = next(last) = node; };
    if (!sorted)
      while (added < fresh.size()) put(fresh[added++]);
    for (void* node : nodes) {
      if (!node && !left.count(node = shown[seen++])) continue;
      while (added < fresh.size() && compare(fresh[added], node) < 0) put(fresh[added++]);
      put(node);
    }
    while (added < fresh.size()) put(fresh[added++]);
    next(last) = nullptr;
  }
  Narrow(const Narrow&) = delete;
};
// Every freed item and character looks for itself among all script variables of its kind. Meanwhile only those that name somebody are there.
class Names {
  const ListsCutShort others;
  zCArray<int>& list;
  int* all;
  int count;
  std::vector<int> some;
public:
  explicit Names(Word where) : list(*reinterpret_cast<zCArray<int>*>(where)), all(list.parray), count(list.numInArray) {
    for (int i = 0; i < count; ++i)
      if (zCPar_Symbol* symbol = parser->GetSymbol(all[i]); symbol && symbol->offset) some.push_back(all[i]);
    std::sort(some.begin(), some.end());
    list.parray = some.data();
    list.numInArray = int(some.size());
  }
  // As when they are freed. Something may still hold one for a while, such as a talk, and a script that runs meanwhile must not find it.
  template <class F> void forget(F goes) {
    for (int i : some)
      if (zCPar_Symbol* symbol = parser->GetSymbol(i); symbol && goes(reinterpret_cast<void*>(symbol->offset))) symbol->offset = 0;
  }
  ~Names() {
    list.parray = all, list.numInArray = count;
    if (mode != 2) return;
    for (int i = 0; i < count; ++i)
      if (zCPar_Symbol* symbol = parser->GetSymbol(all[i]); symbol && symbol->offset && !std::binary_search(some.begin(), some.end(), all[i]))
        log("WRONG script variable %s was left out", symbol->name.ToChar());
  }
  Names(const Names&) = delete;
};

constexpr Word InsertVob = 0x6C;  // oCWorld::InsertVobInWorld in its table
auto* const manager = reinterpret_cast<oCRtnManager*>(0x00AB31C8);

// VobLists of igorpatch learns the lists at its first question after a load began. It has to see all of them then.
// The item is listed already, so nothing changes. Taking it out first would take it from the renderer as well.
void showLists(oCWorld* world) {
  if (auto* node = world->voblist_items->GetNextInList()) virt(world, InsertVob, static_cast<zCVob*>(node->GetData()));
}

// The archive of a character turns the items it has into one text and frees them. Each of them is looked for in the lists of the world, so all
// of that happens here, while the lists hold nothing else.
void packInventories(oCWorld* world) {
  constexpr Word Inventory = 0x668, Packs = 0xA4, First = 0xB0;
  std::vector<void*> packed;
  std::unordered_set<void*> going;
  for (const Entry& e : entries) {
    if (!e.npc || e.hidden) continue;
    void* inventory = &at(e.vob, Inventory);
    if (!at(inventory, Packs)) continue;
    bool any = false;
    for (void* node = at<void*>(inventory, First); node; node = at<void*>(node, 8))
      if (void* item = at<void*>(node, 4); item && !(at(item, 0x158) & 0x40000000)) any = true, going.insert(item);  // the others stay: they are worn
    if (any) packed.push_back(inventory);
  }
  if (packed.empty()) return;
  showLists(world);
  const auto goes = [&](void* vob) { return going.count(vob) != 0; };
  const Names ofItems(0x00AB11D4);
  const Narrow vobs(world->voblist, goes), items(world->voblist_items, goes);
  for (void* inventory : packed) reinterpret_cast<void(__thiscall*)(void*, int)>(0x00710040)(inventory, 0);
}

// While characters are read back.
struct Reading {
  static bool none(void*) { return false; }
  // held: objects that stay and that new ones take hold of; the engine asks whether they are listed already.
  Narrow vobs, npcs, items, days{ &manager->rtnList, none, false }, x{ &manager->wayboxListX, none, false }, y{ &manager->wayboxListY, none, false },
      z{ &manager->wayboxListZ, none, false };
  template <class F> Reading(oCWorld* world, F held) : vobs(world->voblist, held), npcs(world->voblist_npcs, held), items(world->voblist_items, held) {}
};

// A new character asks its model for hundreds of animations by name, and all of them ask for the same ones.
struct Asked {
  std::string name;
  int index, count;
  void* anis;
};
bool asking;
auto& answers = *new std::unordered_map<unsigned long long, Asked>;
using Search = int(__fastcall*)(void*, const zSTRING&);
Search engineSearch;
int __fastcall quickSearch(void* prototype, const zSTRING& name) {
  if (!asking) return engineSearch(prototype, name);
  auto* text = const_cast<zSTRING*>(&name);
  const char* from = at<const char*>(text, 8);
  const Word size = at(text, 12);
  unsigned long long key = Word(prototype) * 0x9E3779B97F4A7C15ull;
  for (Word i = 0; i < size; ++i) key = (key ^ static_cast<unsigned char>(from[i])) * 0x100000001B3ull;
  auto& a = answers[key];
  void* anis = at<void*>(prototype, 0x48);
  const int count = at<int>(prototype, 0x50);
  if (!a.anis || a.anis != anis || a.count != count || a.name.size() != size || std::memcmp(a.name.data(), from, size)) {
    a = { std::string(from ? from : "", size), engineSearch(prototype, name), count, anis };
    return a.index;
  }
  if (mode == 2 && engineSearch(prototype, name) != a.index) log("WRONG animation %s", a.name.c_str());
  return a.index;
}

// oCAniCtrl_Human::InitAllAnis fills the controls of a character with the numbers of its animations. It reads only the first prototype.
constexpr Word ControlsFrom = 0x2D8, ControlsTo = 0x11A0;
struct Controls {
  void* anis;
  int count;
  std::vector<std::pair<Word, int>> written;
};
auto& controls = *new std::unordered_map<void*, Controls>;
using InitControls = void(__fastcall*)(void*);
InitControls engineControls;
void __fastcall quickControls(void* ai) {
  void* model = at<void*>(ai, 0x68);
  if (!asking || !model || at<int>(model, 0x6C) < 1) return engineControls(ai);
  void* prototype = at<void**>(model, 0x64)[0];
  void* anis = at<void*>(prototype, 0x48);
  const int count = at<int>(prototype, 0x50);
  const auto found = controls.find(prototype);
  if (found != controls.end() && found->second.anis == anis && found->second.count == count) {
    if (mode == 2) engineControls(ai);
    for (auto [field, number] : found->second.written) {
      if (mode == 2 && at<int>(ai, field) != number) log("WRONG animation at %X", field);
      at<int>(ai, field) = number;
    }
    return;
  }
  constexpr int Untouched = 0x7EADBEEF;
  std::vector<int> before(&at<int>(ai, ControlsFrom), &at<int>(ai, ControlsTo));
  for (Word field = ControlsFrom; field < ControlsTo; field += 4) at<int>(ai, field) = Untouched;
  engineControls(ai);
  auto& made = controls[prototype] = { anis, count, {} };
  for (Word field = ControlsFrom; field < ControlsTo; field += 4)
    if (at<int>(ai, field) == Untouched) at<int>(ai, field) = before[(field - ControlsFrom) / 4];
    else made.written.emplace_back(field, at<int>(ai, field));
}

// The world tells triggers that somebody left them when an object goes away. Here nobody left: the clock went back.
void untouch(zCVob* vob) {
  for (int i = 0; i < vob->touchVobList.GetNum(); ++i) vob->touchVobList[i]->touchVobList.Remove(vob);
  vob->touchVobList.numInArray = 0;
}

// Ways know the ladder and the door they lead through. A load of the engine looks for both anew, where everything stands in the savegame.
struct Standing {
  zTBBox3D box;
  zVEC3 place;
  bool operator<(const Standing& o) const { return std::memcmp(this, &o, sizeof(o)) < 0; }
};
std::vector<Standing> stood;  // the doors and ladders when the ways last looked
const void* stoodNet;         // the way net that did, null when nobody knows
std::vector<Standing> standing() {
  std::vector<Standing> out;
  const zCClassDef* last = nullptr;
  bool leads = false;
  for (const Entry& e : entries) {
    if (e.hidden || !e.vob) continue;
    if (e.type != last) last = e.type, leads = derived(e.type, 0x00AB1518) || derived(e.type, 0x00AB1840);  // oCMobDoor, oCMobLadder
    if (leads) out.push_back({ e.vob->bbox3D, e.vob->GetPositionWorld() });
  }
  std::sort(out.begin(), out.end());
  return out;
}
// A new mob is as large as the prototype of its model, 0x578323 and 0x602600. The box in a savegame is that of the moment: of a door that
// somebody goes through, so the ways would miss it. back: the engine has just measured them.
void measureMobs(oCWorld* world, const std::vector<int>& back) {
  std::vector<char> made(entries.size(), 0);
  for (int i : back) made[i] = 1;
  const zCClassDef* last = nullptr;
  bool mob = false;
  unsigned measured = 0, moved = 0;
  for (size_t i = 0; i < entries.size(); ++i) {
    const Entry& e = entries[i];
    if (e.hidden || !e.vob) continue;
    if (e.type != last) last = e.type, mob = derived(e.type, MobInter);
    auto* model = mob ? zDYNAMIC_CAST<zCModel>(e.vob->visual) : nullptr;
    if (!model || !model->modelProtoList.GetNum()) continue;
    const zTBBox3D& size = model->modelProtoList[0]->bbox3D;
    zTBBox3D box;
    size.Transform(e.vob->trafoObjToWorld, box);
    zTBBox3D& now = e.vob->bbox3D;
    const bool other = (box.mins - now.mins).LengthApprox() > .1f || (box.maxs - now.maxs).LengthApprox() > .1f;
    if (other && made[i] && mode == 2)
      log("WRONG size of '%s' %s: the engine measured another one", e.type->className.ToChar(), e.vob->GetObjectName().ToChar());
    if (made[i]) continue;
    now = box, measured += other;
    if (!std::memcmp(&model->bbox3D, &size, sizeof(size))) continue;
    // It moved in the game before, and the engine looked for its leaves and its ground by the size of that moment: 0x57D918, 0x61E0D0.
    model->bbox3D = size;
    world->bspTree.AdjustVob(e.vob);
    e.vob->groundPoly = nullptr;  // or it keeps the old one while that is anywhere below
    e.vob->CalcGroundPoly();
    e.vob->lightColorStatDirty = e.vob->lightColorDynDirty = 1;
    ++moved;
  }
  if (measured || moved)
    log("  %u mobs were in use when the game was saved, %u moved since they were made: they have the size of their model again", measured, moved);
}
struct Crossing {
  oCMobLadder* ladder;
  oCMobDoor* door;
};  // both are counted
// The engine's own search, for a way beside the real one.
Crossing lookAcross(oCWay* way) {
  alignas(8) char beside[sizeof(oCWay)]{};
  reinterpret_cast<void(__thiscall*)(void*, zCWaypoint*, zCWaypoint*)>(0x0077E190)(beside, way->left, way->right);                             // oCWay::Init
  for (zCWaypoint* point : { way->left, way->right }) reinterpret_cast<void(__thiscall*)(void*, void*)>(0x007B3F60)(&point->wayList, beside);  // zCList::Remove
  return { at<oCMobLadder*>(beside, 0x20), at<oCMobDoor*>(beside, 0x24) };
}
// The end of every load puts the points on the ground, some a little higher each time: zCWaypoint::CorrectHeight 0x7B00A0.
std::vector<std::pair<zCWaypoint*, zVEC3>> places;
void keepPlaces(oCWorld* world) {
  places.clear();
  for (auto* n = world->wayNet ? world->wayNet->wplist.GetNextInList() : nullptr; n; n = n->GetNextInList())
    places.emplace_back(n->GetData(), n->GetData()->pos);
}
void putPlaces() {
  for (auto& [point, saved] : places) {
    if (!std::memcmp(&point->pos, &saved, sizeof(saved))) continue;
    point->pos = saved;
    if (point->wpvob) reinterpret_cast<zCVob*>(point->wpvob)->SetPositionWorld(saved);
  }
}
void renewWays(oCWorld* world) {
  if (!world->wayNet) return;
  std::vector<Standing> here = standing(), moved;
  if (stoodNet == world->wayNet) std::set_symmetric_difference(here.begin(), here.end(), stood.begin(), stood.end(), std::back_inserter(moved));
  else moved = here;
  stood = std::move(here);
  stoodNet = world->wayNet;
  const auto gone = [](zCVob* vob) { return vob && !(vob->homeWorld && vob->globalVobTreeNode); };
  unsigned looked = 0, others = 0;
  for (auto* n = world->wayNet->waylist.next; n; n = n->next) {
    auto* way = static_cast<oCWay*>(n->data);
    const zVEC3 &a = way->left->pos, &b = way->right->pos;
    const bool look = gone(way->ladder) || gone(way->door) || std::any_of(moved.begin(), moved.end(), [&](const Standing& s) {
                        for (int k = 0; k < 3; ++k)
                          if ((std::max)(a.n[k], b.n[k]) < s.box.mins.n[k] || (std::min)(a.n[k], b.n[k]) > s.box.maxs.n[k]) return false;
                        return true;
                      });
    if (!look && mode != 2) continue;
    const Crossing now = lookAcross(way);
    const bool other = now.ladder != way->ladder || now.door != way->door;
    // Of two doors in one place the engine takes whichever it meets first.
    const bool twins = now.door && way->door && now.ladder == way->ladder && (now.door->GetPositionWorld() - way->door->GetPositionWorld()).LengthApprox() < 10;
    if (other && !look && !twins)
      log("WRONG way %s-%s: nothing moved there, but the engine finds another door or ladder", way->left->name.ToChar(), way->right->name.ToChar());
    looked += look, others += other;
    if (way->ladder) way->ladder->Release();
    if (way->door) way->door->Release();
    way->ladder = now.ladder, way->door = now.door;
  }
  if (looked) log("  ways: %u doors and ladders moved, %u ways looked again, %u lead through another object now", unsigned(moved.size()), looked, others);
}

// Everything on the list of what a character perceives is counted, and stays in memory as long as the list does. A normal load leaves none.
unsigned lists;  // that still had something on them, for the log
void forgetAround(oCNpc* npc) {
  if (!npc->vobList.GetNum()) return;
  ++lists;
  npc->ClearVobList();
}

// What was thrown, dropped or shot has an AI until it lies still, and the AI counts the thing itself and whoever threw it. The engine loses them all.
void stopFlying(zCVob* vob) {
  constexpr Word VobMove = 0x00AAD720, Drop = 0x00AAD840, ArrowBase = 0x00AAD790;
  if (zCAIBase* ai = is(vob, Npc) ? nullptr : vob->callback_ai; ai && (is(ai, VobMove) || is(ai, Drop) || is(ai, ArrowBase))) vob->SetAI(nullptr);
}

// Removed objects that somebody still counts: ways their door, characters that stay asleep the old hero. Whoever has one after the load leaks it.
std::vector<zCVob*> lingering;
void freeOnes(std::vector<zCVob*>& vobs) {  // the last one to hold another frees that one as well
  for (bool again = true; again;) {
    again = false;
    for (zCVob*& vob : vobs)
      if (vob && vob->refCtr == 1) vob->Release(), vob = nullptr, again = true;
  }
  vobs.erase(std::remove(vobs.begin(), vobs.end(), nullptr), vobs.end());
}
void freeLingering() {
  freeOnes(lingering);
  std::string names;
  for (zCVob* vob : lingering) {
    names += " " + std::string(vob->_GetClassDef()->className.ToChar()) + " " + vob->GetObjectName().ToChar() + ":" + std::to_string(vob->refCtr - 1);
    vob->Release();
  }
  lingering.clear();
  if (!names.empty()) log("  still alive:%s", names.c_str());
}

void destroy(oCWorld* world, zCVob* vob) {
  hold(vob);
  if (is(vob, Npc)) {  // as oCWorld::DisposeVobs does
    auto* npc = static_cast<oCNpc*>(vob);
    npc->PostSaveGameProcessing();  // it takes back what it put away for the comparison, or that would never be freed
    npc->CleanUp();
    npc->DestroySpellBook();
    npc->RemoveFromAllSlots(0);
  }
  untouch(vob);
  if (inTree(vob)) world->RemoveVob(vob);
  else world->RemoveFromLists(vob);
  if (is(vob, Npc)) forgetAround(static_cast<oCNpc*>(vob));  // KmLib.dll leaves CleanUp out when there is no model
}

// Something outside the savegame ties this object to a character that is about to be replaced.
bool tied(zCVob* vob) {
  if (vob->eventManager && vob->eventManager->messageList.GetNum() > 0) return true;
  if (is(vob, MobInter)) {
    auto* mob = static_cast<oCMobInter*>(vob);
    if (mob->npcsCurrent > 0 || mob->inUseVob) return true;
    if (auto* model = is(vob, Fire) ? nullptr : zDYNAMIC_CAST<zCModel>(vob->visual); model && model->attachedVobList.GetNum()) return true;  // such as a flame
    return !is(vob, Fire) && (mob->state || mob->state_target || mob->Direction);  // not in a savegame: the engine reads every mob unused
  }
  return false;
}

std::map<std::string, unsigned> count(const std::vector<int>& which) {
  std::map<std::string, unsigned> out;
  for (int i : which) ++out[entries[i].vob ? entries[i].vob->_GetClassDef()->className.ToChar() : "?"];
  return out;
}
std::string text(const std::map<std::string, unsigned>& m) {
  std::string out;
  for (auto& [name, n] : m) out += " " + name + "=" + std::to_string(n);
  return out;
}

// The first difference of every kind of object, a few of each.
struct Differences {
  std::map<std::string, unsigned> bad, shown;
  void add(const Entry& e, const char* data, Word size, const char* when) {
    const std::string type = e.vob->_GetClassDef()->className.ToChar();
    ++bad[type];
    if (shown[type]++ >= (type == "oCNpc" ? 12u : 3u)) return;
    const char* old = blob.data() + e.from;
    Word i = 4;
    while (i < size && i < e.size && data[i] == old[i]) ++i;
    std::string before, after;
    char hex[4];
    for (Word k = i; k < i + 12; ++k) {
      if (k < e.size) std::snprintf(hex, sizeof(hex), "%02X ", static_cast<unsigned char>(old[k])), before += hex;
      if (k < size) std::snprintf(hex, sizeof(hex), "%02X ", static_cast<unsigned char>(data[k])), after += hex;
    }
    log("  %s: %s '%s' size %u -> %u, at %u: %s-> %s", when, type.c_str(), e.vob->GetObjectName().ToChar(), e.size, size, i, before.c_str(), after.c_str());
  }
};

void verify(const char* when) {
  Writer w;
  w.open(unsigned(entries.size()));
  for (int i = 0; i < int(entries.size()); ++i)
    if (!entries[i].hidden && entries[i].vob) w.announce(entries[i].vob, i);
  Differences d;
  unsigned checked = 0;
  for (int i = 0; i < int(entries.size()); ++i) {
    const Entry& e = entries[i];
    if (e.hidden || !e.vob) continue;
    const auto [data, size] = w.write(e.vob, i);
    ++checked;
    if (size != e.size || std::memcmp(data, blob.data() + e.from, size)) d.add(e, data, size, "after");
  }
  w.pause();
  w.close();
  log("verify %s: checked=%u differ:%s", when, checked, d.bad.empty() ? " none" : text(d.bad).c_str());
}

// What shows and is in no savegame. What restore() reads again has to look as after the engine's load.
std::string shown(zCVob* vob) {
  if (vob->type == zVOB_TYPE_LIGHT) return "";
  const auto one = [](zCVob* o) {
    return std::string(o->visual ? o->visual->_GetClassDef()->className.ToChar() : "nothing") + (at(o, 0x104) & 1 ? "" : " hidden");
  };
  std::string out = one(vob);
  if (vob->type == zVOB_TYPE_SOUND && at(vob, 0x140) & 0x40) out += ", starts";
  if (is(vob, Npc)) {
    auto* npc = static_cast<oCNpc*>(vob);
    for (int i = 0; i < npc->invSlot.GetNum(); ++i)
      if (auto* slot = npc->invSlot[i]; slot->vob)
        out += std::string(", ") + slot->name.ToChar() + ": " + slot->vob->GetObjectName().ToChar() + " as " + one(slot->vob);
  } else if (auto* holder = zDYNAMIC_CAST<oCMobItemSlot>(vob); holder && holder->insertedItem) out += ", item as " + one(holder->insertedItem);
  return out;
}
void keepPattern() {
  for (int i = 0; i < int(entries.size()); ++i)
    if (!entries[i].hidden && entries[i].vob) pattern[i] = shown(entries[i].vob);
}
void comparePattern(const std::vector<int>& back) {
  unsigned checked = 0, bad = 0, given = 0;
  for (int i : back) {
    const auto was = pattern.find(i);
    if (was == pattern.end()) continue;
    ++checked;
    if (const auto npc = asRead.find(entries[i].vob); npc != asRead.end()) given += npc->second.armed;
    const std::string now = shown(entries[i].vob);
    if (now != was->second && ++bad <= 12)
      log("WRONG: '%s' does not look as after a load of the engine: %s -> %s", entries[i].vob->GetObjectName().ToChar(), was->second.c_str(), now.c_str());
  }
  if (checked)
    log("%s after a load of the engine: %u objects read again, %u look different, %u got what they hold only by that", bad ? "WRONG, not as" : "  looks as",
        checked, bad, given);
}

// The archive packs what lies loose in an inventory, but after a load it stays loose until the next save.
class Loose {
  int* packs = nullptr;
  int was = 0;
public:
  explicit Loose(zCVob* vob) {
    if (is(vob, Npc)) packs = &at<int>(vob, 0x668 + 0xA4), was = *packs, *packs = 0;
  }
  ~Loose() {
    if (packs) *packs = was;
  }
  Loose(const Loose&) = delete;
};

// Mode 2: whoever would have stayed, or would have got only a few fields, was read again instead and has to be the one that we expected.
void compareExpected() {
  if (expected.empty()) return;
  unsigned bad = 0;
  AsInFile file;
  pen.resume();
  for (auto& [i, was] : expected) {
    const Loose loose(entries[i].vob);
    const auto [bytes, size] = pen.write(entries[i].vob, i);
    std::string now(bytes, size);
    if (entries[i].parent == -2) blocks::sortOverlays(now.data()), blocks::sortOverlays(was.data());
    const char* const data = now.data();
    blocks::Vob a, b;
    const bool readable = size == was.size() && blocks::vob(data, a) && blocks::vob(was.data(), b);
    const auto sameBox = [&] {
      float x[6], y[6];
      std::memcpy(x, a.box, 24), std::memcpy(y, b.box, 24);
      return std::equal(x, x + 6, y, [](float p, float q) { return std::abs(p - q) < .01f; });
    };
    Word at = readable ? Word(a.place - data) : 0;
    while (at < size && at < was.size() && data[at] == was[at]) ++at;
    if ((!readable || at < size || !sameBox()) && ++bad <= 12)
      log("WRONG: '%s' was read again and is not as expected, from byte %u of %u on", entries[i].vob->GetObjectName().ToChar(), at, size);
  }
  pen.pause();
  log("  %u that could have stayed were read again, %u of them are not as expected", unsigned(expected.size()), bad);
  expected.clear();
}

// What one load is about to do. The engine destroys the world and builds it again in two places, so this has two steps as well.
struct Plan {
  bool ready = false, failed = false;
  std::vector<Living> all;
  std::vector<char> stays, kept;  // by index in all, by entry
  unsigned removed = 0;
  std::string note;
  double took = 0;
} plan;

// Mode 2: an object belongs to each list once.
void twice(oCWorld* world, const char* when) {
  for (void* list : { static_cast<void*>(world->voblist), static_cast<void*>(world->voblist_npcs), static_cast<void*>(world->voblist_items) }) {
    std::unordered_map<void*, bool> seen;
    for (void* node = at<void*>(list, 8); node; node = at<void*>(node, 8))
      if (auto* vob = at<zCVob*>(node, 4); !seen.emplace(vob, true).second)
        log("WRONG twice in a list of the world, %s: %s '%s'", when, vob->_GetClassDef()->className.ToChar(), vob->GetObjectName().ToChar());
  }
}

// The items that a character, a chest or a holder has.
template <class F> void carried(zCVob* vob, F add) {
  const auto all = [&](zCListSort<oCItem>& list) {
    for (auto* i = list.GetNextInList(); i; i = i->GetNextInList()) add(i->GetData());
  };
  if (is(vob, Npc)) {
    auto* npc = static_cast<oCNpc*>(vob);
    all(npc->inventory2.inventory);
    for (auto* slots : { &npc->invSlot, &npc->tmpSlotList })
      for (int i = 0; i < slots->GetNum(); ++i) add((*slots)[i]->vob);
    add(npc->carry_vob);
  } else if (auto* box = zDYNAMIC_CAST<oCMobContainer>(vob)) all(box->containList);
  else if (auto* holder = zDYNAMIC_CAST<oCMobItemSlot>(vob)) add(holder->insertedItem);
}
// All of them. The count of references does not tell: the game loses one when something is picked up.
std::vector<void*> owned(oCWorld* world) {
  std::vector<void*> out;
  const auto add = [&](void* item) { out.push_back(item); };
  std::unordered_map<void*, bool> holders;  // by the functions of the class
  for (auto* n = world->voblist_npcs->GetNextInList(); n; n = n->GetNextInList()) carried(n->GetData(), add);
  for (auto* n = world->voblist->GetNextInList(); n; n = n->GetNextInList()) {
    zCVob* vob = n->GetData();
    const auto [found, fresh] = holders.try_emplace(at<void*>(vob, 0));
    if (fresh) found->second = zDYNAMIC_CAST<oCMobContainer>(vob) || zDYNAMIC_CAST<oCMobItemSlot>(vob);
    if (found->second) carried(vob, add);
  }
  std::sort(out.begin(), out.end());
  return out;
}

// Instead of oCWorld::DisposeVobs: only what differs from the snapshot goes.
void clean(oCWorld* world) {
  const ListsCutShort others;
  const double start = now();
  // The same preparation the engine gives a savegame; LoadWorldDyn lights the fires again.
  for (auto* n = world->voblist->GetNextInList(); n;) {
    zCVob* vob = n->GetData();
    n = n->GetNextInList();
    if (is(vob, Fire) && !flamesStay()) virt(vob, 0x120);
  }
  const double fired = now();
  std::vector<oCNpc*> npcs;
  npcs.reserve(sleepers.size() + 200);
  for (auto* n = world->voblist_npcs->GetNextInList(); n; n = n->GetNextInList()) npcs.push_back(n->GetData());
  // It puts away what a character holds for a moment, so most have nothing to do. A plugin in the function may want to see all.
  std::vector<char> holding(npcs.size(), 1);
  if (*reinterpret_cast<unsigned char*>(0x00748880) == 0x6A) spread(npcs.size(), [&](size_t i) { holding[i] = holds(npcs[i]); }, 64);
  for (size_t i = 0; i < npcs.size(); ++i)
    if (holding[i]) npcs[i]->PreSaveGameProcessing();
  const double processed = now();
  reinterpret_cast<void(__cdecl*)()>(0x005D4A80)();  // zCRenderLightContainer::S_ReleaseVobLightRefs

  const double unlit = now();
  plan = {};
  plan.ready = true;
  auto& all = plan.all = living(world);
  auto& stays = plan.stays;
  auto& kept = plan.kept;
  stays.assign(all.size(), 0);
  lists = 0;
  kept.assign(entries.size(), 0);
  zCVob* camera = ogame->GetCameraVob();
  const double walked = now();

  // What stays: the same object, under the same parent, with the same saved state.
  std::vector<int> changed;
  const Routines living = routines();
  unsigned repaired = 0, fresh = 0, moved = 0, held = 0, awake = 0, renewed = 0;
  Differences d;
  Writer& w = pen;
  w.resume();
  std::optional<Narrow> noDays;  // set() reads states, and the engine would look for the routine of each. restore() does it for all
  if (!originals.empty()) noDays.emplace(&manager->rtnList, [](void*) { return false; }, false);
  std::vector<int> number(all.size());
  size_t next = 0;  // most objects are still in the order of the snapshot
  for (size_t i = 0; i < all.size(); ++i) {
    if (next < entries.size() && entries[next].vob == all[i].vob) number[i] = int(next);
    else {
      const auto found = known.find(all[i].vob);
      number[i] = found == known.end() ? -1 : found->second;
    }
    if (number[i] >= 0) next = number[i] + 1;
    if (!all[i].hidden && (number[i] < 0 || entries[number[i]].hidden)) w.announce(all[i].vob, number[i] < 0 ? int(entries.size() + i) : number[i]);
  }
  const double announced = now();
  std::optional<AsInFile> before(std::in_place);
  std::vector<unsigned long long> prints(all.size());
  std::vector<char> busy(all.size());
  const double single = now();
  spread(all.size(), [&](size_t i) {
    if (number[i] < 0 || all[i].hidden) return;
    prints[i] = print(all[i].vob);
    busy[i] = tied(all[i].vob);
  });
  const double printed = now();
  std::map<zCClassDef*, unsigned> unknown;
  for (size_t i = 0; i < all.size(); ++i) {
    const Living& l = all[i];
    const int e = number[i];
    if (l.parent >= 0 && !stays[l.parent]) continue;
    if (l.hidden) {  // after a normal load there are only flames, the glow of items (below) and the camera
      stays[i] = l.vob == camera || (l.parent >= 0 && (all[l.parent].hidden || is(all[l.parent].vob, Fire)));
      if (e >= 0) kept[e] = stays[i];
      continue;
    }
    if (e < 0) {
      ++fresh;
      continue;
    }
    const int parent = l.parent < 0 ? l.parent : number[l.parent];
    if (entries[e].hidden || entries[e].parent != parent) {
      ++moved;
      changed.push_back(e);
      continue;
    }
    if (l.parent != -2 && entries[e].npc) {
      ++awake;
      changed.push_back(e);
      continue;
    }
    if (busy[i]) {
      ++held;
      changed.push_back(e);
      continue;
    }
    const auto disguised = [&] {
      const auto as = sleepers.find(e);
      return as != sleepers.end() && as->second.as.looks != looks(static_cast<oCNpc*>(l.vob));
    };
    if (entries[e].renew || (l.parent == -2 && (disguised() || undressed(static_cast<oCNpc*>(l.vob)))) || ofTalk(l.vob) || keysMoved(l.vob)) {
      ++renewed;
      changed.push_back(e);
      continue;
    }
    const char* data;
    Word size;
    const auto same = [&] {
      std::tie(data, size) = w.write(l.vob, e);
      return size == entries[e].size && !std::memcmp(data, blob.data() + entries[e].from, size);
    };
    const auto known = [&](unsigned long long print) {
      if (!print || print != entries[e].print) return false;
      if (mode != 2 || same()) return true;
      log("WRONG number: %s '%s' is not as it was", entries[e].type->className.ToChar(), l.vob->GetObjectName().ToChar());
      d.add(entries[e], data, size, "before");
      return false;
    };
    if (!prints[i]) ++unknown[entries[e].type];
    bool fine = known(prints[i]);
    if (!fine && prints[i] && entries[e].print && putBack(e, l.vob, living)) {
      fine = known(print(l.vob));
      repaired += fine;
    }
    if (!fine) {
      const bool given = !entries[e].print && originals.count(e);  // it gets fields of another savegame, so it cannot be right yet
      if ((given || !same()) && (!putBack(e, l.vob, living) || (++repaired, !same()))) {
        if (mode == 2) d.add(entries[e], data, size, "before");
        changed.push_back(e);
        continue;
      }
      entries[e].print = print(l.vob);
    }
    stays[i] = kept[e] = 1;
    if (l.parent == -2) {
      clearState(static_cast<oCNpc*>(l.vob));
      forgetAround(static_cast<oCNpc*>(l.vob));
      if (const auto found = sleepers.find(e); found != sleepers.end()) putInstance(static_cast<oCNpc*>(l.vob), found->second.as);
    } else l.vob->visualAlpha = 1, l.vob->visualAlphaEnabled = 0;                  // not in the archive either
    if (l.vob->type == zVOB_TYPE_SOUND) at<unsigned char>(l.vob, 0x140) &= ~0x40;  // soundAutoStart, a load takes it from soundIsRunning
    if (entries[e].spot) at(l.vob, 0x124) = 0, at<float>(l.vob, 0x120) = 0;        // zCVobSpot: nobody stands there any more
  }
  w.pause();
  before.reset();
  noDays.reset();
  const double looked = now();
  // Who refers to an object that goes has to go too, and so do the children.
  std::vector<char> carrier(entries.size(), 0);
  for (auto& [e, to] : links) carrier[e] = !entries[e].vob || is(entries[e].vob, Npc);
  unsigned linked = 0;
  for (bool again = true; again;) {
    again = false;
    for (auto& [e, to] : links) {
      const auto drop = [&](int which) {
        kept[which] = 0;
        again = true;
        ++linked;
        changed.push_back(which);
      };
      if (kept[e] && std::any_of(to.begin(), to.end(), [&](int other) { return !kept[other]; })) drop(e);
      if (!kept[e] && carrier[e])  // what a character holds goes with it
        for (int other : to)
          if (kept[other]) drop(other);
    }
    if (!again) break;
    for (size_t i = 0; i < all.size(); ++i)
      if (stays[i] && ((number[i] >= 0 && !kept[number[i]]) || (all[i].parent >= 0 && !stays[all[i].parent]))) {
        stays[i] = 0;
        if (number[i] >= 0) kept[number[i]] = 0;
      }
  }
  std::unordered_map<void*, bool> glow;
  for (size_t i = 0; i < all.size(); ++i)
    if (stays[i] && is(all[i].vob, Item))
      if (void* effect = static_cast<oCItem*>(all[i].vob)->effectVob) glow[effect] = true;
  std::vector<oCVisualFX*> burning;  // of a fire shadowbeast: a normal load lights its flames and their smoke again
  for (size_t i = 0; i < all.size(); ++i)
    if (stays[i] && is(all[i].vob, Npc))
      for (int k = 0; k < static_cast<oCNpc*>(all[i].vob)->effectList.GetNum(); ++k) burning.push_back(static_cast<oCNpc*>(all[i].vob)->effectList[k]);
  while (!burning.empty()) {
    oCVisualFX* effect = burning.back();
    burning.pop_back();
    glow[effect] = true;
    for (int k = 0; k < effect->childList.GetNum(); ++k)
      if (effect->childList[k]) burning.push_back(effect->childList[k]);
  }
  for (size_t i = 0; i < all.size(); ++i)
    if (all[i].hidden && !stays[i]) {
      stays[i] = glow.count(all[i].vob) || (all[i].parent >= 0 && all[all[i].parent].hidden && stays[all[i].parent]);
      if (number[i] >= 0) kept[number[i]] = stays[i];
    }
  const double compared = now();
  const std::string kinds = text(count(changed));

  // Out with everything else, children first.
  std::vector<zCVob*> out;
  for (size_t i = all.size(); i--;)
    if (!stays[i]) {
      ++all[i].vob->refCtr;
      pen.drop(all[i].vob);
      out.push_back(all[i].vob);
    }
  const unsigned removed = unsigned(out.size());
  showLists(world);
  const double chosen = now();
  double destroyed;
  std::optional<Names> ofItems, ofCharacters;
  {
    std::unordered_map<void*, bool> going;
    // What they carry as well: a character puts it into the world before it goes.
    for (zCVob* vob : out) going[vob] = true, carried(vob, [&](void* item) { going[item] = true; });
    const auto goes = [&](void* vob) { return going.count(vob) != 0; };
    const auto routine = [&](void* entry) { return going.count(static_cast<oCRtnEntry*>(entry)->npc) != 0; };
    const auto box = [&](void* entry) { return going.count(static_cast<oCRtnManager::TRtn_WayBox*>(entry)->npc) != 0; };
    const Narrow vobs(world->voblist, goes), npcs(world->voblist_npcs, goes), items(world->voblist_items, goes), days(&manager->rtnList, routine, false),
        x(&manager->wayboxListX, box, false), y(&manager->wayboxListY, box, false), z(&manager->wayboxListZ, box, false);
    for (zCVob* vob : out) destroy(world, vob);
    for (zCVob* vob : out) stopFlying(vob);
    destroyed = now();
    ofItems.emplace(0x00AB11D4), ofCharacters.emplace(0x00AB1ED8);
    freeOnes(out);
    lingering.insert(lingering.end(), out.begin(), out.end());
    ofItems->forget(goes), ofCharacters->forget(goes);
  }
  manager->UpdateGlobalRoutineEntry();
  const double freed = now();
  // What a character carried stays in the lists of the world. A normal load empties the lists.
  const auto carried = owned(world);
  out.clear();
  for (auto* n = world->voblist->GetNextInList(); n; n = n->GetNextInList()) {
    zCVob* vob = n->GetData();
    if (!inTree(vob) && (is(vob, Item) ? !std::binary_search(carried.begin(), carried.end(), static_cast<void*>(vob)) : vob->refCtr == 1)) out.push_back(vob);
  }
  {
    std::unordered_map<void*, bool> going;
    for (zCVob* vob : out) going[vob] = true;
    const auto goes = [&](void* vob) { return going.count(vob) != 0; };
    const Narrow vobs(world->voblist, goes), npcs(world->voblist_npcs, goes), items(world->voblist_items, goes);
    for (zCVob* item : out) world->RemoveFromLists(item);
  }
  ofItems.reset(), ofCharacters.reset();
  const unsigned left = unsigned(out.size());
  if (mode == 2) twice(world, "cleaned");
  plan.removed = removed;
  plan.ready = true;
  const double end = now();
  plan.took = end - start;
  char note[400];
  std::snprintf(note, sizeof(note),
                "put back=%u changed=%u (awake=%u tied=%u moved=%u linked=%u unknown=%u) new=%u removed=%u left=%u prepare=%.1f compare=%.1f remove=%.1f",
                repaired, unsigned(changed.size()), awake, held, moved, linked, renewed, fresh, removed, left, walked - start, compared - walked,
                end - compared);
  plan.note = note;
  plan.note += " kinds:" + kinds;
  log("cleaned: %s", plan.note.c_str());
  if (lists) log("  %u characters still perceived something", lists);
  log("  prepare: fires %.1f, characters %.1f, lights %.1f, walk %.1f", fired - start, processed - fired, unlit - processed, walked - unlit);
  log("  remove: destroy %.1f, free %.1f, left behind %.1f", destroyed - chosen, freed - destroyed, end - freed);
  std::string without;
  for (auto& [type, n] : unknown) without += " " + std::string(type->className.ToChar()) + "=" + std::to_string(n);
  log("  compare: announce %.1f, numbers %.1f, each %.1f, links %.1f, without a number:%s", announced - walked, printed - single, looked - printed,
      compared - looked, without.c_str());
}

// KmLib.dll forgets its names of waypoints when a load begins and collects them again after zCWayNet::Unarchive.
// That one only adds points, so an archive without any leaves the net alone and wakes everybody who waits for it.
void announceWayNet(oCWorld* world) {
  if (!world->wayNet) return;
  auto* out = static_cast<zCArchiverGeneric*>(zarcFactory->CreateArchiverWrite(zARC_MODE_BINARY, 1, 0));
  out->WriteInt("waynetVersion", 1);
  out->WriteInt("numWaypoints", 0);
  out->WriteInt("numWays", 0);
  std::vector<char> bytes(out->cbuffer->buffer, out->cbuffer->buffer + out->cbuffer->pos_byte);
  out->Close();
  out->Release();
  zCBuffer buffer(bytes.data(), Word(bytes.size()));
  zCArchiver* in = zarcFactory->CreateArchiverRead(&buffer, 0);
  virt(world->wayNet, 8, in);
  in->Close();
  in->Release();
}

// The routine of this hour and the one before are not in the archive: oCNpc_States::Unarchive looks them up. As oCRtnManager::FindRoutine, but for all at once.
struct Hour {
  oCRtnEntry *now = nullptr, *other = nullptr;
};
std::unordered_map<oCNpc*, Hour> hours() {
  std::unordered_map<oCNpc*, Hour> out;
  out.reserve(4000);
  auto* clock = ogame->GetWorldTimer();
  for (auto* i = reinterpret_cast<oCRtnManager*>(0x00AB31C8)->rtnList.next; i; i = i->next) {
    oCRtnEntry* r = i->data;
    Hour& h = out[r->npc];
    if (h.now && h.other) continue;
    (!h.now && clock->IsTimeBetween(r->hour1, r->min1, r->hour2, r->min2) ? h.now : h.other) = r;
  }
  return out;
}

// The end of a load gives every character another box around its ways and leaves the old one. They are all equal, so one is enough here.
void oneBoxEach() {
  using Box = oCRtnManager::TRtn_WayBox;
  auto* manager = reinterpret_cast<oCRtnManager*>(0x00AB31C8);
  std::unordered_map<void*, bool> seen, extra;
  const auto drop = [](zCListSort<Box>& list, auto&& wrong) {
    for (auto* before = &list; auto* node = before->next;) {
      if (!wrong(node->data)) {
        before = node;
        continue;
      }
      before->next = node->next;
      reinterpret_cast<void(__thiscall*)(void*, void*)>(0x00566680)(reinterpret_cast<void*>(0x008D83B4), node);  // zCMemPoolBase::Free
    }
  };
  drop(manager->wayboxListX, [&](Box* box) { return !seen.emplace(box->npc, true).second && extra.emplace(box, true).second; });
  const auto known = [&](Box* box) { return extra.count(box) != 0; };
  drop(manager->wayboxListY, known);
  drop(manager->wayboxListZ, known);
  for (auto& [box, yes] : extra) reinterpret_cast<void(__cdecl*)(void*)>(0x00565F60)(box);
}

// Reads the objects of the list, the ones they refer to first. Two that refer to each other start with an empty one.
bool readAll(Reader& in, const std::vector<int>& back, unsigned& blanks) {
  std::unordered_map<int, zCObject*> blank;
  std::vector<int> todo = back, later;
  while (!todo.empty()) {
    for (int i : todo) {
      if (!in.ready(i)) {
        later.push_back(i);
        continue;
      }
      const auto empty = blank.find(i);
      zCObject* into = empty == blank.end() ? nullptr : empty->second;
      in.entry = i;
      zCObject* o = in.read({ entries[i].from, entries[i].size }, into);
      if (!o || (into && o != into)) return false;
      in.list[Base + i] = o;
      if (o->_GetClassDef() != entries[i].type) return false;
    }
    if (later.size() == todo.size()) {
      const auto next = std::find_if(later.begin(), later.end(), [&](int i) { return !blank.count(i); });
      if (next == later.end()) return false;
      zCObject* o = entries[*next].type->CreateNewInstance();
      if (!o) return false;
      if (is(o, Npc)) static_cast<oCNpc*>(o)->attribute[0] = 1;  // nobody takes a dead one for an enemy
      blank[*next] = in.list[Base + *next] = o;
      ++blanks;
    }
    todo.swap(later);
    later.clear();
  }
  in.entry = -1;
  return true;
}

// Somebody who talked while the game was saved has the same cutscene as the player of cutscenes. Each block brought its own, and the
// character would wait for the end of one that nobody plays.
void shareCutscenes(oCWorld* world) {
  if (!world->csPlayer) return;
  for (auto* n = world->voblist_npcs->GetNextInList(); n; n = n->GetNextInList()) {
    oCNpc* npc = n->GetData();
    auto* own = npc->eventManager ? static_cast<zCCSCutsceneContext*>(npc->eventManager->cutscene) : nullptr;
    for (auto* i = own ? world->csPlayer->playList.GetNextInList() : nullptr; i; i = i->GetNextInList()) {
      zCCSCutsceneContext* played = i->GetData();
      if (played == own) break;
      if (played->reference != own->reference || !played->roleVobList.IsInList(npc)) continue;
      ++played->refCtr;
      npc->eventManager->cutscene = played;
      own->Release();
      npc->eventManager->cutscene = played;  // the end of the other one may have cleared it
      break;
    }
  }
}

std::string overlays(const char* block) {
  const auto [at, size] = blocks::overlays(block);
  return std::string(block + at, size);
}
// A load turns the order of the overlays round, so reading the block of a loaded character would turn it once more.
// file: them as this load read them.
void keepOrder(int i, std::string file) {
  const std::string loaded = overlays(blob.data() + entries[i].from);
  if (file.size() == loaded.size() && file != loaded) orders[i] = std::move(file);
}
void putOrder(int i) {  // before it is read again
  const auto order = orders.extract(i);
  if (!order) return;
  char* const block = blob.data() + entries[i].from;
  order.mapped().copy(block + blocks::overlays(block).first, order.mapped().size());
}

unsigned adopted;  // new objects of the load that runs, when it is of another savegame; after it those that the snapshot holds otherwise
bool turned(const Entry& e) { return e.type && derived(e.type, 0x00AB18B0); }  // oCMobContainer
// What this load made of the blocks. back: the objects that it read. The snapshot holds them as they are now, or they would be new with every load.
// Returns how many it holds otherwise.
unsigned learnLoads(const std::vector<int>& back) {
  AsInFile file;
  unsigned left = 0;
  pen.resume();
  for (int i : back) {
    Entry& e = entries[i];
    if (!e.vob) continue;
    file.sound(e.vob);
    keepFrames(i, e.vob);
    const Loose loose(e.vob);
    const auto [data, size] = pen.write(e.vob, i);
    if ((e.parent == -2 || turned(e)) && blocks::alone(blocks::snapshot, i))
      remember(e.vob, e.parent == -2, std::string(blob.data() + e.from, e.size), std::string(data, size));
    std::string order = e.npc ? overlays(blob.data() + e.from) : "";
    if (!blocks::settle(blocks::snapshot, i, data, size)) {
      ++left;
      continue;
    }
    e.print = print(e.vob);
    if (e.npc) keepOrder(i, std::move(order));
  }
  pen.pause();
  for (auto& [i, block] : originals) {
    const Entry& e = entries[i];
    if (e.parent == -2) static_cast<oCNpc*>(e.vob)->bsphere3D = asRead.at(e.vob).sphere, learn(static_cast<oCNpc*>(e.vob), false);
    if (e.npc) keepOrder(i, overlays(block.data()));
    loads[e.vob] = { std::move(block), std::string(blob.data() + e.from, e.size) };
  }
  originals.clear();
  return left;
}

// zCTrigger::Unarchive 0x610CC4 reads who set it off, counts him and forgets him: the hero of that game would stay in memory for ever.
void giveBack(const std::vector<int>& back) {
  constexpr Word Trigger = 0x009A3D70, SavedOther = 0x160;
  for (int i : back) {
    const auto to = derived(entries[i].type, Trigger) ? links.find(i) : links.end();
    if (to == links.end() || to->second.size() != 1 || at<void*>(entries[i].vob, SavedOther)) continue;
    if (zCVob* other = entries[to->second[0]].vob; other && other->refCtr > 1) other->Release();
  }
}

// Instead of oCWorld::LoadWorld: the missing objects come back from the snapshot, parents first.
bool restore(oCWorld* world) {
  const ListsCutShort others;
  const double start = now();
  announceWayNet(world);
  const auto kept = std::move(plan.kept);
  const double before = plan.took;
  plan = {};
  std::vector<int> back;
  Reader in;
  in.open();
  for (int i = 0; i < int(entries.size()); ++i) {
    if (entries[i].hidden) continue;
    if (kept[i]) {
      in.list[Base + i] = entries[i].vob;
      continue;
    }
    back.push_back(i);
    if (const auto file = originals.find(i); file != originals.end())
      file->second.copy(blob.data() + entries[i].from, entries[i].size), originals.erase(file), sleepers.erase(i);
    else putOrder(i);
  }
  unsigned blanks = 0;
  showLists(world);
  std::unordered_set<void*> held;
  for (int i : back)
    if (const auto to = links.find(i); to != links.end())
      for (int other : to->second) held.insert(in.list[Base + other]);
  auto reading = std::make_unique<Reading>(world, [&](void* vob) { return held.count(vob) != 0; });
  asking = true;
  bool whole = false;
  try {
    whole = readAll(in, back, blanks);
  } catch (const std::bad_alloc&) {}
  asking = false;
  answers.clear();
  controls.clear();
  if (!whole || mode == 5) {
    reading.reset();
    manager->UpdateGlobalRoutineEntry();
    log("  the snapshot cannot be read back, the engine loads the savegame");
    // A character that dies outside a world still drops what it holds into one, so everything joins the world first.
    for (int i : back)
      if (zCObject* o = in.list[Base + i]) {
        world->AddVob(static_cast<zCVob*>(o));
        o->Release();
      }
    plan.failed = true;
    world->DisposeVobs();
    plan = {};
    keeping = false;
    forget();
    return false;
  }
  std::vector<zCVob*> made;
  unsigned asleep = 0;
  const double read = now();
  const auto insert = [&](int i) {
    Entry& e = entries[i];
    auto* vob = e.vob = static_cast<zCVob*>(in.list[Base + i]);
    e.print = 0;  // a load changes some of what it reads
    known[vob] = i;
    pen.announce(vob, i);
    if (e.parent == -2) {
      world->InsertInLists(vob);
      auto* npc = static_cast<oCNpc*>(vob);
      if (!sleepers.count(i)) keepPlain(i, vob, true);  // of another savegame: nothing was kept
      else keepInstance(npc, sleepers[i].as);           // from now on it is what the engine gives it, also a face by chance
      sleepers[i].before = npc->state.rtnBefore;        // the rest stays as it was saved
      sleepers[i].current = npc->state.rtnNow;
      ++asleep;
    } else {
      zCVob* parent = e.parent < 0 ? nullptr : entries[e.parent].vob;
      world->AddVobAsChild(vob, parent && parent->globalVobTreeNode ? parent->globalVobTreeNode : &world->globalVobTree);
      putFrames(i, vob);
      if (vob->type == zVOB_TYPE_LIGHT) reinterpret_cast<void(__thiscall*)(void*, float, int)>(0x00608320)(vob, at<float>(vob, 0x144), 1);
      made.push_back(vob);
      if (!locks.count(i) && !flames.count(i)) keepPlain(i, vob, false);
    }
    e.renew = false;
  };
  for (int i : back) insert(i);
  reading.reset();
  manager->UpdateGlobalRoutineEntry();
  letGo();
  putPlaces();
  measureMobs(world, back);
  renewWays(world);
  giveBack(back);
  for (int i : back) entries[i].vob->Release();
  const double built = now();
  if (mode == 2) twice(world, "built");

  if (sky.second) world->activeSkyControler = static_cast<zCSkyControler*>(in.read(sky, world->activeSkyControler));
  if (world->csPlayer) {  // as zCWorld::DisposeVobs does, then the saved one on top
    virt(world->csPlayer, 0x24);
    world->csPlayer->Release();
    world->csPlayer = nullptr;
    if (world->ownerSession) world->csPlayer = virt<zCCSPlayer*>(virt<void*>(world->ownerSession, 0x40), 0x18, static_cast<zCWorld*>(world));
    if (world->csPlayer && player2.second) world->csPlayer = static_cast<zCCSPlayer*>(in.read(player2, world->csPlayer));
    shareCutscenes(world);
  }
  for (zCVob* vob : made) vob->PostLoad();
  for (int i : back)
    if (entries[i].npc) learn(static_cast<oCNpc*>(entries[i].vob), entries[i].parent != -2);
  if (mode == 2) compareExpected();

  auto* manager = ogame->GetSpawnManager();
  for (const Spawn& s : spawns) {
    zCVob* npc = entries[s.npc].vob;
    auto* node = static_cast<oCSpawnManager::oTSpawnNode*>(reinterpret_cast<void*(__cdecl*)(Word)>(0x00565F50)(0x14));
    node->npc = static_cast<oCNpc*>(npc);
    ++npc->refCtr;
    node->spawnPos = s.pos;
    node->timer = s.timer;
    manager->spawnList.InsertEnd(node);
  }
  oneBoxEach();
  const double listed = now();
  if (mode == 2) {
    AsInFile file;
    for (const Entry& e : entries)
      if (e.vob) file.sound(e.vob);
    verify("after the load");
  }
  const double verified = now();
  if (mode == 2) log("  verify took %.1f", verified - listed);
  log("  restoring began %.1f after the load did", start - began);
  auto hour = hours();
  std::vector<oCNpc*> moved;  // to another routine
  for (auto* n = world->voblist_npcs->GetNextInList(); n;) {
    oCNpc* npc = n->GetData();
    n = n->GetNextInList();
    const auto found = known.find(npc);
    if (found == known.end() || !kept[found->second]) continue;
    npc->PostSaveGameProcessing();
    if (npc->homeWorld) continue;
    const Hour& h = hour[npc];
    npc->state.rtnNow = h.now ? h.now : h.other;
    npc->state.rtnBefore = h.other ? h.other : h.now;
    npc->state.rntChangeCount = 0;
    for (auto* s : { &npc->state.curState, &npc->state.nextState }) s->phase = -1, s->isRtnState &= 0xFF;  // the file has one byte for it, and -1 occurs
    npc->ClearPerception();
    for (auto& p : npc->percList) p.percFunc = -1;
    if (npc->effect.Length() && !npc->effectList.GetNum())
      npc->AddEffect(npc->effect, nullptr);  // out since it fell asleep; oCNpc::Unarchive lights it, 0x748689
    if (const auto a = sleepers.find(found->second); a != sleepers.end() && a->second.moved) moved.push_back(npc);
  }
  if (!moved.empty()) {
    auto* days = reinterpret_cast<oCRtnManager*>(0x00AB31C8);
    const Narrow few(
        &days->rtnList, [&](void* entry) { return std::find(moved.begin(), moved.end(), static_cast<oCRtnEntry*>(entry)->npc) != moved.end(); }, false);
    for (oCNpc* npc : moved) {
      npc->state.rtnNow = npc->state.rtnBefore = nullptr;
      days->UpdateSingleRoutine(npc);
    }
  }
  // The engine reads whoever is in the world, or is named by something there, before the way net: it finds no way for them.
  std::vector<char> early(entries.size(), 0);
  std::vector<int> todo;
  const auto reach = [&](int e) {
    if (!early[e]) early[e] = 1, todo.push_back(e);
  };
  for (int i = 0; i < int(entries.size()); ++i)
    if (entries[i].parent != -2) reach(i);
  while (!todo.empty()) {
    const auto to = links.find(todo.back());
    todo.pop_back();
    if (to != links.end())
      for (int other : to->second) reach(other);
  }
  const auto without = [](oCNpc* npc) { delete npc->state.rtnRoute, npc->state.rtnRoute = nullptr; };
  for (size_t i = 0; i < entries.size(); ++i)
    if (early[i] && entries[i].npc && entries[i].vob) without(static_cast<oCNpc*>(entries[i].vob));
  for (auto& [holder, npc] : in.within)
    if (early[holder]) without(npc);
  log("  routines given again: %u", unsigned(moved.size()));
  const unsigned left = learnLoads(back);
  if (adopted) adopted = left;
  const double end = now();
  if (mode == 2) comparePattern(back);
  log("  made=%u asleep=%u otherwise=%u blanks=%u read=%.1f insert=%.1f lists=%.1f rest=%.1f, both steps %.1f ms", unsigned(made.size()), asleep, left, blanks,
      read - start, built - read, listed - built, end - verified, before + end - start - (verified - listed));
  return true;
}

// ---- Another savegame of this map. Its file becomes the snapshot. An object that is equal in both keeps what the old one knows about it, for
// the others the bytes decide in clean(). Somebody asleep stays only as the engine has read it, see asRead.
constexpr unsigned Share = 24;    // one of so many objects may be new: far less time than the fastest load of the engine, in both games
constexpr unsigned Brief = 500;   // so many new ones take about 0.75 s: no loading screen
constexpr unsigned Plenty = 300;  // so many of them that differ from the snapshot after the load are worth another one
bool fresh;                       // the load that runs has a snapshot of its own

// Mode 2: the file has been understood to the last byte.
void checkFile(const std::string& file) {
  blocks::Split exact;
  blocks::Bytes again;
  if (!blocks::split(file.data(), Word(file.size()), exact, true)) return log("WRONG: the file of the world is read only once");
  blocks::compose(exact.blocks, exact.layout, again);
  const bool same = again.size() == file.size() && !std::memcmp(again.data(), file.data(), file.size());
  log(same ? "  its blocks give the same file" : "WRONG: the blocks of the file give another one");
  again.release();
  exact.blocks.bytes.release();
}

enum Equal : char { Other, All, AllButBox };  // AllButBox: putBack() gives the box to who has a visual
struct Change {
  blocks::Split split;
  std::vector<Entry> entries;
  std::vector<char> equal;                      // Equal, to the object of the old snapshot
  std::unordered_map<int, std::string> remade;  // blocks of what may stay: how a load would leave them
  blocks::Pairs pairs;
  std::unordered_map<int, std::vector<int>> links;
  std::unordered_map<int, Lock> locks;
  std::vector<blocks::Point> points;
  unsigned renewed = 0, asleep = 0, other = 0, awake = 0, unsaved = 0,
           given = 0;             // of those who sleep in the file: may stay, are others, were awake, are not as they were read, get some fields
  unsigned sizes = 0, begun = 0;  // others: whose box is not the one of the model, whose state a load begins again
  std::string why;                // the engine has to load
  ~Change() { split.blocks.bytes.release(); }
};
// How a load would leave the object, when we know what it made of another block of it. moved: scripts gave it another daily routine. oCNpc::Unarchive
// begins that one again at 0x7485C9, and with it the state of who is alive and in the middle of it, for the hour of the savegame.
bool remake(Change& c, int i, bool moved) {
  const Entry& e = c.entries[i];
  const auto was = loads.find(e.vob);
  if (was == loads.end() || !blocks::alone(c.split.blocks, i)) return false;
  const auto& [file, read] = was->second;
  std::string block(c.split.blocks.data(i), c.split.blocks.list[i].size);
  if (moved) {
    const bool in = blocks::inRoutine(block.data());
    if (in != blocks::inRoutine(file.data()) || (in && static_cast<oCNpc*>(e.vob)->attribute[0] > 0)) return ++c.begun, false;
  }
  if (block == file) block = read;
  else {
    if (e.parent != -2 || !blocks::remake(block.data(), file.data(), read.data())) return false;
    blocks::Vob now, before;
    blocks::vob(block.data(), now), blocks::vob(read.data(), before);
    if (std::memcmp(now.place, before.place, 48)) {  // the size of its model at another place, zCVob::SetVisual 0x602600
      auto* model = zDYNAMIC_CAST<zCModel>(e.vob->visual);
      if (!model || !model->modelProtoList.GetNum()) return false;
      const auto box = [&](const char* place) {
        zMAT4 at = e.vob->trafoObjToWorld;
        for (int row = 0; row < 3; ++row) std::memcpy(&at.v[row][3], place + 4 * row, 4), std::memcpy(&at.v[row], place + 12 + 12 * row, 12);
        zTBBox3D out;
        model->modelProtoList[0]->bbox3D.Transform(at, out);
        return out;
      };
      if (const zTBBox3D old = box(before.place); std::memcmp(&old, before.box, sizeof(old))) return ++c.sizes, false;
      const zTBBox3D made = box(now.place);
      std::memcpy(block.data() + (now.box - block.data()), &made, sizeof(made));
    }
    ++c.given;
  }
  c.remade[i] = std::move(block);
  return true;
}
void compare(Change& c) {
  const auto& split = c.split;
  const int count = int(split.parents.size());
  std::vector<int> parents(blocks::list.size(), blocks::Nobody);
  for (size_t i = 0; i < entries.size(); ++i)
    if (!entries[i].hidden) parents[i] = entries[i].parent;
  c.points = blocks::points(split.blocks, split.layout.world);
  if (!blocks::samePoints(c.points, blocks::points(blocks::snapshot, worldId)) ||
      blocks::ways(split.blocks, split.layout.world) != blocks::ways(blocks::snapshot, worldId))
    return void(c.why = "it has other ways");
  c.pairs = blocks::match({ split.blocks, split.parents }, { blocks::snapshot, parents });
  c.equal.assign(count, 0);
  spread(count, [&](size_t i) {
    const int old = c.pairs.there[i];
    if (old < 0) return;
    if (blocks::equal(split.blocks, int(i), blocks::snapshot, old, c.pairs)) c.equal[i] = All;
    else if (split.parents[i] != blocks::Asleep && blocks::measured(split.blocks.data(int(i))) &&
             blocks::equal(split.blocks, int(i), blocks::snapshot, old, c.pairs, true))
      c.equal[i] = AllButBox;
  });

  std::unordered_map<const blocks::Type*, zCClassDef*> types;
  c.entries.resize(count);
  for (int i = 0; i < count; ++i) {
    const blocks::Block& b = split.blocks.list[i];
    Entry& e = c.entries[i];
    const auto [type, added] = types.try_emplace(b.type);
    if (added) type->second = static_cast<zCClassDef*>(blocks::definition(*b.type));
    blocks::Vob vob;
    if (!type->second || !blocks::vob(split.blocks.data(i), vob)) return void(c.why = "unknown class " + b.type->name);
    e.type = type->second;
    e.npc = derived(e.type, Npc);
    e.spot = derived(e.type, Spot);
    e.parent = split.parents[i];
    e.awake = *vob.sleep & 3;
    e.from = b.from, e.size = b.size;
    const int old = c.pairs.there[i];
    if (old >= 0 && entries[old].type == e.type) e.vob = entries[old].vob;
    else c.equal[i] = Other;
    if (c.equal[i] == All) e.print = entries[old].print;
    if (e.parent == -2 && !e.npc) return void(c.why = "somebody asleep is no character");
    if (e.parent == -2) {
      auto* npc = static_cast<oCNpc*>(e.vob);
      const Since since = npc && sleepers.count(old) ? sinceRead(npc) : Since::Changed;
      if (since == Since::Same && !c.equal[i] && remake(c, i, sleepers.at(old).moved)) c.equal[i] = All;
      e.renew = since != Since::Same;
      ++(since == Since::Awake ? c.awake : !c.equal[i] ? c.other : since == Since::Changed ? c.unsaved : c.asleep);
    } else if (e.vob && !c.equal[i] && turned(e) && remake(c, i, false)) c.equal[i] = All;
    if (mode == 2 && c.remade.count(i)) e.renew = true;
    if (const auto made = c.remade.find(i); made != c.remade.end()) {
      const Entry& was = entries[old];  // most are left as the snapshot holds them already
      e.print = made->second.size() == was.size && !std::memcmp(made->second.data(), blob.data() + was.from, was.size) ? was.print : 0;
    }
    if (derived(e.type, 0x00AB1598)) {  // oCMobLockable
      const blocks::Lock lock = blocks::lock(vob);
      c.locks[i] = { lock.locked, zSTRING(lock.key), zSTRING(lock.code) };
    }
    for (Word k = b.first; k < b.first + b.count; ++k) {
      const blocks::Event& to = split.blocks.events[k];
      if (to.kind != blocks::Ref || to.id < 0 || to.id == i) continue;
      if (to.id >= count) return void(c.why = "an object refers to the sky or to a cutscene");
      c.links[i].push_back(to.id);
    }
    c.renewed += !e.vob || !c.equal[i] || e.renew || (e.npc && e.parent != -2);
  }
  for (int id : { split.sky, split.player }) {  // Reader::list ends with the last object of the world
    if (id < 0) continue;
    const blocks::Block& b = split.blocks.list[id];
    for (Word k = b.first; k < b.first + b.count; ++k)
      if (const blocks::Event& to = split.blocks.events[k]; to.kind == blocks::Ref && to.id >= count && to.id != id)
        return void(c.why = "the sky or a cutscene refers to something outside the world");
  }
}

bool takeOver(int number) {
  const double start = now();
  const std::string folder = writing::folderOf(number) + '/';
  std::string map = content(folder + "SAVEHDR.SAV");
  map.erase(map.find_last_not_of("\r\n") + 1);
  if (map != homeFile.ToChar()) return log("slot %d is on another map", number), false;
  Change c;
  std::string file = content(folder + writing::saved(homeFile));
  if (!blocks::split(file.data(), Word(file.size()), c.split)) c.why = "its file is not as expected";
  else if (mode == 2) checkFile(file);
  std::string().swap(file);  // its memory is needed
  const double read = now();
  if (c.why.empty()) {
    compare(c);
    log("  asleep: %u stay, %u of them get some fields, %u are others, %u of them for their size and %u for their state, %u were awake, %u were changed",
        c.asleep, c.given, c.other, c.sizes, c.begun, c.awake, c.unsaved);
  }
  if (c.why.empty() && c.renewed > c.entries.size() / Share) c.why = "too much has changed";
  if (!c.why.empty()) {
    log("slot %d is left to the engine: %s, %u of %u objects are new, %.1f ms", number, c.why.c_str(), c.renewed, unsigned(c.entries.size()), now() - start);
    return false;
  }

  for (auto& [point, saved] : places) {
    const auto found = std::lower_bound(c.points.begin(), c.points.end(), blocks::Point{ point->name.ToChar() });
    if (found == c.points.end() || std::strcmp(found->name, point->name.ToChar()))
      return log("the point %s is not in slot %d, the engine loads it", point->name.ToChar(), number), false;
    std::memcpy(&saved, found->place, sizeof(saved));
  }

  // From here on it is the snapshot.
  const double compared = now();
  tell(&Part::forget);
  pattern.clear();
  expected.clear(), originals.clear(), orders.clear(), frames.clear();
  if (mode == 2) expected.swap(c.remade);
  for (auto& [i, block] : c.remade) {
    char* const place = c.split.blocks.bytes.data() + c.entries[i].from;
    originals[i].assign(place, block.size());
    std::memcpy(place, block.data(), block.size());
  }
  std::unordered_map<int, Asleep> asleep;
  std::unordered_map<int, zCOLOR> burning;
  for (int i = 0; i < int(c.entries.size()); ++i) {
    const Entry& e = c.entries[i];
    const int old = c.pairs.there[i];
    if (e.parent == -2 && !e.renew) {
      Asleep& a = asleep[i] = std::move(sleepers[old]);
      keepInstance(static_cast<oCNpc*>(e.vob), a.as);
      a.other |= originals.count(i) != 0;  // also when it got its fields with the load before
    }
    if (e.vob && flames.count(old)) {
      blocks::Vob light;
      blocks::vob(c.split.blocks.data(i), light);
      std::memcpy(&burning[i], blocks::color(light), 4);
    }
  }
  pen.close();
  entries.swap(c.entries);
  links.swap(c.links);
  sleepers.swap(asleep);
  locks.swap(c.locks);
  flames.swap(burning);
  head = c.split.layout.head;
  // The engine makes a list for as many objects as this names, up to 600 KB, for every single one that is read back.
  for (size_t i = c.split.layout.numberAt; i < head.size() && head[i] != '\n'; ++i) head[i] = i == c.split.layout.numberAt ? '0' : ' ';
  worldId = c.split.layout.world;
  spawns.clear();
  for (const blocks::Spawn& s : c.split.spawns) spawns.push_back({ s.npc, zVEC3(s.pos[0], s.pos[1], s.pos[2]), s.timer });
  static auto& types = *new std::vector<std::unique_ptr<blocks::Type>>;  // the blocks name them, and another thread may still write them when the game ends
  types.swap(c.split.types);
  blocks::replace(c.split.blocks);
  sky = place(c.split.sky);
  player2 = place(c.split.player);
  pen.open(unsigned(entries.size()));
  for (int i = 0; i < int(entries.size()); ++i)
    if (zCVob* vob = entries[i].vob) known[vob] = i, pen.announce(vob, i);
  pen.pause();
  adopted = c.renewed;
  fresh = true;
  log("slot %d read from its file: %u objects, about %u of them new; read %.1f, compared %.1f, taken over %.1f ms", number, unsigned(entries.size()), adopted,
      read - start, compared - read, now() - compared);
  return true;
}
// After a load of the engine: what it made of the file.
void learnFile(int number) {
  const double start = now();
  try {
    std::string file = content(writing::folderOf(number) + '/' + writing::saved(homeFile));
    blocks::Split split;
    struct Free {
      blocks::Split& split;
      ~Free() { split.blocks.bytes.release(); }
    } free{ split };
    if (!blocks::split(file.data(), Word(file.size()), split)) return log("  the file cannot be compared with what the engine made of it");
    std::string().swap(file);
    std::vector<int> parents(blocks::list.size(), blocks::Nobody);
    for (size_t i = 0; i < entries.size(); ++i)
      if (!entries[i].hidden) parents[i] = entries[i].parent;
    const auto pairs = blocks::match({ split.blocks, split.parents }, { blocks::snapshot, parents });
    for (int i = 0; i < int(split.parents.size()); ++i) {
      const int k = pairs.there[i];
      if (k < 0 || !entries[k].vob || (split.parents[i] == -2) != (entries[k].parent == -2)) continue;
      if (entries[k].npc) keepOrder(k, overlays(split.blocks.data(i)));
      if ((entries[k].parent != -2 && !turned(entries[k])) || !blocks::alone(split.blocks, i) || !blocks::alone(blocks::snapshot, k)) continue;
      remember(entries[k].vob, entries[k].parent == -2, std::string(split.blocks.data(i), split.blocks.list[i].size),
               std::string(blob.data() + entries[k].from, entries[k].size));
    }
  } catch (const std::bad_alloc&) { return log("no memory to compare the file with what the engine made of it"); }
  size_t bytes = 0;
  for (auto& [vob, l] : loads) bytes += l.file.size() + l.read.size();
  log("  what the engine made of %u objects, %.1f MB, is known in %.1f ms", unsigned(loads.size()), bytes / 1048576.0, now() - start);
}
bool adopt(int number) {
  try {
    return takeOver(number);
  } catch (const std::bad_alloc&) {
    log("no memory to read slot %d, the engine does it", number);
    forget();
    return false;
  }
}
// Mode 2: what the other direction makes of the file is this snapshot again.
void checkBlocks(const std::string& file) {
  Change c;
  if (!blocks::split(file.data(), Word(file.size()), c.split)) return log("WRONG: the file of the world cannot be read back");
  compare(c);
  unsigned differ = 0, first = 0;
  for (size_t i = c.equal.size(); i--;)
    if (c.equal[i] != All) ++differ, first = unsigned(i);
  const auto seen = std::count_if(entries.begin(), entries.end(), [](const Entry& e) { return !e.hidden && e.vob; });
  if (!c.why.empty()) log("WRONG: the file of the world: %s", c.why.c_str());
  else if (differ || c.equal.size() != size_t(seen))
    log("WRONG: read back, the file has %u objects instead of %u, %u are not as in the snapshot, the first is %u, %s", unsigned(c.equal.size()), unsigned(seen),
        differ, first, c.entries[first].type->className.ToChar());
  else log("the file read back: %u objects, all as in the snapshot", unsigned(seen));
}

// ---- Hooks
void objectDeleted(zCObject* o) {
  blocks::deleted(o);
  if (o == homeNet) homeNet = nullptr, slot = -1;  // made anew without loadWorld(): the snapshot knows points that are gone
  if (o == stoodNet) stoodNet = nullptr;
  if (!entries.empty())
    if (const auto found = known.find(o); found != known.end() && found->second < int(entries.size())) {
      if (entries[found->second].vob == o) entries[found->second].vob = nullptr;
      known.erase(found);
      pen.drop(o);
    }
  if (!asRead.empty()) asRead.erase(o);
  if (!loads.empty()) loads.erase(o);
}

using Archive = void(__fastcall*)(oCWorld*, int, zCArchiver&);
Archive archive;
void __fastcall archiveWorld(oCWorld* world, int edx, zCArchiver& ar) {
  archive(world, edx, ar);
  if (mode && mode != 4 && saving && !armed && !blocks::ours(&ar) && ogame && world == ogame->GetGameWorld()) take(world);
}

// zCWorld::SaveWorld asks for an archive. Without one it leaves out the rest, the file comes from the other thread.
using Create = zCArchiver*(__fastcall*)(void*, int, const zSTRING&, int, int, int);
Create create;           // null: the engine writes every savegame
blocks::Bytes composed;  // mode 2: to be compared with the file of the engine
std::string worldFile;

// The engine puts every fire out before a save and lights it again after it. We just leave the flames out of the archive.
bool alight;  // they still burn
void __fastcall beforeSave(oCMobFire* fire) {
  if (!saving || !writing::on || !create) return virt(fire, 0x120);
  alight = true;
}
void __fastcall afterSave(oCMobFire* fire) {
  if (!alight || (fire->state == 1 && !fire->fireVobtree)) virt(fire, 0x124);
}
void putOut(oCWorld* world) {
  if (alight)
    for (auto* n = world->voblist->GetNextInList(); n; n = n->GetNextInList())
      if (is(n->GetData(), Fire)) virt(n->GetData(), 0x120);
  alight = false;
}

zCArchiver* __fastcall createArchive(void* factory, int edx, const zSTRING& path, int kind, int savegame, int flags) {
  writing::World file;
  if (mode == 2) extras::slow();  // it moves particles
  if (writing::on && saving && kind == zARC_MODE_BINARY && savegame == 1 && !flags && ogame && ogame->GetGameWorld() && take(ogame->GetGameWorld(), &file)) {
    if (mode != 2) {
      if (writing::begin(std::move(file), path)) return nullptr;
    } else {
      composed.clear();
      writing::compose(file, composed);
      worldFile = writing::fileOf(path);
    }
  }
  if (saving && ogame && ogame->GetGameWorld()) {
    extras::slow();
    putOut(ogame->GetGameWorld());
  }
  return create(factory, edx, path, kind, savegame, flags);
}
void compareWorld() {
  if (worldFile.empty()) return;
  const std::string engines = content(worldFile);
  worldFile.clear();
  if (armed) checkBlocks(engines);
  // The second may have changed in between.
  const auto dateless = [](std::string file) {
    const size_t date = file.find("\ndate ");
    return date < 200 ? file.erase(date, file.find('\n', date + 1) - date) : file;
  };
  const std::string composed = dateless({ quickload::composed.begin(), quickload::composed.size() }), theirs = dateless(engines);
  Word i = 0;
  const Word size = Word((std::min)(composed.size(), theirs.size()));
  while (i < size && theirs[i] == composed.data()[i]) ++i;
  if (composed.size() == theirs.size() && i == size) log("the file of the world compared: %u bytes, the same", Word(engines.size()));
  else {
    Word differ = 0;
    for (Word k = 0; k < size; ++k) differ += theirs[k] != composed.data()[k];
    const auto shown = [&](const char* data) {
      std::string out;
      for (Word k = i > 40 ? i - 40 : 0; k < (std::min)(i + 40, size); ++k) out += k == i ? "[" : "", out += data[k] >= 32 && data[k] < 127 ? data[k] : '.';
      return out;
    };
    log("WRONG: the file of the world has %u bytes instead of %u, %u differ, the first at %u: '%s' instead of '%s'", unsigned(composed.size()),
        unsigned(theirs.size()), differ, i, shown(composed.data()).c_str(), shown(theirs.data()).c_str());
  }
}
using Save = void(__fastcall*)(oCGame*, int, int, int);
Save save;
bool savedNow;  // in this frame
void __fastcall writeSavegame(oCGame* game, int edx, int number, int globals) {
  waitForSaves();  // the engine repeats what a clone did not finish, and must not do that as a part of this save
  const double start = now();
  log("saving slot %d, mode %d", number, mode);
  if (!create || !writing::on || !chosen(true)) {  // the snapshot stays: a load compares it with the file
    if (mode == 4) forget();
    save(game, edx, number, globals);
    log("quicksave slot=%d took %.1f ms", number, now() - start);
    savedNow = true;
    return;
  }
  forget();
  writing::frame();  // the save before this one: its message must not take this snapshot away
  alight = false;
  if (oCWorld* world = game->GetGameWorld()) writing::expect(number, world->worldFilename);
  saving = writing::whole = true;
  save(game, edx, number, globals);
  saving = writing::whole = alight = false;
  writing::written();
  extras::report();
  if (mode == 2) compareWorld();
  if (armed) {
    slot = number;
    tell(&Part::saved);
  }
  log("quicksave slot=%d took %.1f ms", number, now() - start);
  savedNow = true;
}
using Load = void(__fastcall*)(oCGame*, int, int, int);
Load load;

bool loadedNow;
double frameBegan, frameEnd;  // the times of a save and a load outside the engine's functions
void(__cdecl* nextFrame)();
// Before the first snapshot: new memory costs more than what is written into it.
void prepare() {
  static bool done;
  if (done || !writing::on || !ogame || !ogame->GetGameWorld() || loadingSlot >= 0) return;
  done = true;
  int objects = 0;
  for (int i = 0; i < zCClassDef::classDefList->GetNum(); ++i) {
    zCClassDef* const type = (*zCClassDef::classDefList)[i];
    for (zCClassDef* base = type; base; base = base->baseClassDef)
      if (base == zCVob::classDef) objects += type->numLivingObjects;
  }
  blocks::prepare(Word(objects));
}
void __cdecl everyFrame() {  // CGameManager::Run, once in every turn of its loop
  prepare();
  if (!writing::frame()) forget();  // the snapshot is not in the savegame
  writing::announce();
  extras::again = false;
  const double start = now();
  if (savedNow) log("frame of the save: %.1f ms", start - frameBegan);
  if (loadedNow && frameBegan) log("frame of the load: %.1f ms, %.1f before it and %.1f after it", start - frameBegan, began - frameBegan, start - frameEnd);
  savedNow = loadedNow = false;
  frameBegan = start;
  nextFrame();
}

// A load makes a new zCAICamera, and the old one never lets go of the camera of the last talk. That one counts who talked, the hero as well.
void forgetTalk(oCGame* game) {
  zCAICamera* const ai = game->GetCameraAI();
  if (ai && ai->dialogCam && at<zCVob*>(ai, 0x98)) reinterpret_cast<void(__thiscall*)(zCAICamera*)>(0x004B1F30)(ai);  // zCAICamera::ReleaseLastDialogCam
}

void __fastcall loadSavegame(oCGame* game, int edx, int number, int globals) {
  waitForSaves();
  if (mode && mode != 4) forgetTalk(game);
  if (mode && mode != 4 && globals) writing::hush();
  if (!writing::frame()) forget();
  const double start = now();
  began = start;
  loadingSlot = globals ? number : -1;
  keeping = mode && mode != 4 && armed && homeNet && globals && game->GetGameWorld() == home && home->worldFilename == homeFile && chosen(false) &&
            !writing::triggers(number);
  fresh = false;
  adopted = 0;
  if (keeping && (number != slot || !writing::unchanged())) keeping = adopt(number);
  if (keeping) tell(&Part::begin);
  load(game, edx, number, globals);
  freeLingering();  // the load turned into another one half way
  if (keeping) tell(&Part::end);
  if (armed && fresh) {
    slot = number;
    writing::expect(number, home->worldFilename);
    writing::written();
  }
  keeping = false;
  loadingSlot = -1;
  log("load slot=%d took %.1f ms", number, now() - start);
  if (mode == 2 || mode == 4 || mode == 5)
    if (oCNpc* hero = oCNpc::player)
      log("  player: %s known=%d references=%d tree=%d", hero->GetObjectName().ToChar(), int(known.count(hero)), hero->refCtr,
          hero->globalVobTreeNode != nullptr);
  loadedNow = true;
  frameEnd = now();
}

int __fastcall loadWorld(oCWorld* world, int, const zSTRING& name, int kind) {
  if (plan.ready && world == home && kind == 1) {
    const bool done = restore(world);
    freeLingering();
    if (done) {
      if (adopted > Plenty) take(world, nullptr, true);  // reading and writing changes some objects, and they would be new with every load
      tell(&Part::restored);
      return 1;
    }
  }
  if (plan.ready) world->DisposeVobs();  // never seen: the load turned into another one half way
  plan = {};
  keeping = false;
  if (!saving) forget();
  const int done = virt<int>(world, 0x10, &name, kind);
  // Now it is what the file says. Right after this the engine lights the fires and calls the scripts, as it will after restore().
  if (done && kind == 1 && loadingSlot >= 0 && mode && mode != 4) fresh = take(world, nullptr, true);
  if (fresh) {
    for (size_t i = 0; i < entries.size(); ++i)
      if (entries[i].vob && !entries[i].hidden) keepFrames(int(i), entries[i].vob);
    stood = standing(), stoodNet = world->wayNet, learnFile(loadingSlot);
  }
  if (fresh && mode == 2) keepPattern();
  return done;
}
__declspec(naked) void loadWorldSite() {
  __asm {
    mov ecx, eax
    jmp loadWorld
  }
}
// Called for CacheVisualsIn, right before the engine destroys every object of a world that it is about to load again.
int __fastcall beforeDispose(oCGame* game) {
  if (keeping) {
    clean(home);
    return 1;
  }
  game->CacheVisualsIn();
  return 0;
}
__declspec(naked) void cacheSite() {
  __asm {
    call beforeDispose
    test eax, eax
    jz engine
    mov dword ptr [esp], 0x006C6A74
  engine:
    ret
  }
}

}

bool fast() { return keeping; }
bool brief() { return keeping && adopted <= Brief && !otherScripts(); }
std::string savegameFolder() { return writing::folderOf(loadingSlot); }
bool checks() { return mode == 2; }
std::string content(const std::string& path) {
  std::string out;
  FILE* in = _fsopen(path.c_str(), "rb", _SH_DENYNO);
  if (!in) return out;
  std::fseek(in, 0, SEEK_END);
  out.resize((std::max)(std::ftell(in), 0l));
  std::rewind(in);
  if (std::fread(out.data(), 1, out.size(), in) != out.size()) out.clear();
  std::fclose(in);
  return out;
}
double now() {
  LARGE_INTEGER t, f;
  QueryPerformanceCounter(&t);
  QueryPerformanceFrequency(&f);
  return 1000.0 * t.QuadPart / f.QuadPart;
}
void deleted(zCObject* o) { objectDeleted(o); }
bool saves() { return saving; }
void leave() {
  mode = 0;
  saving = writing::on = writing::whole = extras::on = false;
}

void write(Word address, const void* bytes, unsigned count) {
  DWORD old;
  auto* code = reinterpret_cast<void*>(address);
  VirtualProtect(code, count, PAGE_EXECUTE_READWRITE, &old);
  std::memcpy(code, bytes, count);
  VirtualProtect(code, count, old, &old);
  FlushInstructionCache(GetCurrentProcess(), code, count);
}
// Puts a call at the site and returns what was called there before, null when it was no plain call.
void* call(Word site, const void* to) {
  const auto* code = reinterpret_cast<unsigned char*>(site);
  void* before = code[0] == 0xE8 ? reinterpret_cast<void*>(site + 5 + *reinterpret_cast<const int*>(code + 1)) : nullptr;
  unsigned char bytes[5] = { 0xE8 };
  *reinterpret_cast<int*>(bytes + 1) = int(reinterpret_cast<Word>(to) - site - 5);
  write(site, bytes, 5);
  return before;
}

void start(int wanted, unsigned without) {
  skipped = without;
  static bool hooked;
  mode = wanted;
  writing::on = extras::on = mode && mode != 4;
  if (!mode) forget();
  if (hooked || !mode) return;
  const unsigned char loadCall[] = { 0x8B, 0xC8, 0xFF, 0x52, 0x10 }, cacheCall[] = { 0xE8, 0x77, 0xF8, 0xFF, 0xFF };
  if (std::memcmp(reinterpret_cast<void*>(0x006CA4C8), loadCall, 5) || std::memcmp(reinterpret_cast<void*>(0x006C6A54), cacheCall, 5))
    return log("the load was changed by somebody else");
  // Calls inside CGameManager, the console and level changes keep the other way. Everybody's hooks are in the functions themselves.
  constexpr Word saveCall = 0x0042A5CB, loadCallSite = 0x0042A27D;
  if (at<unsigned char>(reinterpret_cast<void*>(saveCall), 0) != 0xE8 || at<unsigned char>(reinterpret_cast<void*>(loadCallSite), 0) != 0xE8)
    return log("the savegame calls were changed");
  save = reinterpret_cast<Save>(call(saveCall, &writeSavegame));
  load = reinterpret_cast<Load>(call(loadCallSite, &loadSavegame));
  void** archiveSlot = static_cast<void**>(at<void*>(ogame->GetGameWorld(), 0)) + 1;
  archive = reinterpret_cast<Archive>(*archiveSlot);
  if (at<unsigned char>(reinterpret_cast<void*>(0x00627A74), 0) != 0xE8 || !blocks::hook()) return log("the archive was changed by somebody else");
  traverse = reinterpret_cast<Traverse>(call(0x00627A74, reinterpret_cast<void*>(&writeTree)));
  extras::hook();  // before the parts: globals wants the call that writes the variables to itself
  if (writing::hook() && at<unsigned char>(reinterpret_cast<void*>(0x00627DBB), 0) == 0xE8) {
    create = reinterpret_cast<Create>(call(0x00627DBB, reinterpret_cast<void*>(&createArchive)));
    const unsigned char before[] = { 0xFF, 0x90, 0x20, 0x01, 0x00, 0x00 }, after[] = { 0xFF, 0x90, 0x24, 0x01, 0x00, 0x00 }, nothing = 0x90;
    if (same(0x006C5665, before, 6) && same(0x006C523A, after, 6)) {
      call(0x006C5665, reinterpret_cast<void*>(&beforeSave));
      write(0x006C566A, &nothing, 1);
      call(0x006C523A, reinterpret_cast<void*>(&afterSave));
      write(0x006C523F, &nothing, 1);
    }
  } else log("the engine writes every savegame");
  constexpr Word disableSlot = 0x0083D7EC;  // in the table of oCNpc
  disable = *reinterpret_cast<Disable*>(disableSlot);
  void* const watch = reinterpret_cast<void*>(&fallAsleep);
  write(disableSlot, &watch, 4);
  void* const mine = reinterpret_cast<void*>(&archiveWorld);
  write(Word(archiveSlot), &mine, 4);
  const unsigned char searchCall[] = { 0xE8, 0x24, 0xFF, 0xFF, 0xFF };  // in zCModelPrototype::SearchAni
  if (same(0x0058A097, searchCall, 5)) engineSearch = reinterpret_cast<Search>(call(0x0058A097, &quickSearch));
  const unsigned char controlsCall[] = { 0xE8, 0xF6, 0x0E, 0x00, 0x00 };  // in oCAniCtrl_Human::InitAnimations
  if (same(0x006A4CF5, controlsCall, 5)) engineControls = reinterpret_cast<InitControls>(call(0x006A4CF5, &quickControls));
  // The call of zCInputCallback::GetInput, whoever has it by now; Union took the call before it.
  if (at<unsigned char>(reinterpret_cast<void*>(0x00425E3A), 0) == 0xE8)
    nextFrame = reinterpret_cast<void(__cdecl*)()>(call(0x00425E3A, reinterpret_cast<const void*>(&everyFrame)));
  writing::frames = nextFrame != nullptr;
  call(0x006CA4C8, &loadWorldSite);
  call(0x006C6A54, &cacheSite);
  // zCVob::ArchivePacked leaves one flag bit as it was on the stack, so equal objects gave different bytes.
  const unsigned char flags[] = { 0x8A, 0x44, 0x24, 0x69, 0x85, 0xC9, 0x0F, 0x9F, 0xC1, 0x32, 0xC8, 0x80, 0xE1, 0x01, 0x32, 0xC1 };
  const unsigned char clean[] = { 0x33, 0xC0, 0x85, 0xC9, 0x0F, 0x9F, 0xC0, 0xEB, 0x07, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
  if (std::memcmp(reinterpret_cast<void*>(0x005FEB0E), flags, 16)) log("the flags of an object are not zeroed");
  else write(0x005FEB0E, clean, 16);
  printable = Print::allowed();
  hooked = true;
  std::string list;
  for (size_t i = 0; i < std::size(parts); ++i) {
    working[i] = !parts[i]->hook || parts[i]->hook();
    list += std::string(" ") + parts[i]->name + (!working[i] ? ":off" : skipped >> i & 1 ? ":left out" : "");
  }
  log("on, mode %d, parts:%s", mode, list.c_str());
}
}
