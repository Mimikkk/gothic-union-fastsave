// Play that a load has to undo: around the hero, and a bit of everything all over the map.
#include "lab.hpp"
#include <algorithm>
#include <set>
#include <vector>

using namespace Gothic_II_Addon;

namespace {
unsigned state;
unsigned dice(unsigned sides) {
  state = state * 214013u + 2531011u;
  return (state >> 16 & 0x7FFF) % sides;
}
template <class T> std::vector<T*> some(zCListSort<zCVob>* list, size_t count, zCClassDef* exactly = nullptr) {
  std::vector<T*> all;
  for (auto* n = list->next; n; n = n->next)
    if (T* o = zDYNAMIC_CAST<T>(n->data); o && o->globalVobTreeNode && (!exactly || o->_GetClassDef() == exactly)) all.push_back(o);
  for (size_t i = all.size(); i > 1; --i) std::swap(all[i - 1], all[dice(unsigned(i))]);
  if (all.size() > count) all.resize(count);
  return all;
}
void collect(zCTree<zCVob>* node, std::vector<zCVob*>& out) {  // only good until something is removed, a fire that goes out as well
  for (auto* child = node->firstChild; child; child = child->next) {
    out.push_back(child->data);
    collect(child, out);
  }
}
template <class T> std::vector<T*> pick(const std::vector<zCVob*>& from, size_t count, zCClassDef* exactly = nullptr) {
  std::vector<T*> out;
  for (size_t tries = 0; tries < from.size() * 4 && out.size() < count; ++tries) {
    zCVob* vob = from[(dice(0x7FFF) * 0x7FFFu + dice(0x7FFF)) % from.size()];
    T* o = zDYNAMIC_CAST<T>(vob);
    if (o && (!exactly || o->_GetClassDef() == exactly) && std::find(out.begin(), out.end(), o) == out.end()) out.push_back(o);
  }
  return out;
}
int items[] = { 0, 0, 0 };
}

