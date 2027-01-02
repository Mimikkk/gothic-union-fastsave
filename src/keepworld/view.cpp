// What GD3D11 does at the end of a load for a world it never lost: it collects every object again (100 ms) and may bake the distant
// lights once more (2.7 s). What was taken out and put back it already knows, from the same calls as in the running game.
#include "common.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace Gothic_II_Addon;

namespace quickload {
namespace {
constexpr Word Enter = 0x006C96F0, EnterSite = 0x006C6CEF;
using EnterWorld = void(__thiscall*)(oCGame*, oCNpc*, int, const zSTRING&);
bool active;  // this load keeps the world and the part is not left out

// oCGame::EnterWorld from behind its first two instructions, where the renderer put its jump.
__declspec(naked) void plainEnter() {
  __asm {
    push -1
    push 0x0081A507
    mov eax, 0x006C96F7
    jmp eax
  }
}

// Every step of the progress bar draws a whole frame. A fast load is over before anybody could read it.
constexpr Word BarDraw = 0x0083C36C + 0x38, EngineDraw = 0x0046F300;
unsigned barFrames, barSkipped;
double barTime;
void __fastcall drawBar(void* bar) {
  if (active && fast()) {
    ++barSkipped;
    return;
  }
  const double start = now();
  reinterpret_cast<void(__thiscall*)(void*)>(EngineDraw)(bar);
  barTime += now() - start;
  ++barFrames;
}

// oCGame::OpenLoadscreen shows its picture once. We only leave that out: with its views there, the next step of the bar brings it
// when the engine has to load after all.
constexpr Word ScreenDraw = 0x006C2A52;
bool screenLeftOut;
void __cdecl drawScreen() {
  screenLeftOut = active && brief();
  if (screenLeftOut) return;
  virt(screen, 0x2C);
  virt(zrenderer, 0x10C, 0, 0, 0);  // Vid_Blit
}
bool hookScreen() {
  const unsigned char code[] = { 0x8B, 0x0D, 0x68, 0x64, 0xAB, 0,    0x8B, 0x01, 0xFF, 0x50, 0x2C, 0x8B, 0x0D, 0x08, 0x2F, 0x98,
                                 0,    0x8B, 0x11, 0x6A, 0,    0x6A, 0,    0x6A, 0,    0xFF, 0x92, 0x0C, 0x01, 0,    0 };
  if (!same(ScreenDraw, code, sizeof(code))) return false;
  unsigned char nothing[sizeof(code) - 5];
  std::memset(nothing, 0x90, sizeof(nothing));
  write(ScreenDraw + 5, nothing, sizeof(nothing));
  call(ScreenDraw, reinterpret_cast<const void*>(&drawScreen));
  return true;
}

// The renderer whose jump comes first in oCGame::EnterWorld; null when there is none or somebody else's. The first of all hooks leaves
// CC CC behind its jump. That one and this plugin's, which only takes the time, are left out with it.
HMODULE renderer() {
  const auto* code = beneath(Enter);
  const unsigned char rest[] = { 0xCC, 0xCC, 0x64, 0xA1, 0, 0, 0, 0, 0x50 };
  if (code[0] != 0xE9 || !same(Enter + 5, rest, 9)) return nullptr;
  const Word to = Enter + 5 + *reinterpret_cast<const int*>(code + 1);
  HMODULE module = nullptr;
  char path[MAX_PATH]{};
  if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<char*>(to), &module) ||
      !GetModuleFileNameA(module, path, MAX_PATH - 1))
    return nullptr;
  for (char& c : path) c = char(std::tolower(static_cast<unsigned char>(c)));
  return std::strstr(path, "\\gd3d11\\") ? module : nullptr;
}

