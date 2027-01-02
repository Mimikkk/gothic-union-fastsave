// Boxes around the ways of characters: the end of a load makes them again for everybody. The engine walks every routine of the
// world for each character and every box for each new one. One walk over each gives the same three lists.
#include "common.hpp"
#include <algorithm>
#include <cfloat>
#include <iterator>
#include <unordered_map>
#include <vector>

using namespace Gothic_II_Addon;

namespace quickload {
namespace {
using Box = oCRtnManager::TRtn_WayBox;
struct Node {
  void* compare;
  Box* box;
  Node* next;
};  // zCListSort; the head has no box
using Init = void(__fastcall*)(oCRtnManager*);
Init engine;
constexpr Word Site = 0x006C0D1C;  // the jump at the end of oCGame::NpcInit
constexpr Word Lists[3] = { 0x2C, 0x38, 0x44 };

float start(const Box* box, int axis) { return (&box->bbox.mins.n[0])[axis]; }

// Same box as oCRtnManager::CreateWayBoxes, in the order oCRtnManager::InitWayBoxes makes them.
std::vector<Box> wanted(oCRtnManager* manager) {
  std::vector<Box> out;
  std::unordered_map<oCNpc*, int> owner;
  for (auto* n = ogame->GetGameWorld()->voblist_npcs->GetNextInList(); n; n = n->GetNextInList()) {
    oCNpc* npc = n->GetData();
    if ((npc->IsDead() && virt<int>(npc, 0x100)) || !npc->state.hasRoutine) continue;
    owner[npc] = int(out.size());
    Box box;
    for (int i = 0; i < 3; ++i) box.bbox.mins.n[i] = FLT_MAX, box.bbox.maxs.n[i] = -FLT_MAX;
    box.npc = npc;
    box.found = 0;
    out.push_back(box);
  }
  zCWayNet* net = manager->world->wayNet;
  for (auto* i = manager->rtnList.next; i; i = i->next) {
    oCRtnEntry* entry = i->data;
    const auto found = owner.find(entry->npc);
    if (found == owner.end() || entry->hour1 < 0 || entry->hour1 > 24) continue;
    zCWaypoint* point = reinterpret_cast<zCWaypoint*(__fastcall*)(void*, const zSTRING&)>(0x007B0330)(net, entry->wpname);
    if (!point) continue;
    const float* at = point->pos.n;
    zTBBox3D& box = out[found->second].bbox;
    for (int k = 0; k < 3; ++k) {
      if (at[k] < box.mins.n[k]) box.mins.n[k] = at[k];
      if (at[k] > box.maxs.n[k]) box.maxs.n[k] = at[k];
    }
  }
  return out;
}

// A new box goes before the first one that does not start earlier, so among equals the last one comes first.
std::vector<Box*> sorted(std::vector<Box>& fresh, int axis) {
  std::vector<Box*> out;
  for (auto box = fresh.rbegin(); box != fresh.rend(); ++box) out.push_back(&*box);
  std::stable_sort(out.begin(), out.end(), [&](Box* a, Box* b) { return start(a, axis) < start(b, axis); });
  return out;
}
std::vector<Box> merged(Node* head, std::vector<Box>& fresh, int axis) {
  std::vector<Box> out;
  Node* old = head->next;
  for (Box* box : sorted(fresh, axis)) {
    for (; old && start(old->box, axis) < start(box, axis); old = old->next) out.push_back(*old->box);
    out.push_back(*box);
  }
  for (; old; old = old->next) out.push_back(*old->box);
  return out;
}
bool ordered(Node* head, int axis) {
  for (Node* n = head->next; n && n->next; n = n->next)
    if (!(start(n->box, axis) <= start(n->next->box, axis))) return false;
  return true;
}

void compare(oCRtnManager* manager, std::vector<Box>& fresh) {
  std::vector<Box> expected[3];
  for (int k = 0; k < 3; ++k) expected[k] = merged(&at<Node>(manager, Lists[k]), fresh, k);
  engine(manager);
  unsigned wrong = 0;
  for (int k = 0; k < 3; ++k) {
    size_t i = 0;
    for (Node* n = at<Node>(manager, Lists[k]).next; n; n = n->next, ++i)
      if ((i >= expected[k].size() || std::memcmp(n->box, &expected[k][i], 0x1C)) && wrong++ < 3)
        log("WRONG way box %u of list %d: %s", unsigned(i), k, n->box->npc->GetObjectName().ToChar());
    if (i != expected[k].size() && wrong++ < 3) log("WRONG list %d has %u way boxes instead of %u", k, unsigned(i), unsigned(expected[k].size()));
  }
  log("  way boxes compared: %u in each list, %u new, %u wrong", unsigned(expected[0].size()), unsigned(fresh.size()), wrong);
}

void __fastcall initWayBoxes(oCRtnManager* manager) {
  if (!fast() || !manager->world || !manager->world->wayNet || skipped & 2) return engine(manager);
  const double began = now();
  for (int k = 0; k < 3; ++k)
    if (!ordered(&at<Node>(manager, Lists[k]), k)) return engine(manager);
  auto fresh = wanted(manager);
  if (checks()) return compare(manager, fresh);
  std::unordered_map<Box*, Box*> made;
  for (Box& box : fresh) *(made[&box] = static_cast<Box*>(reinterpret_cast<void*(__cdecl*)(Word)>(0x00565F50)(sizeof(Box)))) = box;
  for (int k = 0; k < 3; ++k) {
    Node* before = &at<Node>(manager, Lists[k]);
    for (Box* box : sorted(fresh, k)) {
      while (before->next && start(before->next->box, k) < start(box, k)) before = before->next;
      auto* node = reinterpret_cast<Node*(__thiscall*)(void*)>(0x005664E0)(reinterpret_cast<void*>(0x008D83B4));  // zCMemPoolBase::Alloc
      node->box = made[box];
      node->next = before->next;
      before = before->next = node;
    }
  }
  log("  way boxes: %u in %.1f ms", unsigned(fresh.size()), now() - began);
}

bool hook() {
  static_assert(sizeof(Box) == 0x20 && sizeof(Node) == 12, "layout of oCRtnManager");
  const unsigned char tail[] = { 0xE9, 0x0F, 0x58, 0x0B, 0x00 };  // to oCRtnManager::InitWayBoxes
  if (!same(Site, tail, 5)) return false;
  engine = reinterpret_cast<Init>(0x00776530);
  const int distance = int(reinterpret_cast<Word>(&initWayBoxes) - Site - 5);
  write(Site + 1, &distance, 4);
  return true;
}
}

const Part ways{ "ways", hook };
}