namespace lab {
std::string chaos(int seed) {
  state = unsigned(seed) * 7919u + 17u;
  oCWorld* world = ogame->GetGameWorld();
  auto* spawns = ogame->GetSpawnManager();
  if (!items[0])
    for (int i = 0, n = 0; i < parser->symtab.table.GetNum() && n < 3; ++i)
      for (const char* name : { "ITFO_APPLE", "ITMI_GOLD", "ITPO_HEALTH_01" })
        if (!std::strcmp(parser->symtab.table[i]->name.ToChar(), name)) items[n++] = i;
  int scripts = 0, talks = 0, people = 0, things = 0;

  for (int i = 0; i < parser->symtab.table.GetNum(); ++i) {
    zCPar_Symbol* s = parser->symtab.table[i];
    if (s->type != zPAR_TYPE_INT || s->flags || s->ele != 1 || s->single_intdata < 0 || s->single_intdata > 1000 || dice(20)) continue;
    const char* name = s->name.ToChar();
    if (std::strchr(name, '.')) continue;
    for (const char* part : { "MIS_", "KNOWS", "DAY", "TOLD", "FIRST", "ONCE", "REWARD" })
      if (std::strstr(name, part)) {
        ++s->single_intdata;
        ++scripts;
        break;
      }
  }
  for (auto* n = ogame->infoman->infoList.next; n; n = n->next)
    if (!dice(20)) n->data->told = !n->data->told, ++talks;
  for (auto* t = oCLogManager::GetLogManager().m_lstTopics.next; t; t = t->next) {
    if (!dice(5)) t->data->m_enuStatus = static_cast<decltype(t->data->m_enuStatus)>((int(t->data->m_enuStatus) + 1) % 4);
    if (!dice(8)) t->data->AddEntry(zSTRING("quicktest"));
  }
  for (int i = 0; i < 20; ++i) ogame->guilds->SetAttitude(1 + dice(60), 1 + dice(60), static_cast<unsigned char>(dice(4)));
  auto& rooms = ogame->portalman->portals;
  for (int i = 0; i < rooms.GetNum(); ++i)
    if (!dice(6)) rooms[i]->ownerGuild = 1 + dice(10), rooms[i]->ownerNpc = zSTRING("QUICKTEST");

  player->ChangeAttribute(NPC_ATR_STRENGTH, 3);
  player->ChangeAttribute(NPC_ATR_MANAMAX, 5);
  player->experience_points += 50;
  player->learn_points += 2;
  player->SetTalentSkill(oCNpcTalent::NPC_TAL_PICKLOCK, 1);
  player->ApplyOverlay(zSTRING("HUMANS_SPRINT.MDS"));
  if (items[0]) player->PutInInv(items[0], 7);
  int day, hour, minute;
  ogame->GetTime(day, hour, minute);
  ogame->SetTime(day + 1, hour, minute);
  if (auto* sky = static_cast<zCSkyControler_Outdoor*>(world->skyControlerOutdoor))
    ++sky->rainFX.m_iRainCtr, sky->rainFX.timeStartRain = 0.1f, sky->rainFX.timeStopRain = 0.9f;

  std::vector<oCNpc*> asleep;
  for (auto* n = world->voblist_npcs->next; n; n = n->next)
    if (n->data != player && !n->data->homeWorld && n->data->attribute[0] > 0) asleep.push_back(n->data);
  for (int i = 0; i < 100 && !asleep.empty(); ++i) {
    const unsigned at = dice(unsigned(asleep.size()));
    oCNpc* npc = asleep[at];
    asleep.erase(asleep.begin() + at);
    ++people;
    switch (i % 10) {
      case 0: npc->SetAttribute(0, 0); break;
      case 1: npc->attribute[0] = (std::max)(1, npc->attribute[0] / 2); break;
      case 2: ++npc->aiscriptvars[dice(90)]; break;
      case 3: npc->attitude = npc->tmp_attitude = dice(4); break;
      case 4:
        if (items[0]) npc->PutInInv(items[0], 2);
        break;
      case 5:
        if (auto* n = npc->inventory2.inventory.next)
          if (oCItem* item = npc->RemoveFromInv(n->data, 1)) world->RemoveVob(item);
        break;  // the lists of the world hold it, 0x70CFB2
      case 6:
        npc->SetGuild(1 + dice(12));
        npc->name[0] = zSTRING("QUICKTEST");
        break;
      case 7: spawns->DeleteNpc(npc); break;
      // No savegame holds these, so a load has to forget them.
      case 8:
        if (std::strstr(npc->head_visualName.ToChar(), "HUM_HEAD")) {
          zSTRING body = npc->body_visualName, head("HUM_HEAD_BALD");
          npc->SetAdditionalVisuals(body, npc->body_TexVarNr, npc->body_TexColorNr, head, 50, 1, -1);
        }
        break;
      case 9:
        npc->noFocus = !npc->noFocus;
        npc->damage[2] += 5;
        npc->soundVob = player;
        break;
    }
  }
  // A load gives back what the script of the instance gives. Animals have none, so look for those who do. Whoever lost one before a load
  // loses it after it as well: then he is as in the savegame, but not as after a load.
  static std::set<std::string> lost;
  for (oCNpc* npc : asleep)
    if (lost.count(npc->GetObjectName().ToChar()))
      while (npc->activeOverlays.GetNum()) npc->RemoveOverlay(zSTRING(npc->activeOverlays[0])), ++people;
  for (int i = 0, bare = 0; i < 2000 && bare < 20 && !asleep.empty(); ++i) {
    oCNpc* npc = asleep[dice(unsigned(asleep.size()))];
    if (const int worn = npc->activeOverlays.GetNum())
      npc->RemoveOverlay(zSTRING(npc->activeOverlays[dice(unsigned(worn))])), lost.insert(npc->GetObjectName().ToChar()), ++bare, ++people;
  }
  // The engine leaves a node behind when it puts somebody with an effect to sleep. Easy to overlook, so change all of them.
  for (auto* n = world->voblist_npcs->next; n; n = n->next)
    if (oCNpc* npc = n->data; !npc->homeWorld && npc->globalVobTreeNode) npc->attribute[0] = 7, npc->attitude = 1, ++people;
  // Other daily routines: RTN_TOT_123 instead of RTN_START_123.
  for (int i = 0, changed = 0; i < 400 && changed < 12 && !asleep.empty(); ++i) {
    oCNpc* npc = asleep[dice(unsigned(asleep.size()))];
    zCPar_Symbol* now = parser->GetSymbol(npc->daily_routine);
    const char* name = now ? now->name.ToChar() : "";
    const char* number = std::strrchr(name, '_');
    if (std::strncmp(name, "RTN_", 4) || !number || number < name + 5) continue;
    for (const char* kind : { "TOT", "FOLLOW", "GUIDE", "WAIT" }) {
      const int to = parser->GetIndex(zSTRING((std::string("RTN_") + kind + number).c_str()));
      if (to < 0 || to == npc->daily_routine) continue;
      npc->state.ChangeRoutine(to);
      ++changed, ++people;
      break;
    }
  }

  for (auto* box : some<oCMobContainer>(world->voblist, 60)) {
    ++things;
    const unsigned what = dice(4);
    if (what == 0) box->SetLocked(!box->locked);
    else if (what == 1) box->SetPickLockStr(zSTRING("LLRR"));
    else if (what == 2 && items[1]) box->Insert(zfactory->CreateItem(items[1]));
    else if (auto* n = box->containList.next)
      if (oCItem* item = box->Remove(n->data, 1)) world->RemoveVob(item);
  }
  // Only doors and chests: the scripts of other mobs crash when nobody uses them.
  for (auto* mob : some<oCMobLockable>(world->voblist, 80))
    if (!mob->onStateFuncName.Length()) mob->OnTrigger(player, player), ++things;
  for (auto* mob : some<oCMobLockable>(world->voblist, 40))
    if (!mob->onStateFuncName.Length()) mob->OnUntrigger(player, player), ++things;
  for (auto* fire : some<oCMobFire>(world->voblist, 30)) dice(2) ? fire->OnTrigger(player, player) : fire->OnUntrigger(player, player), ++things;
  for (auto* door : some<oCMobDoor>(world->voblist, 30)) door->SetLocked(!door->locked), ++things;
  std::vector<zCVob*> all;
  collect(&world->globalVobTree, all);
  for (auto* mover : pick<zCMover>(all, 12)) mover->OnTrigger(player, player), ++things;
  for (auto* light : pick<zCVobLight>(all, 40)) {
    if (light->dontWriteIntoArchive) continue;  // the glow of an item: no script gets at it
    ++things;
    if (dice(2)) light->SetRange(light->lightData.range * 0.5f, 1);
    else light->lightData.lightColor.dword ^= 0x00202020;
  }
  for (auto* sound : pick<zCVobSound>(all, 20)) sound->OnUntrigger(player, player), ++things;
  for (auto* trigger : pick<zCTrigger>(all, 20)) --trigger->countCanBeActivated, ++things;
  for (auto* vob : pick<zCVob>(all, 30, zCVob::classDef)) vob->showVisual = 0, ++things;
  for (auto* vob : pick<zCVob>(all, 20, zCVob::classDef)) vob->SetCollDet(0), ++things;
  for (auto* vob : pick<zCVob>(all, 20, zCVob::classDef)) vob->MoveWorld(0, 40, 0), ++things;
  for (auto* vob : pick<zCVob>(all, 20, zCVob::classDef)) vob->visualAlpha = 0.5f, vob->visualAlphaEnabled = 1, ++things;
  for (auto* vob : pick<zCVob>(all, 10, zCVob::classDef)) vob->SetVisual(zSTRING("NW_NATURE_STONE_01.3DS")), ++things;
  std::vector<zCVob*> gone;
  for (auto* vob : pick<zCVob>(all, 40, zCVob::classDef))
    if (!vob->globalVobTreeNode->firstChild) gone.push_back(vob);
  std::vector<oCItem*> lying;
  for (auto* n = world->voblist_items->next; n; n = n->next)
    if (n->data->globalVobTreeNode && !dice(50)) lying.push_back(n->data);
  for (size_t i = 0; i < lying.size() && i < 30; ++i) gone.push_back(lying[i]);
  for (auto* vob : gone) world->RemoveVob(vob), ++things;
  all.clear();
  collect(&world->globalVobTree, all);
  for (int i = 0; i < 30 && items[2]; ++i) {
    oCItem* item = zfactory->CreateItem(items[2]);
    item->SetPositionWorld(all[dice(0x7FFF) % all.size()]->GetPositionWorld());
    world->AddVob(item);
    item->Release();
    ++things;
  }
  // No savegame holds the sound of a fire, and one that burns when it should is left alone. Every other one, so that some stay as they are.
  int silent = 0, burning = 0;
  for (auto* n = world->voblist->next; n; n = n->next) {
    auto* fire = zDYNAMIC_CAST<oCMobFire>(n->data);
    if (!fire || fire->state != 1 || !fire->fireVobtree || !fire->fireVobtree->globalVobTreeNode || burning++ % 2) continue;
    std::vector<zCVob*> parts;
    collect(fire->fireVobtree->globalVobTreeNode, parts);
    for (zCVob* part : parts)
      if (auto* sound = zDYNAMIC_CAST<zCVobSound>(part)) {
        sound->OnUntrigger(player, player), ++silent;
        break;
      }
  }
  return text("OK scripts=%d talks=%d people=%d things=%d silent=%d", scripts, talks, people, things, silent);
}

// Everything a player can change between a save and a load, in one go around the hero.
std::string mess(int count, bool die) {
  oCWorld* world = ogame->GetGameWorld();
  const zVEC3 here = player->GetPositionWorld();
  unsigned killed = 0, taken = 0, dropped = 0, moved = 0, wolves = 0;
  for (int i = 0; i < count; ++i) {
    // Nobody dies asleep: the engine would lose the weapon and its owner, oCAIVobMove::Init 0x69F686.
    if (oCNpc* npc = closest<oCNpc>(world->voblist, here, [](oCNpc* n) { return n != player && n->homeWorld && !n->IsDead(); })) {
      npc->SetAttribute(0, 0);
      npc->DoDie(player);
      ++killed;
    }
    if (oCItem* item =
            closest<oCItem>(world->voblist, here, [&](oCItem* n) { return n->globalVobTreeNode && n->globalVobTreeNode->parent == &world->globalVobTree; }))
      taken += player->DoTakeVob(item) != 0;
    if (auto* node = player->inventory2.inventory.next; node && node->data)
      if (oCItem* item = player->RemoveFromInv(node->data, 1)) dropped += player->DoDropVob(item) != 0;
    if (auto* box = closest<oCMobContainer>(world->voblist, here, [](oCMobContainer* c) { return c->containList.next != nullptr; }))
      if (oCItem* item = box->Remove(box->containList.next->data, 1)) player->PutInInv(item), ++moved;
    if (zCWaypoint* point = world->wayNet->GetNearestWaypoint(here + zVEC3(300.0f * i, 0, 200.0f)))
      if (oCNpc* wolf = ogame->GetSpawnManager()->SpawnNpc(parser->GetIndex("WOLF"), point->name, 0)) wolves += wolf->globalVobTreeNode != nullptr;
  }
  if (die) player->SetAttribute(0, 0), player->DoDie(nullptr);
  return text("OK killed=%u taken=%u dropped=%u moved=%u wolves=%u dead=%d", killed, taken, dropped, moved, wolves, player->IsDead());
}

// The hero lies on the ground with one hit point, as after a lost fight with a human.
std::string knockOut() {
  oCNpc* by = closest<oCNpc>(ogame->GetGameWorld()->voblist, player->GetPositionWorld(), [](oCNpc* n) { return n != player && !n->IsDead() && n->IsHuman(); });
  if (!by) return "ERR nobody is there";
  if (player->IsDead()) return "ERR the hero is dead";
  player->SetAttribute(0, 1);
  player->DropUnconscious(0, by);
  return player->IsUnconscious() ? "OK" : "ERR the hero still stands";
}

// One hit point less for some who sleep with a thing in the hand that is in no bag, so a load has to read them again: only the first reading of a
// savegame gives such a thing its model.
std::string clubs() {
  int touched = 0;
  for (auto* n = ogame->GetGameWorld()->voblist_npcs->next; n && touched < 20; n = n->next) {
    oCNpc* npc = n->data;
    if (npc->homeWorld || npc->attribute[0] < 2) continue;
    for (int i = 0; i < npc->invSlot.GetNum(); ++i) {
      auto* item = zDYNAMIC_CAST<oCItem>(npc->invSlot[i]->vob);
      if (!item || !npc->invSlot[i]->inInventory || !item->visual || !item->HasFlag(ITM_FLAG_ACTIVE)) continue;
      auto* bag = npc->inventory2.inventory.next;
      while (bag && bag->data != item) bag = bag->next;
      if (bag) continue;
      --npc->attribute[0], ++touched;
      break;
    }
  }
  return text("OK touched=%d", touched);
}

// A monster that burns as long as it lives, right next to a hero whom it cannot kill.
std::string flames() {
  const int index = parser->GetIndex("SHADOWBEAST_ADDON_FIRE");
  if (index < 0) return "ERR the game has no such monster";
  player->variousFlags |= 2;  // NPC_FLAG_IMMORTAL
  zCWaypoint* point = ogame->GetGameWorld()->wayNet->GetNearestWaypoint(player->GetPositionWorld() + zVEC3(800, 0, 0));
  oCNpc* beast = ogame->GetSpawnManager()->SpawnNpc(index, point->name, 0);
  if (beast && !beast->effectList.GetNum()) {  // far away it sleeps, and the fire begins when it wakes up
    zVEC3 at = player->GetPositionWorld() + zVEC3(300, 0, 0);
    beast->Enable(at);
  }
  if (!beast || !beast->effectList.GetNum()) return "ERR it does not burn";
  return "OK";
}

// It lives on far away from the hero until "doze" lets the game put it to sleep again. That puts its fire out, and nothing else about it is new.
std::string wake() {
  const int index = parser->GetIndex("SHADOWBEAST_ADDON_FIRE");
  for (auto* n = ogame->GetGameWorld()->voblist_npcs->next; n; n = n->next) {
    if (n->data->GetInstance() != index || n->data->homeWorld) continue;
    zVEC3 at = n->data->GetPositionWorld();
    oCSpawnManager::SetRemoveRange(1e6f);
    n->data->Enable(at);
    return text("OK lit=%d", n->data->effectList.GetNum());
  }
  return "ERR nobody who burns is asleep";
}

// Fires with a history: lit and put out against their hours, and in use. SQ417 is a quest of Archolos that gives four lamps a routine.
std::string lamps(bool burn, bool use) {
  int lit = 0, used = 0, pulled = 0, i = 0, k = 0;
  if (zCPar_Symbol* symbol = parser->GetSymbol("SQ417_PATROLTIME")) symbol->single_intdata = 5;
  for (auto* n = ogame->GetGameWorld()->voblist->next; n; n = n->next) {
    auto* mob = zDYNAMIC_CAST<oCMobInter>(n->data);
    auto* fire = zDYNAMIC_CAST<oCMobFire>(n->data);
    if (!mob || !mob->globalVobTreeNode) continue;
    if (!fire) {
      if (use && !mob->npcsCurrent && ++k % 100 == 0) mob->state = mob->state_target = 1, ++pulled;
      continue;
    }
    if (++i % 10 == 1 || !std::strncmp(fire->GetObjectName().ToChar(), "SQ417_LAMP", 10)) {
      if (burn) fire->OnTrigger(fire, fire), lit += fire->state;
    } else if (use && i % 10 == 3) fire->Direction = oCMobInter::MOBINTER_DIRECTION_UP, fire->npcStateAni = 5, ++used;
    else if (use && i % 10 == 7) fire->npcsCurrent = 1, ++used;
  }
  return text("OK lit=%d used=%d pulled=%d", lit, used, pulled);
}
}