// ---- GD3D11 git-fca8e4e12, g2a_avx2.dll. Other versions get along without: they only keep the wet ground of the moment and
// draw the few new objects without the glow of distant lights until the next normal load.
Word dll;
struct Vec {
  Word begin, end, room;
};
Word& in(Word address, unsigned offset = 0) { return *reinterpret_cast<Word*>(address + offset); }
Vec& vec(Word address, unsigned offset) { return *reinterpret_cast<Vec*>(address + offset); }
Word api() { return in(dll, 0x790154); }
Word farField() { return in(dll, 0x7F1824); }
template <class F> void each(Word map, unsigned slot, F f) {  // gtl::flat_hash_map: a control byte (negative = empty) and a slot
  const Word control = in(map), slots = in(map, 4), capacity = in(map, 0xC);
  for (Word i = 0; i < capacity; ++i)
    if (*reinterpret_cast<const signed char*>(control + i) >= 0) f(slots + i * slot);
}
Word objects() { return in(api(), 0xBD4) + 0x280; }  // zCVob* -> VobInfo*
Word models() { return in(api(), 0xBD4) + 0x2B0; }   // zCVob* -> SkeletalVobInfo*
Word lights() { return in(api(), 0xBD4) + 0x298; }   // zCVobLight* -> VobLightInfo*
Word registered() { return in(api(), 0xBD4) + 0x268; }
constexpr unsigned Indoor = 0x3C, Glow = 0x9C, Ambient = 0xA0;  // of a VobInfo

constexpr Word LightLoop = 0x2F340B;  // the jump over the loop of UnlinkVob that tells every light
bool known(HMODULE module) {
  const auto base = reinterpret_cast<Word>(module);
  if (base == dll) return dll != 0;
  dll = 0;
  const unsigned char collect[] = { 0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08, 0x83, 0xE4, 0xF8 }, rain[] = { 0x56, 0x8B, 0x35, 0x84, 0x08, 0xAB, 0x00 },
                      snow[] = { 0xC5, 0xFA, 0x10, 0x81, 0xB0, 0x0D, 0x00, 0x00 }, light[] = { 0x55, 0x8B, 0xEC, 0x6A, 0xFF },
                      push[] = { 0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x0C }, drop[] = { 0x56, 0x8B, 0xF1, 0x8B, 0x0E, 0x85, 0xC9 },
                      wait[] = { 0x57, 0xE8, 0xBA, 0x73, 0x28, 0x00 }, everyLight[] = { 0x3B, 0xF8, 0x74, 0x4E, 0x0F, 0x1F, 0x00 };
  if (in(base, in(base, 0x3C) + 8) != 0x6B29986B || !same(base + 0x2F93D0, collect, 9) || !same(base + 0x302BC0, rain, 7) || !same(base + 0x2D7650, snow, 8) ||
      !same(base + 0x580930, light, 5) || !same(base + 0x14490, push, 6) || !same(base + 0xD700, drop, 7) || !same(base + 0x2FF550, wait, 6) ||
      !same(base + LightLoop - 2, everyLight, 7))
    return false;
  dll = base;
  return true;
}

