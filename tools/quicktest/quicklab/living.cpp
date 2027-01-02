// The hero of every game that a load has ended. Nobody can meet him any more, so he may not stay in memory.
#include "lab.hpp"
#include <algorithm>
#include <vector>

using namespace Gothic_II_Addon;

namespace lab {
namespace {
std::vector<oCNpc*> heroes;  // not counted, so each of them may be gone
Word functions;
int instance;
bool lives(oCNpc* hero) {
  bool found = false;
  probing = true;
  __try {
    found = at(hero, 0) == functions && hero->refCtr > 0 && hero->instanz == instance;
  } __except (EXCEPTION_EXECUTE_HANDLER) {}
  probing = false;
  return found;
}
}

void rememberHero() {
  if (!player) return;
  functions = at(player, 0), instance = player->instanz;
  if (std::find(heroes.begin(), heroes.end(), player) == heroes.end()) heroes.push_back(player);
}
int oldHeroes() {
  return int(std::count_if(heroes.begin(), heroes.end(), [](oCNpc* hero) { return hero != player && lives(hero); }));
}

// The worst case: a new hour begins while the hero is OTHER for the scripts. Then the state of everybody who sleeps holds him, 0x76DB98.
std::string nameHero() {
  const int other = *reinterpret_cast<int*>(0x008BA670);
  void* const before = reinterpret_cast<void*>(parser->GetSymbol(other)->offset);
  int named = 0;
  for (auto* n = ogame->GetGameWorld()->voblist_npcs->next; n; n = n->next)
    if (!n->data->homeWorld && n->data != player)
      call<void, int, void*>(0x0076DAF0, &n->data->state, other, player), ++named;  // oCNpc_States::SetParserInstanceNpc
  parser->SetInstance(other, before);
  return text("OK named=%d", named);
}
}
