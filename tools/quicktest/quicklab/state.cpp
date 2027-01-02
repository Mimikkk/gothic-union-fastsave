// The whole state of the game as text, one object in a line: section, name, field=value... Zero and empty fields are left out.
// No addresses: a pointer is written as the name of what it points to. Needs nothing but the engine, so it works in every Gothic II.
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <psapi.h>
#include <ZenGin/zGothicAPI.h>
#include "state.hpp"

using namespace Gothic_II_Addon;

namespace {
using Word = unsigned;
struct None {};
template <class T> struct Fields {
  static constexpr bool known = false;
};
#define X(type, parent)                                 \
  template <> struct Fields<type> {                     \
    static constexpr bool known = true;                 \
    using Base = parent;                                \
    template <class D> static void all(D& d, type* p) { \
      (void)d;                                          \
      (void)p;
#define F(field) d.put(#field, p->field);
#define E \
  }       \
  }       \
  ;
#include "fields.inc"
#undef X
#undef F
#undef E
// Objects that belong to exactly one other: written inside it instead of by name.
template <class T> constexpr bool Owned = std::is_same_v<T, oCNpcTalent> || std::is_same_v<T, oCSpell> || std::is_same_v<T, oCMag_Book> ||
                                          std::is_same_v<T, zCRoute> || std::is_same_v<T, zCModelAniActive> || std::is_same_v<T, zCRigidBody> ||
                                          std::is_same_v<T, TNpcSlot> || std::is_same_v<T, oCNpc::oCNpcTimedOverlay> ||
                                          std::is_same_v<T, oCMission::TMisStatus>;

const char* where = "";  // for a crash in the middle
const std::string* doing;

std::string clean(const zSTRING& s) {
  const auto* raw = reinterpret_cast<const Word*>(&s);
  const char* p = reinterpret_cast<const char*>(raw[2]);
  if (raw[3] > 1 << 20) return "garbage";
  std::string out(p ? p : "", p ? raw[3] : 0);
  for (char& c : out)
    if (c == '\t' || c == '\n' || c == '\r') c = '~';
  return out;
}
std::string className(zCObject* o) { return clean(o->_GetClassDef()->className); }
template <class T> std::string look(T* visual) {
  if (!visual) return "";
  zSTRING name = visual->GetVisualName();
  return clean(name);
}
// The engine has no list of items or of all characters, but each one begins with the address of its functions. Another thread may give the
// memory back meanwhile.
size_t peopleAndItemsIn(const MEMORY_BASIC_INFORMATION& m, zCVob** found, size_t most) {
  constexpr Word Item = 0x0083C804, Character = 0x0083D724;
  size_t n = 0;
  auto* p = static_cast<Word*>(m.BaseAddress);
  __try {
    for (auto* end = p + (m.RegionSize - sizeof(oCItem)) / sizeof(Word); p <= end && n < most; ++p)
      if ((*p == Item || *p == Character) && reinterpret_cast<zCVob*>(p)->refCtr > 0) found[n++] = reinterpret_cast<zCVob*>(p);
  } __except (EXCEPTION_EXECUTE_HANDLER) {}
  return n;
}

std::string symbol(int index) {
  zCPar_Symbol* s = index > 0 && index < parser->symtab.table.GetNum() ? parser->symtab.table[index] : nullptr;
  return s ? clean(s->name) : std::to_string(index);
}
bool derived(zCObject* o, zCClassDef* wanted) {
  for (zCClassDef* c = o->_GetClassDef(); c; c = c->baseClassDef)
    if (c == wanted) return true;
  return false;
}

class Dump {
public:
  FILE* out = nullptr;
  std::unordered_map<const void*, std::string> ids;
  std::set<std::string> skipped;
  std::string row, prefix;