// For every object that leaves the world the renderer searches its list of all movable ones, 44,000 entries each time. During a fast
// load the list stands aside, and what went away is taken out of it once, in the end. It also tells all 8,700 lights, although only
// those with a shadow cube listen, and D3D12 has none.
constexpr unsigned Movable = 0xC38;  // GothicAPI::DynamicMeshVobs
Vec aside{};
bool standsAside;
Word world;  // GothicAPI::WorldGeneration: another one when the renderer threw everything away, because the engine loads after all
bool retired(Word info) { return reinterpret_cast<const char*>(info)[0x14] != 0; }  // still allocated: these are freed some frames later
void checkMovable() {                                                               // for the check: entries of nobody, and twice the same
  std::unordered_set<Word> living, seen;
  living.reserve(131072);
  each(objects(), 8, [&](Word slot) { living.insert(in(slot, 4)); });
  unsigned odd = 0, missing = 0;
  const Vec& list = vec(api(), Movable);
  for (Word i = list.begin; i != list.end; i += 4) odd += !living.count(in(i)) || !seen.insert(in(i)).second;
  for (Word info : living) {
    auto* vob = reinterpret_cast<zCVob*>(in(info, 8));
    if (seen.count(info) || vob->staticVob || missing++ > 4) continue;
    const zVEC3 at = vob->GetPositionWorld();
    log("  not in the list: %s '%s' at %.0f,%.0f,%.0f, shown %d", vob->_GetClassDef()->className.ToChar(), vob->GetObjectName().ToChar(), at[0], at[1], at[2],
        int(vob->showVisual));
  }
  log("%s  movable objects of the renderer: %u, wrong %u, not in the list %u", odd + missing ? "WRONG" : "", (list.end - list.begin) / 4, odd, missing);
}
bool listeners() {
  bool any = false;
  each(lights(), 8, [&](Word slot) { any |= in(in(slot, 4), 0x2C) != 0; });  // LightShadowBuffers
  return any;
}
bool quiet;
void tellLights(bool tell) {
  const unsigned char jump = tell ? 0x74 : 0xEB;
  write(dll + LightLoop, &jump, 1);
  quiet = !tell;
}
void standAside() {
  const HMODULE module = renderer();
  if (!module || !known(module) || standsAside) return;
  if (checks()) checkMovable();
  reinterpret_cast<void(__cdecl*)()>(dll + 0x2FF550)();  // WaitForVobReaders
  Vec& list = vec(api(), Movable);
  aside = list;
  list = {};
  world = in(api(), 0xBD8);
  standsAside = true;
  if (!listeners()) tellLights(false);
}
void comeBack() {
  if (!standsAside) return;
  standsAside = false;
  if (quiet) {
    if (checks() && listeners()) log("WRONG a light of the renderer missed what left the world");
    tellLights(true);
  }
  const auto release = [](Vec& v) { reinterpret_cast<void(__thiscall*)(Vec*)>(dll + 0xD700)(&v); };  // ~vector
  if (in(api(), 0xBD8) != world) return release(aside);
  Vec& list = vec(api(), Movable);
  Vec added = list;
  list = aside;
  Word to = list.begin;
  for (Word i = list.begin; i != list.end; i += 4)
    if (!retired(in(i))) in(to) = in(i), to += 4;
  list.end = to;
  for (Word i = added.begin; i != added.end; i += 4) reinterpret_cast<void(__thiscall*)(Vec*, Word)>(dll + 0x14490)(&list, i);  // push_back
  release(added);
  if (checks()) checkMovable();
}

// The table of the last bake, sorted by place and size of the object. This is how the renderer itself finds the light of an object.
struct Baked {
  int x, y, z, size;
  Word value;
  bool operator<(const Baked& o) const { return x != o.x ? x < o.x : y != o.y ? y < o.y : z != o.z ? z < o.z : Word(size) < Word(o.size); }
};
Word glow(const zTBBox3D& box) {
  const auto& table = vec(farField(), 0x38);
  const auto cut = [](float v) { return int(std::lround(v * 4.0f)); };
  const zVEC3 d = box.maxs - box.mins;
  const Baked key{ cut((box.mins[0] + box.maxs[0]) * 0.5f), cut((box.mins[1] + box.maxs[1]) * 0.5f), cut((box.mins[2] + box.maxs[2]) * 0.5f),
                   cut(std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])), 0 };
  const auto* end = reinterpret_cast<const Baked*>(table.end);
  const auto* found = std::lower_bound(reinterpret_cast<const Baked*>(table.begin), end, key);
  return found != end && !(key < *found) ? found->value : 0;
}
bool baked() { return reinterpret_cast<const char*>(farField())[0x18] != 0; }

struct Lamp {
  zCVobLight* vob;
  zVEC3 place;
  float range;
  zVEC3 color;
};
// A baked light that came back as a new object: the renderer would miss the old one and bake again.
unsigned mendLights() {
  if (!baked()) return 0;
  std::unordered_map<Word, Word> living;
  living.reserve(8192);
  each(lights(), 8, [&](Word slot) { living[in(slot)] = in(slot, 4); });
  unsigned mended = 0;
  auto& lamps = vec(farField(), 0xC);
  for (auto* lamp = reinterpret_cast<Lamp*>(lamps.begin); lamp != reinterpret_cast<Lamp*>(lamps.end); ++lamp) {
    const auto close = [&](zCVobLight* vob) { return (vob->GetPositionWorld() - lamp->place).LengthApprox() < 1.0f; };
    if (living.count(Word(lamp->vob)) && close(lamp->vob)) continue;
    for (auto& [vob, info] : living) {
      auto* fresh = reinterpret_cast<zCVobLight*>(vob);
      char* flags = reinterpret_cast<char*>(info);
      if (flags[0x16] || !fresh->lightData.isStatic || !close(fresh)) continue;  // FarFieldBaked
      lamp->vob = fresh;
      flags[0x16] = 1;
      ++mended;
      break;
    }
  }
  return mended;
}

