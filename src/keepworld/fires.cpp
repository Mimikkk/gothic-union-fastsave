// Fires, lamps and torches. A savegame does not hold whether they burn: the engine reads them cold and plays their whole day again
// from midnight, after dark even twice more in the next frames. Only the last entry before now counts, so each one goes straight to it.
#include "common.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

using namespace Gothic_II_Addon;

namespace quickload {
namespace {
constexpr Word MobInter = 0x00AB19A0, Fire = 0x00AB1698;
using Node = zCTree<zCVob>;
using Routine = zCListSort<oCGame::TObjectRoutine>;

bool is(zCObject* o, Word wanted) {
  for (void* c = o->_GetClassDef(); c; c = at<void*>(c, 0x3C))
    if (Word(c) == wanted) return true;
  return false;
}
bool on() { return fast() && !(skipped & 1); }

// ---- The state of one fire
// Used by a character since it was read: the engine's load would have reset more than the flame.
bool touched(oCMobFire* fire) {
  return fire->Direction || fire->mobStateAni != -1 || fire->npcStateAni != -1 || fire->state != fire->state_target || unsigned(fire->state) > 1;
}
// As right after the engine read it from a savegame.
void cool(oCMobFire* fire) {
  const bool reset = touched(fire);
  fire->DeleteEffects();
  fire->state = fire->state_target = fire->tmpState = fire->tmpStateChanged = 0;
  if (!reset) return;
  fire->Reset();
  fire->mobStateAni = fire->npcStateAni = -1;
}
bool burns(oCMobFire* fire) { return fire->state == 1 && fire->fireVobtree && fire->fireVobtree->homeWorld; }

// The light, the smoke and the sound of a flame, without what flickers. No savegame holds them, so a flame unlike the last one of its kind
// that the engine lit was changed by the game that ends here.
std::string shine(Node* node, zCVob* holder = nullptr) {
  if (!node) return "";
  zCVob* vob = node->data;
  char text[160];
  std::string out;
  if (holder) {  // where the flame itself is depends on its fire
    std::snprintf(text, sizeof(text), " %.0f", (vob->GetPositionWorld() - holder->GetPositionWorld()).Length());
    out = text;
  }
  if (vob->visual) {  // the engine hides and shows a light, which has none
    std::snprintf(text, sizeof(text), " %s/%d/%g", vob->visual->GetVisualName().ToChar(), int(vob->showVisual),
                  vob->visualAlphaEnabled ? vob->visualAlpha : 1.0f);
    out += text;
  }
  if (vob->type == zVOB_TYPE_LIGHT) {
    const auto& light = static_cast<zCVobLight*>(vob)->lightData;
    std::snprintf(text, sizeof(text), " %g/%X/%d", light.rangeAniScaleList.GetNum() ? 0.0f : light.range,
                  light.colorAniList.GetNum() ? 0u : reinterpret_cast<const Word&>(light.lightColor), int(light.isTurnedOn));
    out += text;
  }
  if (vob->type == zVOB_TYPE_SOUND) {  // all of its bits but whether it plays, 2, and has to start by itself, 0x40
    std::snprintf(text, sizeof(text), " %s/%g/%g/%X", at<zSTRING>(vob, 0x124).ToChar(), at<float>(vob, 0x138), at<float>(vob, 0x14C),
                  at<unsigned char>(vob, 0x140) & 0x3Du);
    out += text;
  }
  for (Node* child = node->firstChild; child; child = child->next) out += shine(child, vob);
  return out;
}
auto& shines = *new std::unordered_map<std::string, std::string>;
void learn(oCMobFire* fire) {
  if (burns(fire)) shines[fire->fireVobtreeName.ToChar()] = shine(fire->fireVobtree->globalVobTreeNode);
}
bool shinesAsLit(oCMobFire* fire) {
  const auto lit = shines.find(fire->fireVobtreeName.ToChar());
  return lit != shines.end() && lit->second == shine(fire->fireVobtree->globalVobTreeNode);
}

// Any other mob passes a trigger on, or does nothing at all.
bool deaf(oCMobInter* mob) { return at(at<void*>(mob, 0), 0x10) == 0x0071E7D0 && at(at<void*>(mob, 0), 0x14) == 0x0071EAC0 && !mob->triggerTarget.Length(); }

// The sound of every new flame makes the world sort all its zones again. Once after the last flame is enough.
using Sort = void(__cdecl*)(void*, unsigned, unsigned, void*);
Sort sortZones;
void* waiting;  // the sorter that waits
void __cdecl sortLater(void* first, unsigned count, unsigned size, void* order) {
  if (!waiting || at<void*>(reinterpret_cast<void*>(0x009A4684), 0) != waiting) sortZones(first, count, size, order);
}

// ---- Where every one of them has to be
struct Rule {
  const zSTRING* scheme;  // of every mob like this, or
  zCVob* object;          // just this one
  int state;
};
struct Target {
  oCMobInter* mob;
  oCMobFire* fire;  // null for a mob that only remembers the state
  int state;        // -1: no routine, stays as it was read
};

struct Day {
  std::vector<Rule> rules;  // the latest first
  std::vector<Target> targets;
  Routine* next = nullptr;  // the first entry still to come, null when the day is over
  Routine* last = nullptr;  // the latest one that is over, null when there was none
};
bool same(const zSTRING& a, const zSTRING& b) { return !std::strcmp(const_cast<zSTRING&>(a).ToChar(), const_cast<zSTRING&>(b).ToChar()); }
bool fits(const Rule& rule, oCMobInter* mob) {
  if (rule.object) return rule.object == mob;
  if (at(at<void*>(mob, 0), 0xA8) == 0x0071DBE0) return same(*rule.scheme, mob->sceme);  // GetScemeName without the copy
  return same(*rule.scheme, mob->GetScemeName());                                        // doors and beds add their side
}

// False when an entry is more than a fire that goes on or off: then the engine has to do it.
bool plan(oCGame* game, int now, Day& day) {
  oCWorld* world = game->GetGameWorld();
  Routine* head = game->objRoutineList.next;
  if (game->currentObjectRoutine && game->currentObjectRoutine != head) return false;
  for (day.next = head; day.next; day.last = day.next, day.next = day.next->next) {
    auto* entry = day.next->data;
    if (entry->hour1 * 60 + entry->min1 > now) break;
    if (unsigned(entry->stateNum) > 1 || unsigned(entry->type) > 1) return false;
    Rule rule{ &entry->objName, nullptr, entry->stateNum };
    if (entry->type == 1) {
      rule.object = world->SearchVobByName(entry->objName);
      if (!rule.object) continue;
      if (!is(rule.object, MobInter)) return false;
    }
    const auto older =
        std::find_if(day.rules.begin(), day.rules.end(), [&](const Rule& r) { return r.object == rule.object && (r.object || same(*r.scheme, *rule.scheme)); });
    if (older != day.rules.end()) day.rules.erase(older);
    day.rules.insert(day.rules.begin(), rule);
  }
  for (auto* n = world->voblist->GetNextInList(); n; n = n->GetNextInList()) {
    zCVob* vob = n->GetData();
    if (!vob->globalVobTreeNode || !is(vob, MobInter)) continue;
    auto* mob = static_cast<oCMobInter*>(vob);
    int state = -1;
    for (const Rule& rule : day.rules)
      if (fits(rule, mob)) {
        state = rule.state;
        break;
      }
    const bool fire = is(vob, Fire);
    if (!fire && state < 0) continue;
    if (!fire && !deaf(mob)) return false;
    day.targets.push_back({ mob, fire ? static_cast<oCMobFire*>(mob) : nullptr, state });
  }
  return true;
}

// ---- Mode 2: the engine does the same from cold fires
std::string look(Node* node, zCVob* from) {
  zCVob* vob = node->data;
  char text[200];
  const zVEC3 a = vob->GetPositionWorld(), b = from->GetPositionWorld();
  std::snprintf(text, sizeof(text), " %s:%s:%s@%.0f,%.0f,%.0f", vob->_GetClassDef()->className.ToChar(),
                vob->visual ? vob->visual->GetVisualName().ToChar() : "-", vob->vobPresetName ? vob->vobPresetName->ToChar() : "-", a[0] - b[0], a[1] - b[1],
                a[2] - b[2]);
  std::string out = text;
  if (vob->type == zVOB_TYPE_LIGHT) out += at<unsigned char>(vob, 0x166) & 1 ? "" : " static";
  if (vob->type == zVOB_TYPE_SOUND) out += " " + std::string(at<zSTRING>(vob, 0x124).ToChar()) + (at<unsigned char>(vob, 0x140) & 0x20 ? "" : " silent");
  for (Node* child = node->firstChild; child; child = child->next) out += look(child, from);
  return out;
}
std::string look(const Target& t) {
  char text[80];
  std::snprintf(text, sizeof(text), "temporary %d%s", t.mob->tmpState, t.mob->tmpStateChanged ? "!" : "");
  if (!t.fire) return text;
  std::snprintf(text + std::strlen(text), sizeof(text) - std::strlen(text), ", %d>%d way %d", t.mob->state, t.mob->state_target, int(t.mob->Direction));
  std::string out = text;
  oCMobFire* fire = t.fire;
  zCVob* flame = fire->fireVobtree;
  if (!flame) return out + " cold";
  if (!flame->homeWorld || !flame->globalVobTreeNode) return out + " flame outside the world";
  return out + (flame->globalVobTreeNode->parent == fire->globalVobTreeNode ? "" : " elsewhere") + look(flame->globalVobTreeNode, fire) +
         shine(flame->globalVobTreeNode);
}

// The zones around the hero in the next frame, and how many there are. Before it the engine still lists fires it lit far away.
std::string zones(oCWorld* world) {
  zTBBox3D here;
  here.mins = here.maxs = oCNpc::player->GetPositionWorld();
  if (world->zoneBoxSorter.sorted) world->zoneBoxSorter.UpdateActiveList(here, world->zoneActiveHandle);  // as ProcessZones
  else world->zoneBoxSorter.GetActiveList(here, world->zoneActiveHandle);
  std::vector<std::string> close;
  for (int i = 0; i < world->zoneActiveHandle.activeList.GetNum(); ++i) {
    zCZone* zone = world->zoneActiveHandle.activeList[i];
    const zVEC3 p = zone->GetPositionWorld();
    char text[80];
    std::snprintf(text, sizeof(text), " %s@%.0f,%.0f,%.0f", zone->_GetClassDef()->className.ToChar(), p[0], p[1], p[2]);
    close.push_back(text);
  }
  std::sort(close.begin(), close.end());
  std::string out = std::to_string(world->zoneGlobalList.GetNum()) + "/" + std::to_string(at<int>(&world->zoneBoxSorter, 0x18));
  for (const auto& text : close) out += text;
  return out;
}

using Change = void(__fastcall*)(oCGame*, int, int, int, int, int);
Change change;  // the engine's way
void compare(oCGame* game, int hour, int minute, const Day& day) {
  std::vector<std::string> mine;
  for (const Target& t : day.targets) mine.push_back(look(t));
  const std::string around = zones(game->GetGameWorld());
  const auto* next = game->currentObjectRoutine;
  const int last = game->oldRoutineDay;
  for (const Target& t : day.targets)
    if (t.fire) cool(t.fire);
    else t.mob->tmpState = 0;
  game->currentObjectRoutine = nullptr;
  const double start = now();
  change(game, 0, 0, 0, hour, minute);
  const double done = now();
  unsigned wrong = 0, moved = 0;
  std::vector<std::string> engine;
  for (size_t i = 0; i < mine.size(); ++i) {
    engine.push_back(look(day.targets[i]));
    if (engine[i] != mine[i] && wrong++ < 5)
      log("WRONG fire %s: %s, the engine has %s", day.targets[i].mob->GetObjectName().ToChar(), mine[i].c_str(), engine[i].c_str());
  }
  if (const std::string now = zones(game->GetGameWorld()); now != around) log("WRONG zones: %s, the engine has %s", around.c_str(), now.c_str());
  const bool over = !next;
  if (over) game->CheckObjectRoutines(), game->CheckObjectRoutines();  // the next two frames
  const double later = now();
  for (size_t i = 0; i < mine.size(); ++i)
    if (look(day.targets[i]) != engine[i]) ++moved;
  if (moved) log("WRONG fires: %u change in the next frames", moved);
  if (game->currentObjectRoutine != next || (over && game->oldRoutineDay != last))
    log("WRONG fires: next entry %p of day %d, the engine has %p of day %d", next, last, game->currentObjectRoutine, game->oldRoutineDay);
  log("  fires checked: %u, wrong %u, the engine took %.1f and then %.1f ms", unsigned(mine.size()), wrong, done - start, later - done);
}

bool settle(oCGame* game, int hour, int minute) {
  const double start = now();
  Day day;
  if (!plan(game, hour * 60 + minute, day)) return false;
  const double planned = now();
  unsigned lit = 0, out = 0, burning = 0, plain = 0;
  auto* zones = &game->GetGameWorld()->zoneBoxSorter;
  if (sortZones) waiting = zones;
  for (const auto& [mob, fire, state] : day.targets) {
    const bool good = !fire || (state == 1 ? burns(fire) && shinesAsLit(fire) : !fire->state && !fire->fireVobtree) && !touched(fire);
    if (!good) {
      out += fire->state == 1;
      cool(fire);
      if (state == 1) virt(fire->GetEM(0), 0x10, static_cast<zCVob*>(fire), static_cast<zCVob*>(fire)), ++lit, learn(fire);  // OnTrigger
    }
    mob->tmpState = state == 1;
    mob->tmpStateChanged = 0;
    burning += state == 1;
    plain += state < 0;
  }
  waiting = nullptr;
  at(zones, 0x40) = 0;  // not sorted: the next frame lists the zones anew. From the old place it can miss one when fires went out and the hero moved.
  auto* timer = game->GetWorldTimer();
  game->currentObjectRoutine = day.next ? day.next : game->objRoutineList.next;
  if (!day.next && (!day.last || timer->IsLater(day.last->data->hour1, day.last->data->min1))) {  // where the next two frames would end up
    game->currentObjectRoutine = nullptr;
    game->oldRoutineDay = timer->GetDay();
  }
  log("  fires at %d:%02d of day %d: %u, burning %u, without a routine %u, lit %u, put out %u, plan=%.1f all=%.1f ms", hour, minute, timer->GetDay(),
      unsigned(day.targets.size()), burning, plain, lit, out, planned - start, now() - start);
  if (checks()) compare(game, hour, minute, day);
  return true;
}

// ---- Hooks
void __fastcall timeChange(oCGame* game, int edx, int fromHour, int fromMinute, int hour, int minute) {
  if (on()) {
    if (settle(game, hour, minute)) return;
    for (auto* n = game->GetGameWorld()->voblist->GetNextInList(); n; n = n->GetNextInList())
      if (is(n->GetData(), Fire)) cool(static_cast<oCMobFire*>(static_cast<zCVob*>(n->GetData())));
    log("  fires: the engine plays their day");
  }
  const double start = now();
  change(game, edx, fromHour, fromMinute, hour, minute);
  for (auto* n = game->GetGameWorld()->voblist->GetNextInList(); n; n = n->GetNextInList())
    if (is(n->GetData(), Fire)) learn(static_cast<oCMobFire*>(static_cast<zCVob*>(n->GetData())));
  log("  fires by the engine: %.1f ms", now() - start);
}

// LoadWorldDyn lights what burned when it was saved. Nothing of what was read burns, and the living ones wait for settle().
int __cdecl waits() { return on(); }
__declspec(naked) void afterSave() {
  __asm {
    mov ebx, [eax + 8]
    call waits
    test eax, eax
    jz engine
    xor ebx, ebx
  engine:
    cmp ebx, esi
    ret
  }
}

bool hook() {
  const unsigned char list[] = { 0x8B, 0x58, 0x08, 0x3B, 0xDE, 0x74 }, site[] = { 0x6A, 0x00, 0x6A, 0x00, 0x8B, 0xCD, 0xE8 };
  // SetObjectRoutineTimeChange, CheckObjectRoutines, SetAllMobsToState, TraverseMobs, TriggerAllMobsToTmpState
  const std::pair<Word, std::vector<unsigned char>> functions[] = { { 0x006CACB0, { 0x6A, 0xFF, 0x68 } },
                                                                    { 0x006CABB0, { 0x56, 0x8B, 0xF1 } },
                                                                    { 0x0071CCD0, { 0x51, 0x8B, 0x4C } },
                                                                    { 0x0071CD00, { 0x64, 0xA1, 0x00 } },
                                                                    { 0x0071CE90, { 0x8B, 0x44, 0x24 } } };
  for (auto& [address, bytes] : functions)
    if (!quickload::same(address, bytes.data(), unsigned(bytes.size()))) return false;
  if (!quickload::same(0x006CA6B8, list, sizeof(list)) || !quickload::same(0x006C7166, site, sizeof(site))) return false;
  change = reinterpret_cast<Change>(call(0x006C716C, &timeChange));
  call(0x006CA6B8, &afterSave);
  if (at<unsigned char>(reinterpret_cast<void*>(0x0063BF24), 0) == 0xE8) sortZones = reinterpret_cast<Sort>(call(0x0063BF24, &sortLater));
  return true;
}
}

bool flamesStay() { return on() && change; }
const Part fires{ "fires", hook };
}