  // ---- One value. False: nothing worth writing.
  template <class N> bool number(N v) {
    if (v == N(0)) return false;
    char text[40];
    const auto end = std::to_chars(text, text + sizeof(text), v).ptr;
    row.append(text, end);
    return true;
  }
  bool floats(const float* v, int n) {
    if (std::all_of(v, v + n, [](float f) { return f == 0; })) return false;
    for (int i = 0; i < n; ++i) {
      if (i) row += ',';
      if (!number(v[i])) row += '0';
    }
    return true;
  }
  template <class T> bool value(T* p) {
    if (!p) return false;
    if (Word(p) >= 0xFFFF0000) {
      row += "none";
      return true;
    }  // zCModelAniActive::nextAniOverride
    if (const auto found = ids.find(p); found != ids.end()) row += '@' + found->second;
    else if constexpr (std::is_same_v<std::remove_cv_t<T>, zSTRING>) {
      if (clean(*p).empty()) return false;
      row += clean(*p);
    } else if constexpr (std::is_same_v<std::remove_cv_t<T>, zCModelAni>) row += clean(p->aniName);
    else if constexpr (std::is_same_v<std::remove_cv_t<T>, zCPolygon>) {
      zCMesh* mesh = ogame->GetGameWorld()->bspTree.mesh;
      const Word away = mesh && mesh->polyArray ? Word(p) - Word(mesh->polyArray) : ~0u;
      row += mesh && away < Word(mesh->numPoly) * 0x40 ? '#' + std::to_string(away / 4) : "set";
    } else row += "set";
    return true;
  }
  bool value(const zSTRING& s) {
    const std::string text = clean(s);
    row += text;
    return !text.empty();
  }
  bool value(const zVEC2& v) { return floats(&v.n[0], 2); }
  bool value(const zVEC3& v) { return floats(&v.n[0], 3); }
  bool value(const zVEC4& v) { return floats(&v.n[0], 4); }
  bool value(const zMAT4& m) { return floats(reinterpret_cast<const float*>(&m), 16); }
  bool value(const zMAT3& m) { return floats(reinterpret_cast<const float*>(&m), 9); }
  bool value(const zTBBox3D& b) { return floats(reinterpret_cast<const float*>(&b), 6); }
  bool value(const zTBSphere3D& s) { return s.radius < 1e30f && floats(reinterpret_cast<const float*>(&s), 4); }  // else it was never worked out
  bool value(const zCQuat& q) { return floats(reinterpret_cast<const float*>(&q), 4); }
  bool value(const zCOLOR& c) {
    char text[12];
    std::snprintf(text, sizeof(text), "%08X", reinterpret_cast<const Word&>(c));
    row += text;
    return reinterpret_cast<const Word&>(c) != 0;
  }

  void begin(const char* name) {
    row += '\t';
    row += prefix;
    row += name;
    row += '=';
  }
  template <class V> void plain(const char* name, const V& v) {
    const size_t before = row.size();
    begin(name);
    if (!value(v)) row.resize(before);
  }
  void text(const char* name, const std::string& v) {
    if (v.empty()) return;
    begin(name);
    row += v;
  }

  // ---- One field of any type
  template <class T> void put(const char* name, T v, std::enable_if_t<std::is_arithmetic_v<T> || std::is_enum_v<T>>* = nullptr) {
    const size_t before = row.size();
    begin(name);
    bool written;
    if constexpr (std::is_floating_point_v<T>) written = number(v);
    else written = number(int(v));
    if (!written) row.resize(before);
  }
  template <class T> void put(const char* name, T& v, std::enable_if_t<std::is_class_v<T> || std::is_union_v<T>>* = nullptr) {
    if constexpr (Fields<T>::known) nested(std::string(name) + ".", &v);
    else structure(name, v);
  }
  template <class T> void put(const char* name, T*& p) {
    if constexpr (Owned<T>) {
      if (p) nested(std::string(name) + ".", p);
    } else if constexpr (std::is_void_v<T> || std::is_function_v<T>) {
      if (p) text(name, ids.count(reinterpret_cast<const void*>(p)) ? "@" + ids[reinterpret_cast<const void*>(p)] : "set");
    } else if constexpr (std::is_base_of_v<zCVisual, T>) {
      if (p) text(name, className(p) + ":" + look(p));
    } else plain(name, p);
  }
  template <class T, size_t N> void put(const char* name, T (&v)[N]) {
    for (size_t i = 0; i < N; ++i) put((std::string(name) + "[" + std::to_string(i) + "]").c_str(), v[i]);
  }
  template <class T> void put(const char* name, zCArray<T>& v) {
    many(name, v.GetNum(), [&](int i) -> T& { return v[i]; });
  }
  template <class T> void put(const char* name, zCArraySort<T>& v) {
    many(name, v.GetNum(), [&](int i) -> T& { return v[i]; });
  }
  template <class T> void put(const char* name, zCList<T>& v) { chain(name, v.next); }
  template <class T> void put(const char* name, zCListSort<T>& v) { chain(name, v.next); }