// What GothicAPI::OnWorldLoaded would still have changed.
void refresh() {
  const Word game = api();
  reinterpret_cast<char*>(game)[0xDD0] = 0;                                                                      // _canRain
  *reinterpret_cast<float*>(game + 0xDA0) = reinterpret_cast<float(__vectorcall*)(Word)>(dll + 0x302BC0)(game);  // SceneWetness = GetRainFXWeight()
  reinterpret_cast<void(__fastcall*)(Word)>(dll + 0x2D7650)(game);                                               // ResetSnowCover
  // New objects are drawn from this list, like something dropped in the game. A loaded one also knows its room and its light.
  const bool outdoor = ogame->GetGameWorld()->bspTree.bspTreeMode == zBSP_MODE_OUTDOOR, lit = baked();
  const auto& added = vec(game, 0xCB8);
  for (Word i = added.begin; i != added.end; i += 4) {
    const Word info = in(i);
    auto* vob = reinterpret_cast<zCVob*>(in(info, 8));
    if (lit) in(info, Glow) = glow(vob->bbox3D);
    char& indoor = reinterpret_cast<char*>(info)[Indoor];
    if (indoor || !outdoor || !vob->vobLeafList.GetNum() || !vob->groundPoly || !vob->groundPoly->lightmap) continue;
    indoor = 1;
    reinterpret_cast<void(__fastcall*)(Word)>(dll + 0x580930)(info);  // UpdateEngineLight
  }
}

