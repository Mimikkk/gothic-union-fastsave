// The lists of the world must hold every object once, and none that is gone.
#include "lab.hpp"
#include <unordered_map>
#include <unordered_set>

namespace lab {
namespace {
bool alive(Word vob, Word world, Word wanted) {  // a freed object keeps no valid class chain, home world or reference count for long
  const auto at = [](Word p, unsigned offset) { return *reinterpret_cast<Word*>(p + offset); };
  __try {
    if (at(vob, 0) < 0x82E000 || at(vob, 0) > 0x8A0000 || int(at(vob, 4)) <= 0 || (at(vob, 0xB8) && at(vob, 0xB8) != world)) return false;
    for (Word type = reinterpret_cast<Word(__fastcall*)(Word)>(at(at(vob, 0), 0))(vob); type; type = at(type, 0x3C))
      if (type == wanted) return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {}
  return false;
}
}

// Things that only stand there have one reference, and one more for every character that perceives them. What is above that comes from a
// list that was thrown away without giving them back.
void uncounted(Gothic_II_Addon::zCTree<Gothic_II_Addon::zCVob>* node, const std::unordered_map<void*, int>& listed, unsigned& n) {
  for (auto* child = node->firstChild; child; child = child->next) {
    if (child->data->_GetClassDef() == Gothic_II_Addon::zCVob::classDef && child->data->refCtr > 1) {
      const auto found = listed.find(child->data);
      n += child->data->refCtr > 1 + (found == listed.end() ? 0 : found->second);
    }
    uncounted(child, listed, n);
  }
}

// Characters that live outside the world, because something still refers to them. A character of the world may have them on its list.
std::string strays() {
  using namespace Gothic_II_Addon;
  std::unordered_set<zCVob*> here, listed;
  std::unordered_map<void*, int> perceived;
  for (auto* n = ogame->GetGameWorld()->voblist_npcs->next; n; n = n->next) here.insert(n->data);
  std::string by;
  for (zCVob* vob : here) {
    auto& list = static_cast<oCNpc*>(vob)->vobList;
    bool has = false;
    for (int i = 0; i < list.GetNum(); ++i) ++perceived[list[i]];
    for (int i = 0; i < list.GetNum(); ++i)
      if (list[i] && list[i]->_GetClassDef() == player->_GetClassDef() && !here.count(list[i])) listed.insert(list[i]), has = true;
    if (has && by.size() < 200) by += (by.empty() ? "" : ",") + std::string(vob->GetObjectName().ToChar());
  }
  unsigned lost = 0;
  probing = true;
  uncounted(&ogame->GetGameWorld()->globalVobTree, perceived, lost);
  probing = false;
  return text("strays=%d lost=%u listed=%u by=%s", player->_GetClassDef()->numLivingObjects - int(here.size()), lost, unsigned(listed.size()),
              by.empty() ? "nobody" : by.c_str());
}

std::string checkLists() {
  const Word world = Word(Gothic_II_Addon::ogame->GetGameWorld());
  const Word classes[] = { 0x00AB3510, 0x00AB1E20, 0x00AB1168 };  // oCVob, oCNpc, oCItem
  unsigned count[3]{}, gone = 0, twice = 0;
  for (int i = 0; i < 3; ++i) {
    Word before = 0;
    for (Word node = at(at<void*>(reinterpret_cast<void*>(world), 0x6280 + 4 * i), 8); node; node = at(reinterpret_cast<void*>(node), 8)) {
      const Word vob = at(reinterpret_cast<void*>(node), 4);
      ++count[i];
      gone += !alive(vob, world, classes[i]);
      twice += vob == before;
      before = vob;
    }
  }
  return text("OK vobs=%u npcs=%u items=%u gone=%u twice=%u oldheroes=%d", count[0], count[1], count[2], gone, twice, oldHeroes());
}
}