  template <class T> void structure(const char* name, T& v) {
    if constexpr (std::is_same_v<T, zSTRING> || std::is_same_v<T, zVEC2> || std::is_same_v<T, zVEC3> || std::is_same_v<T, zVEC4> || std::is_same_v<T, zMAT4> ||
                  std::is_same_v<T, zMAT3> || std::is_same_v<T, zTBBox3D> || std::is_same_v<T, zTBSphere3D> || std::is_same_v<T, zCQuat> ||
                  std::is_same_v<T, zCOLOR>)
      plain(name, v);
    else skipped.insert(prefix + name);
  }
  template <class L> void chain(const char* name, L* first) {
    std::vector<L*> nodes;
    for (; first && nodes.size() < 1000000; first = first->next) nodes.push_back(first);
    many(name, int(nodes.size()), [&](int i) -> auto*& { return nodes[i]->data; });
  }
  // Short lists in full, for long ones the number and a hash.
  template <class Get> void many(const char* name, int n, Get get) {
    using T = std::remove_reference_t<decltype(get(0))>;
    using P = std::remove_pointer_t<T>;
    if (n <= 0) return;
    if constexpr (Owned<P> || Fields<T>::known) {
      text(name, std::to_string(n));
      for (int i = 0; i < n && i < 64; ++i) {
        const std::string in = std::string(name) + "[" + std::to_string(i) + "].";
        if constexpr (std::is_pointer_v<T>) {
          if (get(i)) nested(in, get(i));
        } else nested(in, &get(i));
      }
    } else if constexpr (std::is_arithmetic_v<T> || std::is_pointer_v<T> || std::is_same_v<T, zSTRING> || std::is_same_v<T, zVEC3> ||
                         std::is_same_v<T, zCOLOR>) {
      const std::string before = std::move(row);
      row.clear();
      std::vector<std::string> all;
      for (int i = 0; i < n; ++i) {
        bool written;
        if constexpr (std::is_arithmetic_v<T>) written = number(get(i));
        else if constexpr (std::is_function_v<P> || std::is_void_v<P>) written = get(i) != nullptr;
        else written = value(get(i));
        all.push_back(written ? row : "0");
        row.clear();
      }
      // The engine turns the order of these round with every load. A route, which has a list of ways too, keeps its own.
      if (!std::strcmp(name, "touchVobList") || !std::strcmp(name, "containList") || !std::strcmp(name, "wayList") && prefix.empty())
        std::sort(all.begin(), all.end());
      row = before;
      begin(name);
      row += std::to_string(n) + ":";
      if (n > 64) row += std::to_string(std::hash<std::string>()(joined(all)));
      else row += joined(all);
    } else {
      text(name, std::to_string(n));
      skipped.insert(prefix + name + "[]");
    }
  }
  static std::string joined(const std::vector<std::string>& all) {
    std::string out;
    for (auto& s : all) out += (out.empty() ? "" : ";") + s;
    return out;
  }

  template <class T> void nested(const std::string& name, T* p) {
    const std::string before = prefix;
    prefix += name;
    fields(p);
    prefix = before;
  }
  template <class T> void fields(T* p) {
    if constexpr (Fields<T>::known) {
      if constexpr (Fields<typename Fields<T>::Base>::known) fields(static_cast<typename Fields<T>::Base*>(p));
      Fields<T>::all(*this, p);
    }
  }