// ---- Mode 2: the renderer collects the world after all, and nothing may change.
struct State {
  std::unordered_map<Word, std::vector<Word>> objects;  // what an object looks like
  std::unordered_set<Word> models, registered, bakedLights;
};
State state() {
  State s;
  each(objects(), 8, [&](Word slot) {
    const Word info = in(slot, 4);
    s.objects[in(slot)] = { in(info, Glow), Word(reinterpret_cast<unsigned char*>(info)[Indoor]), Word(reinterpret_cast<unsigned char*>(info)[Ambient]),
                            in(info, 0x98) };
  });
  each(models(), 8, [&](Word slot) { s.models.insert(in(slot)); });
  each(registered(), 4, [&](Word slot) { s.registered.insert(in(slot)); });
  each(lights(), 8, [&](Word slot) {
    if (reinterpret_cast<char*>(in(slot, 4))[0x16]) s.bakedLights.insert(in(slot));
  });
  return s;
}
const char* name(Word vob) { return reinterpret_cast<zCVob*>(vob)->GetObjectName().ToChar(); }
void compareTree(const State& s) {
  std::unordered_set<Word> tree;
  std::vector<zCTree<zCVob>*> todo{ &ogame->GetGameWorld()->globalVobTree };
  unsigned missing = 0, extra = 0;
  while (!todo.empty()) {
    auto* node = todo.back();
    todo.pop_back();
    for (auto* child = node->firstChild; child; child = child->next) {
      todo.push_back(child);
      tree.insert(Word(child->data));
      if (child->data->visual && !s.registered.count(Word(child->data)) && missing++ < 5) log("WRONG the renderer does not have %s", name(Word(child->data)));
    }
  }
  const auto check = [&](Word vob, const char* list) {
    if (!tree.count(vob) && extra++ < 5) log("WRONG the renderer has %X in its %s, the world does not", vob, list);
  };
  for (Word vob : s.registered) check(vob, "objects");
  for (auto& [vob, look] : s.objects) check(vob, "meshes");
  for (Word vob : s.models) check(vob, "models");
  log("  renderer: world=%u registered=%u meshes=%u models=%u missing=%u extra=%u", unsigned(tree.size()), unsigned(s.registered.size()),
      unsigned(s.objects.size()), unsigned(s.models.size()), missing, extra);
}
void verify() {
  const State ours = state();
  compareTree(ours);
  const auto& added = vec(api(), 0xCB8);
  const unsigned listed = (added.end - added.begin) / 4;
  std::unordered_set<Word> unbaked;  // moved or dropped since the last bake: no glow before the load either
  for (Word i = added.begin; i != added.end; i += 4)
    if (!in(in(i), Glow)) unbaked.insert(in(in(i), 8));
  // The glow stays as the last bake made it, in the running game too. This bake sees what stands in this savegame, and a door or a chest in
  // another place shades a few objects around it.
  std::unordered_set<Word> asBaked;
  if (baked())
    for (auto& [vob, look] : ours.objects)
      if (look[0] == glow(reinterpret_cast<zCVob*>(vob)->bbox3D)) asBaked.insert(vob);
  const double start = now();
  reinterpret_cast<void(__thiscall*)(Word)>(dll + 0x2F93D0)(api());  // GothicAPI::OnWorldLoaded
  const double took = now() - start;
  const State theirs = state();
  unsigned wrong = 0, brighter = 0, moving = 0, shaded = 0;
  if (ours.models != theirs.models || ours.registered != theirs.registered || ours.objects.size() != theirs.objects.size())
    log("WRONG the renderer found other objects"), ++wrong;
  unsigned dark = 0;
  float nearest = 1e9f;
  for (Word vob : theirs.bakedLights)
    if (!ours.bakedLights.count(vob))
      ++dark, nearest = (std::min)(nearest, (reinterpret_cast<zCVob*>(vob)->GetPositionWorld() - player->GetPositionWorld()).LengthApprox());
  if (dark) log("WRONG lamps baked only after a full load: %u of %u, the nearest %.0f from the hero", dark, unsigned(theirs.bakedLights.size()), nearest);
  for (auto& [vob, look] : theirs.objects) {
    const auto found = ours.objects.find(vob);
    if (found == ours.objects.end()) continue;
    const auto& mine = found->second;
    // The new bake holds the flickering lights in another moment, so the glow only has to be there or not.
    int away = 0;
    for (int shift = 0; shift < 32; shift += 8) away = (std::max)(away, std::abs(int(look[0] >> shift & 0xFF) - int(mine[0] >> shift & 0xFF)));
    if (away && (unbaked.count(vob) || reinterpret_cast<zCVob*>(vob)->sleepingMode != zVOB_SLEEPING))
      away = 0, ++moving;  // the renderer drops it with the next move, such as of a boat
    brighter += away > 0;
    if (away > 12 && asBaked.count(vob)) away = 0, ++shaded;
    if ((away > 12 || look[1] != mine[1] || look[2] != mine[2] || look[3] != mine[3]) && wrong++ < 9)
      log("WRONG %s looks different: glow %08X -> %08X, indoor %u -> %u, ambient %u -> %u, ground %08X -> %08X", name(vob), mine[0], look[0], mine[1], look[1],
          mine[2], look[2], mine[3], look[3]);
  }
  if (shaded > 50) log("WRONG %u objects have the glow of another savegame", shaded), ++wrong;
  log("  renderer again: %.1f ms, added objects %u, glow changed %u (and %u in motion, %u clearly), wrong %u", took, listed, brighter, moving, shaded, wrong);
}

void __fastcall enterWorld(oCGame* game, int, oCNpc* hero, int move, const zSTRING& point) {
  // oCGame::Render draws nothing for 2.5 s after EnterWorld, so that textures and people settle. Here nothing has to.
  // GD3D11 leaves the wait out of every load.
  struct Shown {
    oCGame* game;
    ~Shown() {
      if (active && fast()) game->m_fEnterWorldTimer = 2500;
    }
  } shown{ game };
  log("  view: the loading screen was %s, the progress bar drew %u frames in %.1f ms and left out %u", screenLeftOut ? "left out" : "shown", barFrames, barTime,
      barSkipped);
  barFrames = barSkipped = 0;
  barTime = 0;
  const double start = now();
  const HMODULE found = active && fast() ? renderer() : nullptr;
  if (!found) {
    if (!active || !fast()) comeBack();
    reinterpret_cast<EnterWorld>(at<void*>(at<void*>(game, 0), 0x58))(game, hero, move, point);
    return log("  view: EnterWorld %.1f ms, the engine's way", now() - start);
  }
  reinterpret_cast<EnterWorld>(&plainEnter)(game, hero, move, point);
  const double entered = now();
  unsigned mended = 0;
  if (known(found)) {
    refresh();
    mended = mendLights();
  }
  log("  view: EnterWorld %.1f ms, renderer %.1f ms%s, added objects %u, lights mended %u%s", entered - start, now() - entered, dll ? "" : ", another version",
      dll ? (vec(api(), 0xCB8).end - vec(api(), 0xCB8).begin) / 4 : 0, mended, quiet ? ", no light listens" : "");
  if (dll) log("  renderer holds %u objects, %u meshes, %u models, %u lights", in(registered(), 8), in(objects(), 8), in(models(), 8), in(lights(), 8));
  if (dll && checks()) comeBack(), verify();  // the full collection reads the grass again, which looks like another world
}
__declspec(naked) void enterSite() {
  __asm {
    mov ecx, ebp
    jmp enterWorld
  }
}

