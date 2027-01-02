// Puts the hero, and people around, into situations that a load has to survive.
#include "lab.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace Gothic_II_Addon;

namespace lab {
namespace {
void send(zCVob* to, zCEventMessage* message) { to->GetEM(0)->OnMessage(message, to); }  // the list releases it: zCEventManager::Delete 0x787270
oCItem* give(const char* name) {
  const int index = parser->GetIndex(zSTRING(name));
  return index < 0 ? nullptr : player->PutInInv(index, 1);
}
std::string arm(int kind) {  // 1 sword, 2 rune, 3 bow
  oCItem* item = kind == 1 ? player->GetEquippedMeleeWeapon() : kind == 3 ? player->GetEquippedRangedWeapon() : nullptr;
  if (!item) {
    const char* names[][3] = { { "ITMW_1H_MIL_SWORD", "ITMW_1H_BAU_AXE", "ITMW_1H_VLK_DAGGER" },
                               { "ITRU_FIREBOLT", "ITRU_ICEBOLT", "ITRU_LIGHT" },
                               { "ITRW_BOW_L_01", "ITRW_SLD_BOW", "ITRW_BOW_L_02" } };
    for (const char* name : names[kind - 1])
      if ((item = give(name))) break;
    if (kind == 2)
      player->ChangeAttribute(NPC_ATR_MANAMAX, 200), player->ChangeAttribute(NPC_ATR_MANA, 200), player->SetTalentSkill(oCNpcTalent::NPC_TAL_MAGE, 6);
    else player->ChangeAttribute(NPC_ATR_STRENGTH, 200), player->ChangeAttribute(NPC_ATR_DEXTERITY, 200);
    if (item && !item->HasFlag(1 << 30)) player->EquipItem(item);
  }
  const int modes[] = { NPC_WEAPON_1HS, NPC_WEAPON_MAG, NPC_WEAPON_BOW };
  send(player, new oCMsgWeapon(oCMsgWeapon::EV_DRAWWEAPON, modes[kind - 1], 0));
  return text("OK item=%s mode=%d", item ? item->GetInstanceName().ToChar() : "-", player->GetWeaponMode());
}

std::string cast() {
  auto* world = ogame->GetGameWorld();
  zCVob* victim = closest<oCNpc>(world->voblist, player->GetPositionWorld(), [](oCNpc* n) { return n != player && !n->IsDead(); });
  player->SetFocusVob(victim);
  send(player, new oCMsgMagic(oCMsgMagic::EV_READY));
  send(player, new oCMsgMagic(oCMsgMagic::EV_CASTSPELL));
  return text("OK mode=%d spell=%d", player->GetWeaponMode(), player->GetActiveSpellNr());
}

// Into the closest deep water, from the sky down.
std::string swim() {
  auto* world = ogame->GetGameWorld();
  const zVEC3 from = player->GetPositionWorld();
  for (float r = 500; r < 40000; r += 500)
    for (int i = 0; i < 24; ++i) {
      const zVEC3 top(from[0] + r * std::cos(i * 0.2618f), from[1] + 6000, from[2] + r * std::sin(i * 0.2618f));
      const int flags = zTRACERAY_VOB_IGNORE | zTRACERAY_STAT_POLY;
      if (!world->TraceRayNearestHit(top, zVEC3(0, -20000, 0), static_cast<zCVob*>(nullptr), flags | zTRACERAY_POLY_TEST_WATER)) continue;
      auto hit = world->traceRayReport;
      if (!hit.foundPoly || hit.foundPoly->material->matGroup != zMAT_GROUP_WATER) continue;
      const float surface = hit.foundIntersection[1];
      if (!world->TraceRayNearestHit(zVEC3(top[0], surface - 1, top[2]), zVEC3(0, -5000, 0), static_cast<zCVob*>(nullptr), flags)) continue;
      const float depth = surface - world->traceRayReport.foundIntersection[1];
      if (depth < 400 || depth > 3000) continue;
      player->SetCollDet(0);
      player->SetPositionWorld(zVEC3(top[0], surface - 60, top[2]));
      player->SetCollDet(1);
      return text("OK water %.0f away, depth %.0f", r, depth);
    }
  return "ERR no deep water within 400 m";
}

// The nearest people go and use a chest, a bed or a bench.
std::string useMobs(int count) {
  auto* world = ogame->GetGameWorld();
  std::string done;
  for (int i = 0; i < count; ++i) {
    const char* kinds[] = { "CHESTSMALL", "BENCH", "CHESTBIG", "BEDHIGH", "THRONE", "STOVE" };
    static oCNpc* last[16];
    oCNpc* npc = closest<oCNpc>(world->voblist, player->GetPositionWorld(), [&](oCNpc* n) {
      if (n == player || n->IsDead() || !n->IsHuman()) return false;
      for (int k = 0; k < i; ++k)
        if (last[k] == n) return false;
      return true;
    });
    if (!npc) break;
    last[i] = npc;
    oCMobInter* mob = nullptr;
    for (int k = 0; k < 6 && !mob; ++k)
      mob = closest<oCMobInter>(world->voblist, npc->GetPositionWorld(), [&](oCMobInter* m) {
        return !std::strncmp(m->GetScemeName().ToChar(), kinds[(i + k) % 6], 5) && (m->GetPositionWorld() - npc->GetPositionWorld()).LengthApprox() < 3000 &&
               !m->npcsCurrent;
      });
    if (!mob) continue;
    npc->SetPositionWorld(mob->GetPositionWorld() + mob->GetAtVectorWorld() * 100.0f);
    npc->ClearEM();
    send(npc, new oCMsgManipulate(oCMsgManipulate::EV_USEMOB, mob->GetScemeName(), 1));
    done += std::string(" ") + mob->GetScemeName().ToChar();
  }
  return text("OK using%s", done.substr(0, 120).c_str());
}

// Stands in front of the Nth nearest person and talks to them.
std::string talk(int skip) {
  static std::vector<oCNpc*> met;
  if (!skip) met.clear();
  oCNpc* npc = closest<oCNpc>(ogame->GetGameWorld()->voblist, player->GetPositionWorld(),
                              [](oCNpc* n) { return n != player && n->IsHuman() && !n->IsDead() && std::find(met.begin(), met.end(), n) == met.end(); });
  if (!npc) return "ERR nobody is near";
  met.push_back(npc);
  player->SetPositionWorld(npc->GetPositionWorld() + npc->GetAtVectorWorld() * 150.0f);
  player->SetFocusVob(npc);
  npc->AssessTalk_S(player);
  return text("OK who=%s", npc->GetObjectName().ToChar());
}
// What the right mouse button does in a talk; talks do not read the keyboard. Leaves the trade window as well.
std::string skipLine() {
  auto& talks = oCInformationManager::GetInformationManager();
  if (!talks.IsDone && talks.Mode == oCInformationManager::INFO_MGR_MODE_TRADE && talks.IsWaitingForSelection)
    talks.DlgTrade->OnExit();  // else it still has the bag of the hero before
  else gameMan->HandleEvent(0x20D);
  return "OK";
}
// What AI_StopProcessInfos does in a script.
std::string leave() {
  auto& talks = oCInformationManager::GetInformationManager();
  // A load leaves whoever talked before in there, also when they are gone.
  const auto gone = [](oCNpc* npc) {
    for (auto* n = ogame->GetGameWorld()->voblist_npcs->next; n; n = n->next)
      if (n->data == npc) return false;
    return true;
  };
  if (gone(talks.Npc)) talks.Npc = nullptr;
  if (gone(talks.Player)) talks.Player = nullptr;
  oCNpc* npc = talks.Npc ? talks.Npc : player->talkOther;
  if (!npc) {
    if (!talks.IsDone) talks.Exit(), talks.IsDone = 1;
    return "OK nobody talks";
  }
  npc->ClearEM(), player->ClearEM();
  talks.Exit();
  npc->state.EndCurrentState();                  // or it begins again with whatever is important
  npc->talkOther = player->talkOther = nullptr;  // as long as they have each other the menu has no saving
  talks.IsDone = 1;
  return "OK";
}
// The Nth answer, the last one for a number that is too high.
std::string answer(int number) {
  auto& talks = oCInformationManager::GetInformationManager();
  void* list = talks.DlgChoice;
  if (talks.IsDone || !talks.IsWaitingForSelection || !list) return "ERR nothing to choose";
  const int last = at<int>(list, 0x104);
  number = (std::min)(number, last);
  for (; at<int>(list, 0x100) + 1 < number; ++at<int>(list, 0x100)) {}
  void* input = static_cast<char*>(list) + 0xEC;  // zCInputCallback, HandleEvent comes first
  (*reinterpret_cast<int(__thiscall***)(void*, int)>(input))[0](input, 0x1C);
  return text("OK chosen=%d of=%d", number, last);
}
}

std::string scene(const std::string& name, int n) {
  if (name == "arm" && n > 0 && n < 4) return arm(n);
  if (name == "usemob") return useMobs((std::min)(n, 16));
  if (name == "cast") return cast();
  if (name == "swim") return swim();
  if (name == "talk") return talk(n);
  if (name == "skip") return skipLine();
  if (name == "answer") return answer(n);
  if (name == "leave") return leave();
  return "ERR unknown order " + name;
}
}