  void open(const char* section, const std::string& id) {
    row = section;
    row += '\t';
    row += id;
    where = section;
  }
  void close() {
    row += '\n';
    std::fwrite(row.data(), 1, row.size(), out);
  }
  void line(const char* section, const std::string& id, const std::string& rest) {
    open(section, id);
    row += '\t' + rest;
    close();
  }
  template <class T> void whole(const char* section, const std::string& id, T* p) {
    open(section, id);
    if (p) fields(p);
    close();
  }
  void object(const std::string& name, zCObject* o);  // by its real class
};

using Writer = void (*)(Dump&, zCObject*);
std::unordered_map<zCClassDef*, Writer>& writers() {
  static auto& all = *new std::unordered_map<zCClassDef*, Writer>;
  if (!all.empty()) return all;
  std::unordered_map<std::string, Writer> byName;
#define C(type) byName[#type] = [](Dump& d, zCObject* o) { d.fields(static_cast<type*>(o)); };
#include "classes.inc"
#undef C
  for (int i = 0; i < zCClassDef::classDefList->GetNum(); ++i) {
    zCClassDef* type = (*zCClassDef::classDefList)[i];
    for (zCClassDef* c = type; c; c = c->baseClassDef)
      if (const auto found = byName.find(clean(c->className)); found != byName.end()) {
        all[type] = found->second;
        break;
      }
  }
  return all;
}
void Dump::object(const std::string& name, zCObject* o) {
  const std::string before = prefix;
  prefix += name;
  text("class", className(o));
  if (const auto found = writers().find(o->_GetClassDef()); found != writers().end()) found->second(*this, o);
  prefix = before;
}

struct Thing {
  zCVob* vob;
  zCVob* parent;
  const char* state;
};

void walk(zCTree<zCVob>* node, zCVob* parent, std::vector<Thing>& out) {
  for (auto* child = node->firstChild; child; child = child->next) {
    auto* effect = zDYNAMIC_CAST<oCVisualFX>(child->data);
    auto* particles = zDYNAMIC_CAST<zCParticleFX>(child->data->visual);  // isOneShotFX: zCParticleFX::StopEmitterOutput 0x5AEDA0 was called
    const bool over = effect && effect->isDeleted || particles && particles->isOneShotFX && child->data->dontWriteIntoArchive;  // fades away
    out.push_back({ child->data, parent, over ? "fading" : "tree" });
    walk(child, child->data, out);
  }
}

std::string place(zCVob* vob) {
  char text[60];
  const zMAT4& m = vob->trafoObjToWorld;
  zVEC3 at(m[0][3], m[1][3], m[2][3]);
  if (!vob->homeWorld && derived(vob, oCNpc::classDef)) at = static_cast<oCNpc*>(vob)->state.aiStatePosition;  // whoever sleeps stands at 0,0,0
  std::snprintf(text, sizeof(text), "@%.0f,%.0f,%.0f", at[0], at[1], at[2]);
  return text;
}

void model(Dump& d, zCModel* m, bool dead) {
  d.nested("model.", m);
  // A load starts S_RUN and then S_DEAD for a body. Whether the first one has ended by now is chance, also between two loads of the engine.
  for (int i = 0, n = 0; i < m->numActiveAnis; ++i)
    if (!dead || clean(m->aniChannels[i]->protoAni->aniName) != "S_RUN") d.nested("model.ani[" + std::to_string(n++) + "].", m->aniChannels[i]);
  const std::string before = d.prefix;
  d.prefix += "model.";
  std::string text;
  for (int i = 0; i < m->modelProtoList.GetNum(); ++i) text += (i ? ";" : "") + clean(m->modelProtoList[i]->modelProtoName);
  d.text("protos", text);
  text.clear();
  for (int i = 0; i < m->nodeList.GetNum(); ++i)
    if (auto* n = m->nodeList[i]; n->nodeVisual && n->protoNode && n->nodeVisual != n->protoNode->visual)
      text += clean(n->protoNode->nodeName) + ":" + className(n->nodeVisual) + ":" + look(n->nodeVisual) + ";";
  d.text("nodes", text);
  text.clear();
  for (int i = 0; i < m->attachedVobList.GetNum(); ++i) {
    const auto found = d.ids.find(m->attachedVobList[i].vob);
    text += (found == d.ids.end() ? "?" : found->second) + ";";
  }
  d.text("attached", text);
  d.prefix = before;
}

struct Everything {
  Dump d;
  oCWorld* world = ogame->GetGameWorld();
  std::vector<Thing> things;