// ---- In the first frame after every load the scripts give each lock a new combination. Their loop asks all 16,600 objects of the
// world, one by one, if they have one (190 ms). Ours goes through the same list and calls the script only for those that do.
constexpr Word Interpret = 0x00791960;  // zCParser::DoStack
int lockSite;                           // place in the scripts
Word everyNode;                         // List_ForFS
int(__cdecl* exitGame)();
bool fewer;  // this load is a fast one

void runScript(Word position) { reinterpret_cast<void(__thiscall*)(zCParser*, int)>(Interpret)(parser, int(position)); }
unsigned eachLock(int list, int function) {
  unsigned count = 0;
  int& current = at<int>(parser, 0x219C);
  const int before = current;
  for (auto* node = reinterpret_cast<zCListSort<zCVob>*>(list); node; node = node->next)
    if (auto* mob = node->data ? zDYNAMIC_CAST<oCMobLockable>(node->data) : nullptr; mob && mob->pickLockStr.Length())
      parser->CallFunc(function, int(node)), ++count;
  current = before;
  return count;
}
// With the same luck both ways have to find the same combinations.
void compareLocks(int list, int function) {
  const auto luck = reinterpret_cast<void(__cdecl*)(unsigned)>(0x007D2F8B);  // srand
  const auto all = [&] {
    std::vector<std::string> codes;
    for (auto* node = reinterpret_cast<zCListSort<zCVob>*>(list); node; node = node->next)
      if (auto* mob = node->data ? zDYNAMIC_CAST<oCMobLockable>(node->data) : nullptr) codes.push_back(mob->pickLockStr.ToChar());
    return codes;
  };
  const auto before = all();
  luck(1234);
  parser->datastack.Push(list), parser->datastack.Push(zPAR_TOK_PUSHINT), parser->datastack.Push(function), parser->datastack.Push(zPAR_TOK_PUSHINT);
  const double start = now();
  runScript(everyNode);
  const double took = now() - start;
  const auto theirs = all();
  luck(1234);
  eachLock(list, function);
  const auto ours = all();
  unsigned wrong = 0, changed = 0;
  for (size_t i = 0; i < ours.size(); ++i) wrong += ours[i] != theirs[i], changed += ours[i] != before[i];
  log("%s  locks: the scripts' own way %.1f ms, %u locks, %u with a new combination, %u other than theirs", wrong ? "WRONG" : "", took, unsigned(ours.size()),
      changed, wrong);
}
int __cdecl onExitGame() {  // stands in for the external ExitGame, which the patched place calls
  if (parser->stack.GetPopPos() != lockSite + 5) return exitGame();
  const double start = now();
  unsigned count = 0;
  if (fewer) {
    int function, list;
    parser->GetParameter(function);
    parser->GetParameter(list);
    count = eachLock(list, function);
    if (checks()) compareLocks(list, function);
  } else runScript(everyNode);
  log("  view: new combinations for %u locks in %.1f ms", count, now() - start);
  fewer = false;
  return 0;
}