  void owned(zCVob* vob, zCVob* owner, const std::string& id) {
    if (!vob || d.ids.count(vob)) return;
    d.ids[vob] = id;
    things.push_back({ vob, owner, "held" });
  }
  void name() {
    where = "names";
    walk(&world->globalVobTree, nullptr, things);
    for (auto* n = world->voblist_npcs->next; n; n = n->next)
      if (!n->data->homeWorld) things.push_back({ n->data, nullptr, "asleep" });  // some keep the node of a tree that they are no longer in
    std::unordered_map<int, int> kinds;
    for (auto& t : things)
      if (derived(t.vob, oCNpc::classDef)) ++kinds[static_cast<oCNpc*>(t.vob)->instanz];
    d.ids[world] = "world";
    for (auto& t : things) {
      std::string id;
      if (derived(t.vob, oCNpc::classDef)) {
        const int kind = static_cast<oCNpc*>(t.vob)->instanz;
        id = "npc:" + symbol(kind) + (kinds[kind] > 1 ? place(t.vob) : "");
      } else if (derived(t.vob, oCItem::classDef)) id = "item:" + symbol(static_cast<oCItem*>(t.vob)->instanz) + place(t.vob);
      else {
        const std::string own = clean(t.vob->GetObjectName()), seen = look(t.vob->visual);
        id = className(t.vob) + (own.empty() ? "" : ":" + own) + (seen.empty() ? "" : ":" + seen) + place(t.vob);
      }
      d.ids[t.vob] = id;
    }
    const size_t count = things.size();
    for (size_t i = 0; i < count; ++i) {
      zCVob* vob = things[i].vob;
      const std::string id = d.ids[vob];
      const auto list = [&](zCListSort<oCItem>& of) {
        for (auto* n = of.next; n; n = n->next) owned(n->data, vob, id + "/" + symbol(n->data->instanz));
      };
      if (derived(vob, oCNpc::classDef)) {
        auto* npc = static_cast<oCNpc*>(vob);
        list(npc->inventory2.inventory);
        for (int k = 0; k < npc->invSlot.GetNum(); ++k)
          if (npc->invSlot[k]) owned(npc->invSlot[k]->vob, vob, id + "/slot:" + clean(npc->invSlot[k]->name));
      } else if (derived(vob, oCMobContainer::classDef)) list(static_cast<oCMobContainer*>(vob)->containList);
      else if (derived(vob, oCMobItemSlot::classDef)) owned(static_cast<oCMobItemSlot*>(vob)->insertedItem, vob, id + "/inserted");
    }
    for (auto* n = world->voblist_items->next; n; n = n->next) owned(n->data, nullptr, "nobody/" + symbol(n->data->instanz));
    for (auto* n = world->voblist->next; n; n = n->next) owned(n->data, nullptr, "nobody/" + className(n->data));
    for (auto* n = world->wayNet ? world->wayNet->wplist.next : nullptr; n; n = n->next) d.ids[n->data] = "wp:" + clean(n->data->name);
    for (auto* n = world->wayNet ? world->wayNet->waylist.next : nullptr; n; n = n->next)
      d.ids[n->data] = "way:" + clean(n->data->left->name) + "-" + clean(n->data->right->name);
    for (auto* n = rtnMan->rtnList.next; n; n = n->next) {
      const oCRtnEntry* r = n->data;
      const auto found = d.ids.find(r->npc);
      char time[24];
      std::snprintf(time, sizeof(time), "#%02d:%02d-%02d:%02d ", r->hour1, r->min1, r->hour2, r->min2);
      d.ids[r] = "rtn:" + (found == d.ids.end() ? std::string("nobody") : found->second) + time + clean(r->wpname) + " " + symbol(r->f_script);
    }
    for (auto* i = ogame->infoman->infoList.next; i; i = i->next) d.ids[i->data] = "info:" + clean(i->data->name);
    // A character in a cutscene has to be in one that the player of cutscenes knows. A copy of it shows as "set".
    int number = 0;
    for (auto* n = world->csPlayer ? world->csPlayer->playList.next : nullptr; n; n = n->next) d.ids[n->data] = "cutscene:" + std::to_string(number++);
  }
  void objects() {
    auto& tree = world->bspTree;
    for (auto& t : things) {
      zCVob* vob = t.vob;
      d.open("vob", d.ids[vob]);
      const bool body = derived(vob, oCNpc::classDef) && std::strcmp(t.state, "asleep") && static_cast<oCNpc*>(vob)->attribute[0] <= 0;
      d.text("state", body ? "dead" : t.state);
      d.text("parent", t.parent ? d.ids[t.parent] : "");
      d.put("refs", vob->refCtr);
      d.object("", vob);
      std::vector<std::string> leaves;
      int lost = 0;
      for (int i = 0; i < vob->vobLeafList.GetNum(); ++i) {
        zCBspLeaf* leaf = vob->vobLeafList[i];
        leaves.push_back(std::to_string(leaf - tree.leafList));
        lost += !(vob->type == zVOB_TYPE_LIGHT ? leaf->lightVobList.IsInList(static_cast<zCVobLight*>(vob)) : leaf->leafVobList.IsInList(vob));
      }
      std::sort(leaves.begin(), leaves.end());
      d.text("leaves", leaves.size() > 20 ? "n=" + std::to_string(leaves.size()) : Dump::joined(leaves));
      d.put("lostLeaves", lost);
      // Whoever wakes up starts without perceptions: oCNpc_States::DoAIState 0x76D328.
      if (derived(vob, oCNpc::classDef) && std::strcmp(t.state, "asleep")) d.put("percList", static_cast<oCNpc*>(vob)->percList);
      // A flame has another colour in every frame.
      if (vob->type == zVOB_TYPE_LIGHT)
        if (auto& light = static_cast<zCVobLight*>(vob)->lightData; light.colorAniList.GetNum() < 2) d.plain("lightData.lightColor", light.lightColor);
      if (vob->callback_ai) d.object("ai.", vob->callback_ai);
      if (vob->eventManager) {
        d.object("em.", vob->eventManager);
        for (int i = 0; i < vob->eventManager->messageList.GetNum(); ++i) d.object("em[" + std::to_string(i) + "].", vob->eventManager->messageList[i]);
      }
      if (vob->visual && derived(vob->visual, zCModel::classDef))
        model(d, static_cast<zCModel*>(vob->visual), derived(vob, oCNpc::classDef) && static_cast<oCNpc*>(vob)->attribute[0] <= 0);
      d.close();
    }
    // The other way round: a leaf that holds something the world does not have.
    unsigned strangers = 0, entries = 0;
    for (int i = 0; i < tree.numLeafs; ++i) {
      for (int k = 0; k < tree.leafList[i].leafVobList.GetNum(); ++k) ++entries, strangers += !d.ids.count(tree.leafList[i].leafVobList[k]);
      for (int k = 0; k < tree.leafList[i].lightVobList.GetNum(); ++k) ++entries, strangers += !d.ids.count(tree.leafList[i].lightVobList[k]);
    }
    d.line("check", "leaves", "strangers=" + std::to_string(strangers) + "\tentries=" + std::to_string(entries));
  }
  void scripts() {
    auto& table = parser->symtab.table;
    for (int i = 0; i < table.GetNum(); ++i) {
      zCPar_Symbol* s = table[i];
      if (!s || s->flags & (zPAR_FLAG_CLASSVAR | zPAR_FLAG_EXTERNAL)) continue;
      d.open("sym", clean(s->name));
      const size_t before = d.row.size();
      const int n = s->ele;
      const auto one = [&](int k, int v) {
        const auto found = s->flags & zPAR_FLAG_CONST
                               ? d.ids.end()
                               : d.ids.find(reinterpret_cast<void*>(v));  // a constant is no address, even when something lies at 0x80000000
        const std::string name = n > 1 ? "v[" + std::to_string(k) + "]" : "v";
        if (found != d.ids.end()) d.text(name.c_str(), "@" + found->second);
        else d.put(name.c_str(), v);
      };
      if (n > 1 && s->type <= zPAR_TYPE_STRING && !s->adr) continue;
      if (s->type == zPAR_TYPE_INT)
        for (int k = 0; k < n; ++k) one(k, n > 1 ? s->intdata[k] : s->single_intdata);
      else if (s->type == zPAR_TYPE_FLOAT)
        for (int k = 0; k < n; ++k) d.put(("v[" + std::to_string(k) + "]").c_str(), n > 1 ? s->floatdata[k] : s->single_floatdata);
      else if (s->type == zPAR_TYPE_STRING)
        for (int k = 0; k < n && s->stringdata; ++k) d.text(("v[" + std::to_string(k) + "]").c_str(), clean(s->stringdata[k]));
      else if (s->type == zPAR_TYPE_INSTANCE) {
        if (void* p = s->adr) d.text("v", d.ids.count(p) ? "@" + d.ids[p] : "set");
      } else if (s->type == zPAR_TYPE_FUNC && (n < 2 || s->flags & zPAR_FLAG_CONST))
        d.put("v", s->single_intdata);  // the ele of a function counts its parameters
      if (d.row.size() > before) d.close();
    }
  }
  void story() {
    int at = 0;
    std::vector<std::string> order;
    for (auto* n = ogame->infoman->infoList.next; n; n = n->next, ++at) {
      oCInfo* info = n->data;
      d.open("info", clean(info->name));
      d.fields(info);
      d.put("npc", info->pd.npc);
      d.put("nr", info->pd.nr);
      d.put("important", info->pd.important);
      d.put("permanent", info->pd.permanent);
      d.put("trade", info->pd.trade);
      d.put("conditions", info->pd.conditions);
      d.put("information", info->pd.information);
      d.plain("description", info->pd.description);
      std::string choices;
      for (auto* c = info->listChoices.next; c; c = c->next) choices += clean(c->data->Text) + ":" + symbol(c->data->Function) + ";";
      d.text("choices", choices);
      d.close();
      order.push_back(clean(info->name));
    }
    d.line("list", "infos", Dump::joined(order));
    auto& missions = misMan->missionList;
    for (int i = 0; i < missions.GetNum(); ++i) {
      oCMission* m = missions[i];
      d.open("mission", clean(m->name));
      d.put("instance", m->instance);
      d.plain("npc", m->npc);
      d.put("curID", m->curID);
      d.put("available", m->available);
      d.put("deleted", m->deleted);
      d.put("statusList", m->statusList);
      d.close();
    }
    order.clear();
    for (auto* t = oCLogManager::GetLogManager().m_lstTopics.next; t; t = t->next) {
      d.open("log", clean(t->data->m_strDescription));
      d.put("section", t->data->m_enuSection);
      d.put("status", t->data->m_enuStatus);
      int i = 0;
      for (auto* e = t->data->m_lstEntries.next; e; e = e->next) d.text(("entry[" + std::to_string(i++) + "]").c_str(), clean(e->data->m_strDescription));
      d.close();
      order.push_back(clean(t->data->m_strDescription));
    }
    d.line("list", "topics", Dump::joined(order));
    for (int g = 0; g < ogame->guilds->size; ++g) {
      std::string all;
      for (int k = 0; k < ogame->guilds->size; ++k) all += char('0' + ogame->guilds->attitude[g * ogame->guilds->size + k]);
      d.line("guild", std::to_string(g), "attitudes=" + all);
    }
    auto& rooms = ogame->portalman->portals;
    for (int i = 0; i < rooms.GetNum(); ++i) d.whole("room", clean(rooms[i]->portalName), rooms[i]);
  }
  template <class List> void list(const char* name, List* first) {
    std::vector<std::string> all;
    for (auto* n = first; n && all.size() < 1000000; n = n->next) {
      const auto found = d.ids.find(n->data);
      all.push_back(found == d.ids.end() ? "?" : found->second);
    }
    d.line("list", name, Dump::joined(all));
  }
  template <class Array> void array(const char* name, Array& from) {
    std::vector<std::string> all;
    for (int i = 0; i < from.GetNum(); ++i) {
      const auto found = d.ids.find(from[i]);
      all.push_back(found == d.ids.end() ? "?" : found->second);
    }
    d.line("list", name, Dump::joined(all));
  }
  void managers() {
    d.whole("game", "game", ogame);
    d.whole("game", "manager", gameMan);
    d.whole("game", "timer", ogame->GetWorldTimer());
    d.whole("game", "rooms", ogame->portalman);
    d.whole("game", "talk", &oCInformationManager::GetInformationManager());
    d.whole("game", "world", world);
    d.line("game", "objects that the world counts, but does not have",
           "n=" + std::to_string(world->numVobsInWorld - std::count_if(things.begin(), things.end(), [](const Thing& t) {
                                   return (!std::strcmp(t.state, "tree") || !std::strcmp(t.state, "fading"));
                                 })));
    d.whole("game", "waynet", world->wayNet);
    d.whole("game", "player", world->csPlayer);
    for (auto* n = world->csPlayer ? world->csPlayer->playList.next : nullptr; n; n = n->next) d.whole("cutscene", d.ids[n->data], n->data);
    d.open("game", "hero");
    d.plain("player", oCNpc::player);
    d.plain("camera", ogame->GetCameraVob());
    d.close();
    if (world->skyControlerOutdoor) d.whole("sky", "outdoor", static_cast<zCSkyControler_Outdoor*>(world->skyControlerOutdoor));
    if (zCVob* eye = ogame->GetCameraVob(); eye && eye->callback_ai) {
      d.open("game", "camera");
      d.object("", eye->callback_ai);
      d.close();
    }

    auto* spawns = ogame->GetSpawnManager();
    d.whole("game", "spawns", spawns);
    std::vector<std::string> order;
    for (int i = 0; i < spawns->spawnList.GetNum(); ++i) {
      auto* node = spawns->spawnList[i];
      const auto found = d.ids.find(node->npc);
      const std::string id = found == d.ids.end() ? "?" : found->second;
      d.open("spawn", id);
      d.plain("pos", node->spawnPos);
      d.put("timer", node->timer);
      d.close();
      order.push_back(id);
    }
    d.line("list", "spawns", Dump::joined(order));

    for (auto* n = rtnMan->rtnList.next; n; n = n->next) d.whole("rtn", d.ids[n->data], n->data);
    list("routines", rtnMan->rtnList.next);
    list("routines active", rtnMan->activeList.next);
    if (auto* next = rtnMan->nextEntryNode; next && next->data)
      d.line("game", "next routine", "at=" + std::to_string(next->data->hour1 * 60 + next->data->min1));
    zCListSort<oCRtnManager::TRtn_WayBox>* boxes[] = { rtnMan->wayboxListX.next, rtnMan->wayboxListY.next, rtnMan->wayboxListZ.next };
    for (int axis = 0; axis < 3; ++axis) {
      order.clear();
      for (auto* n = boxes[axis]; n; n = n->next) {
        const auto found = d.ids.find(n->data->npc);
        const std::string id = found == d.ids.end() ? "?" : found->second;
        order.push_back(id);
        if (axis) continue;
        d.open("waybox", id);
        d.plain("bbox", n->data->bbox);
        d.put("found", n->data->found);
        d.close();
      }
      d.line("list", ("wayboxes " + std::to_string(axis)).c_str(), Dump::joined(order));
    }
    order.clear();
    const auto routine = [](oCGame::TObjectRoutine* r) {
      return clean(r->objName) + ":" + std::to_string(r->hour1) + ":" + std::to_string(r->min1) + "=" + std::to_string(r->stateNum) + "/" +
             std::to_string(r->type);
    };
    for (auto* n = ogame->objRoutineList.next; n; n = n->next) order.push_back(routine(n->data));
    d.line("list", "object routines", Dump::joined(order));
    if (ogame->currentObjectRoutine && ogame->currentObjectRoutine->data) d.line("game", "object routine now", routine(ogame->currentObjectRoutine->data));

    if (world->wayNet) {
      for (auto* n = world->wayNet->wplist.next; n; n = n->next) d.whole("wp", clean(n->data->name), n->data);
      for (auto* n = world->wayNet->waylist.next; n; n = n->next) d.whole("way", d.ids[n->data], static_cast<oCWay*>(n->data));
      list("waypoints", world->wayNet->wplist.next);
    }
    list("vobs", world->voblist->next);
    list("npcs", world->voblist_npcs->next);
    list("items", world->voblist_items->next);
    array("active", world->activeVobList);
    array("zones", world->zoneGlobalList);
    array("zones active", world->zoneActiveList);
    array("walk", world->walkList);
    order.clear();
    for (auto* c = world->globalVobTree.firstChild; c; c = c->next) order.push_back(d.ids[c->data]);
    d.line("list", "tree", Dump::joined(order));
    // Objects can be found by name through this table.
    unsigned entries = 0, strangers = 0;
    std::vector<std::string> hashed;
    for (auto& bucket : world->vobHashTable)
      for (int i = 0; i < bucket.GetNum(); ++i) {
        ++entries;
        const auto found = d.ids.find(bucket[i]);
        strangers += found == d.ids.end();
        if (found != d.ids.end()) hashed.push_back(found->second);
      }
    std::sort(hashed.begin(), hashed.end());
    d.line("check", "names", "strangers=" + std::to_string(strangers) + "\tentries=" + std::to_string(entries));
    d.line("list", "names", Dump::joined(hashed));
    for (int i = 0; i < zCClassDef::classDefList->GetNum(); ++i) {
      zCClassDef* c = (*zCClassDef::classDefList)[i];
      if (c->numLivingObjects) d.line("living", clean(c->className), "size=" + std::to_string(c->classSize) + "	n=" + std::to_string(c->numLivingObjects));
    }
    std::map<std::string, int> lost;  // items and characters that nothing in the world has any more
    std::vector<zCVob*> found(1 << 17);
    MEMORY_BASIC_INFORMATION m;
    for (char* at = nullptr; VirtualQuery(at, &m, sizeof(m)); at = static_cast<char*>(m.BaseAddress) + m.RegionSize) {
      if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || m.Protect != PAGE_READWRITE || m.RegionSize < sizeof(oCItem)) continue;
      lab::probing = true;
      const size_t n = peopleAndItemsIn(m, found.data(), found.size());
      lab::probing = false;
      for (size_t i = 0; i < n; ++i)
        if (!d.ids.count(found[i]))
          ++lost[found[i]->type == zVOB_TYPE_NSC ? "npc:" + clean(found[i]->objectName) : symbol(static_cast<oCItem*>(found[i])->instanz)];
    }
    for (auto& [name, n] : lost) d.line("lost", name, "n=" + std::to_string(n));
  }
};

double now() {
  LARGE_INTEGER t, f;
  QueryPerformanceCounter(&t);
  QueryPerformanceFrequency(&f);
  return 1000.0 * t.QuadPart / f.QuadPart;
}
std::string target;
FILE* out;
void write() {
  const double start = now();
  const std::string path = target + ".new";
  if (fopen_s(&out, path.c_str(), "wb")) return;
  std::setvbuf(out, nullptr, _IOFBF, 1 << 20);
  auto* all = new Everything;  // left alone after a crash
  all->d.out = out;
  doing = &all->d.row;
  const auto part = [&](const char* name, void (Everything::*what)()) {
    const double from = now();
    where = name;
    (all->*what)();
    char took[40];
    std::snprintf(took, sizeof(took), "ms=%.0f", now() - from);
    all->d.line("note", name, took);
  };
  part("names", &Everything::name);
  part("objects", &Everything::objects);
  part("scripts", &Everything::scripts);
  part("story", &Everything::story);
  part("managers", &Everything::managers);
  for (auto& s : all->d.skipped) all->d.line("skipped", s, "");
  PROCESS_MEMORY_COUNTERS memory{};
  GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
  std::fprintf(out, "note\tdump\tms=%.0f\tprivateMB=%u\n", now() - start, unsigned(memory.PagefileUsage >> 20));
  std::fclose(out);
  out = nullptr;
  MoveFileExA(path.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
  doing = nullptr;
  delete all;
}
int crash(EXCEPTION_POINTERS* e) {
  if (out) std::fclose(out);
  if (!fopen_s(&out, target.c_str(), "wb")) {
    std::fprintf(out, "CRASH\t%s\tcode=%08lX\tat=%p\taddress=%08X\t%s\n", where, e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress,
                 unsigned(e->ExceptionRecord->ExceptionInformation[1]), doing ? doing->c_str() : "");
    std::fclose(out);
  }
  out = nullptr;
  return EXCEPTION_EXECUTE_HANDLER;
}
}

namespace state {
void write(const std::string& path) {
  target = path;
  __try {
    ::write();
  } __except (crash(GetExceptionInformation())) {}
}
}