zCPar_Symbol* scriptSymbol(const char* name) { return parser->GetSymbol(zSTRING(name)); }
bool hookLocks() {
  enum Op : unsigned char {
    Greater = 8,
    Assign = 9,
    Ret = 60,
    Call = 61,
    External = 62,
    Int = 64,
    Var = 65,
    Inst = 67,
    AssignInst = 74,
    JumpIfNot = 76,
    SetInst = 80
  };
  struct Step {
    unsigned char op;
    int argument;
  };
  const auto symbol = [](const char* name) { return parser->GetIndex(zSTRING(name)); };
  const auto place = [](const char* name) {
    const auto* s = scriptSymbol(name);
    return s ? s->single_intdata : -1;
  };
  unsigned char* const code = parser->stack.stack;
  const auto matches = [&](int from, std::initializer_list<Step> steps) {
    for (const Step& step : steps) {
      const bool wide = step.op >= Call && step.op != AssignInst;
      if (code[from] != step.op || (wide && at<int>(code, from + 1) != step.argument)) return false;
      from += wide ? 5 : 1;
    }
    return true;
  };
  const int whole = place("HANDLE_RANDOMIZEPICKLOCKS"), one = place("RANDOMIZEPICKLOCKS_SUB"), each = place("LIST_FORFS"), quit = symbol("EXITGAME");
  const int world = symbol("MEM_WORLD"), list = symbol("OWORLD.VOBLIST"), node = symbol("RANDOMIZEPICKLOCKS_SUB.NODE"),
            local = symbol("RANDOMIZEPICKLOCKS_SUB.L"), data = symbol("ZCLISTSORT.DATA");
  const int mob = symbol("RANDOMIZEPICKLOCKS_SUB.MOB"), length = symbol("RANDOMIZEPICKLOCKS_SUB.LENGTH");
  if (whole <= 0 || mob < 0 || length < 0 || one <= 0 || each <= 0 || quit < 0 || world < 0 || list < 0 || node < 0 || local < 0 || data < 0) return false;
  if (place("OCMOBLOCKABLE_CLASSDEF") != 0x00AB1598 ||
      !matches(whole, { { SetInst, world },
                        { Var, list },
                        { JumpIfNot, whole + 35 },
                        { SetInst, world },
                        { Var, list },
                        { Int, symbol("RANDOMIZEPICKLOCKS_SUB") },
                        { Call, each },
                        { Ret } }) ||
      !matches(one, { { Var, node },
                      { Assign },
                      { Var, node },
                      { Call, place("_^") },
                      { Inst, local },
                      { AssignInst },
                      { SetInst, local },
                      { Var, data },
                      { JumpIfNot, one + 136 },
                      { SetInst, local },
                      { Var, data },
                      { Call, place("HLP_IS_OCMOBLOCKABLE") },
                      { JumpIfNot, one + 136 },
                      { SetInst, local },
                      { Var, data },
                      { Call, place("_^") },
                      { Inst, mob },
                      { AssignInst },
                      { SetInst, mob },
                      { Var, symbol("OCMOBLOCKABLE.PICKLOCKSTR") },
                      { Call, place("STR_LEN") },
                      { Var, length },
                      { Assign },
                      { Int, 0 },
                      { Var, length },
                      { Greater },
                      { JumpIfNot, one + 136 } }) ||
      code[one + 136] != Ret)
    return false;
  lockSite = whole + 30;
  everyNode = each;
  zCPar_Symbol* const external = parser->GetSymbol(quit);
  exitGame = reinterpret_cast<int(__cdecl*)()>(external->adr);
  external->adr = reinterpret_cast<void*>(&onExitGame);
  code[lockSite] = External;
  at<int>(code, lockSite + 1) = quit;
  return true;
}

bool hook() {
  log("  view: locks %s", hookLocks() ? "found" : "stay with the scripts");
  if (const void* const mine = reinterpret_cast<const void*>(&drawBar); *reinterpret_cast<const Word*>(BarDraw) == EngineDraw) write(BarDraw, &mine, 4);
  if (!hookScreen()) log("  view: the loading screen belongs to somebody else, so it stays");
  const unsigned char code[] = { 0x8B, 0xCD, 0xFF, 0x50, 0x58 };  // mov ecx, ebp; call [eax+58h]
  if (!same(EnterSite, code, 5)) return false;
  call(EnterSite, reinterpret_cast<const void*>(&enterSite));
  return true;
}
void begin() {
  active = fewer = true;
  barFrames = barSkipped = 0;  // the bar of a save counts there too
  barTime = 0;
  standAside();
}
void end() {
  active = false;
  comeBack();
}
void forget() {
  active = fewer = false;
  comeBack();
}
}
const Part view{ "view", hook, nullptr, begin, nullptr, end, forget };
}
