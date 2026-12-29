using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>The world of a savegame (zCArchiver, BINARY): every object, its fields by name and its place in the tree.</summary>
  sealed class World
  {
    internal sealed class Thing
    {
      public int Index, Start, Body, End;
      public string Class, Id;
      public bool IsVob;   // derived from zCVob, so it begins with the same fields
      public Thing Parent, TreeParent;
      public bool InTree;
      public int Children;
      public Fields Read;
      public List<Piece> Pieces = new List<Piece>();
    }

    /// <summary>A chunk inside an object: another object, a reference to one, nothing, or a group.</summary>
    internal struct Piece { public int Start, End; public Thing Object; public int Reference; public bool Group; }

    readonly byte[] b;
    internal readonly List<Thing> Things = new List<Thing>();
    int treeStart = -1, treeEnd;

    public int Characters => Things.Count(t => t.Class == "oCNpc");
    public int Items => Things.Count(t => t.Class == "oCItem");

    public World(byte[] bytes, string name)
    {
      b = bytes;
      int objects = Find("objects "), end = objects < 0 ? -1 : Find("\nEND\n\n", objects);
      if (end < 0) throw new Failure(name + " has no complete head");
      int promised = int.Parse(new string(Encoding.ASCII.GetString(b, objects + 8, 12).TakeWhile(char.IsDigit).ToArray()));
      Scan(end + 6);
      if (Things.Count != promised) throw new Failure($"{name} holds {Things.Count} objects, its head says {promised}: the file is damaged or cut off");
      Tree(name);
      foreach (var t in Things) t.Id = Name(t);
    }

    int Find(string what, int from = 0)
    {
      byte[] w = Encoding.ASCII.GetBytes(what);
      for (int i = from; i + w.Length <= b.Length && i < from + 4000; i++)
        if (w.Select((c, k) => b[i + k] == c).All(same => same)) return i;
      return -1;
    }

    int Int(int at) => BitConverter.ToInt32(b, at);

    // A chunk begins with its size, a version, the number of the object, a name and a class. There is no list of them, so look everywhere.
    void Scan(int root)
    {
      var open = new Stack<(int End, Thing Object)>();
      for (int p = root; p + 14 <= b.Length; p++)
      {
        while (open.Count > 0 && p >= open.Peek().End) open.Pop();
        int limit = open.Count > 0 ? open.Peek().End : b.Length, size = Int(p), index = Int(p + 6);
        if (size < 14 || size > limit - p || index < 0 || index > Things.Count || b[p + 10] < '!' || b[p + 10] > '~') continue;
        int name = p + 10, type = name;
        while (type < limit && type - name <= 40 && b[type] >= '!' && b[type] <= '~') type++;
        if (type >= limit || b[type++] != 0) continue;
        int body = type;
        while (body < limit && body - type <= 90 && (b[body] >= '!' && b[body] <= '~' || b[body] == 0xA7)) body++;
        if (body >= limit || b[body++] != 0) continue;
        var owner = open.Count > 0 ? open.Peek().Object : null;
        int length = body - type - 1;
        bool plain = b[p + 4] == 0 && b[p + 5] == 0, whole = size == body - p;
        if (length == 1 && b[type] == '%' || length == 1 && b[type] == 0xA7)
        {
          if (!whole || !plain || owner == null || b[type] == '%' && index != 0 || b[type] == 0xA7 && index >= Things.Count) continue;
          owner.Pieces.Add(new Piece { Start = p, End = p + size, Reference = b[type] == '%' ? -1 : index });
          p += size - 1;
        }
        else if (length == 0)
        {
          if (index != 0 || type - name < 4 || !char.IsLetter((char)b[name]) || owner == null) continue;
          owner.Pieces.Add(new Piece { Start = p, End = body, Reference = -1, Group = true });
          if (type - name == 8 && Encoding.ASCII.GetString(b, name, 7) == "VobTree") { treeStart = body; treeEnd = p + size; }
          open.Push((p + size, owner));
          p = body - 1;
        }
        else
        {
          string all = Encoding.ASCII.GetString(b, type, length);
          if (index != Things.Count || !char.IsLetter(all[0]) || all.IndexOf('C') < 0) continue;
          var t = new Thing { Index = index, Class = all.Split(':')[0], IsVob = all.Split(':').Contains("zCVob"), Start = p, Body = body, End = p + size, Parent = owner };
          owner?.Pieces.Add(new Piece { Start = p, End = p + size, Object = t, Reference = -1 });
          Things.Add(t);
          open.Push((p + size, t));
          p = body - 1;
        }
      }
    }

    // The number of children stands behind every object of the tree. A child can be a reference to an object written earlier.
    void Tree(string name)
    {
      if (treeStart < 0) throw new Failure(name + " has no tree of objects");
      var children = Things[0].Pieces.Where(q => !q.Group && q.Start >= treeStart && q.Start < treeEnd).GetEnumerator();
      var open = new Stack<(Thing Parent, int Left)>();
      open.Push((null, Int(treeStart)));
      for (int at = treeStart + 4; open.Count > 0;)
      {
        var (parent, left) = open.Pop();
        if (left == 0) continue;
        open.Push((parent, left - 1));
        if (!children.MoveNext() || children.Current.Start != at) throw new Failure(name + ": the tree of objects is damaged");
        var t = children.Current.Object ?? Things[children.Current.Reference];
        t.TreeParent = parent;
        t.InTree = true;
        t.Children = Int(children.Current.End);
        at = children.Current.End + 4;
        open.Push((t, t.Children));
      }
    }

    Fields Read(Thing t)
    {
      if (t.Read == null) (t.Read = new Fields(this, t)).Read();
      return t.Read;
    }

    string Name(Thing t)
    {
      if (t.Class == "zCWaypoint") return t.Class + ":" + Read(t).Get("wpName");
      if (!t.InTree && t.Class != "oCNpc" && t.Class != "oCItem" || t.Body + 96 > t.End) return t.Class;
      var r = Read(t);
      string own = r.Get("npcInstance") ?? r.Get("itemInstance") ?? r.Get("vobName"), look = r.Get("visualName");
      string place = t.Class == "oCNpc" || t.Class == "zCMover" ? "" :   // they move
        "@" + string.Join(",", Enumerable.Range(0, 3).Select(i => Math.Round(BitConverter.ToSingle(b, t.Body + 28 + 4 * i))));
      return t.Class + (string.IsNullOrEmpty(own) ? "" : ":" + own) + (string.IsNullOrEmpty(look) || t.Class == "oCNpc" ? "" : ":" + look) + place;
    }

    /// <summary>A line for every object that is not part of another one, and one with their order.</summary>
    public void Write(TextWriter to)
    {
      to.Write("list\torder in the world\t");
      var all = Things.Where(t => t.Index > 0 && (t.InTree || t.Parent?.Index == 0 || t.Class == "oCNpc") && t.Class != "zCWayNet").ToList();
      to.Write(string.Join(";", all.Select(t => t.Id)));
      to.Write('\n');
      foreach (var net in Things.Where(t => t.Class == "zCWayNet"))
      {
        // Points without a way, then the two ends of every way. A point is written where it is first met.
        var points = net.Pieces.Where(q => !q.Group).Select(q => (q.Object ?? Things[q.Reference]).Id).ToList();
        int alone = Int(net.Body + 4);
        to.Write("list\tways\t" + string.Join(";", points.Take(alone).Concat(Enumerable.Range(0, (points.Count - alone) / 2).Select(i => points[alone + 2 * i] + " - " + points[alone + 2 * i + 1]))) + "\n");
        all.AddRange(net.Pieces.Where(q => q.Object != null).Select(q => q.Object));
      }
      foreach (var t in all)
      {
        to.Write($"obj\t{t.Id}\tclass={t.Class}\tstate={(t.InTree ? "tree" : t.Class == "oCNpc" ? "asleep" : "-")}\tparent={t.TreeParent?.Id}\tchildren={t.Children}");
        Write(to, t, "");
        to.Write('\n');
      }
    }

    void Write(TextWriter to, Thing t, string prefix)
    {
      foreach (var (name, value, other, inside) in Read(t).All)
      {
        to.Write('\t');
        to.Write(prefix);
        to.Write(name);
        to.Write('=');
        to.Write(other == null ? value : other.Id);
        // Whoever is asleep is written where somebody first means it, for example inside of its enemy.
        if (inside && !other.InTree && other.Class != "oCNpc") Write(to, other, prefix + name + ".");
      }
    }

    /// <summary>The fields in the order in which the Archive functions of Gothic2.exe write them.</summary>
    internal sealed class Fields
    {
      readonly byte[] b;
      readonly World world;
      readonly Thing t;
      readonly Dictionary<int, Piece> pieces = new Dictionary<int, Piece>();
      int p;
      public readonly List<(string Name, string Value, Thing Other, bool Inside)> All = new List<(string, string, Thing, bool)>();

      public Fields(World world, Thing t)
      {
        (this.world, this.t, b, p) = (world, t, world.b, t.Body);
        foreach (var q in t.Pieces) if (!q.Group) pieces[q.Start] = q;
      }

      public string Get(string name) => All.FirstOrDefault(f => f.Name == name).Value;
      void Add(string name, string value) => All.Add((name, value, null, false));

      const string Item = "itemInstance:s amount itemFlags", Way = "wpName:s waterDepth underWater:b position:v direction:v",
        Mob = " focusName:s hitpoints damage moveable:b takeable:b focusOverride:b soundMaterial:b visualDestroyed:s owner:s ownerGuild:s isDestroyed:b",
        Inter = Mob + " stateNum triggerTarget:s useWithItem:s conditionFunc:s onStateFunc:s rewind:b", Lock = Inter + " locked:b keyInstance:s pickLockStr:s",
        Trigger = " triggerTarget:s trgFlags:b trgFilter:b respondTo:s numCanBeActivated retriggerWait:f damageThreshold:f fireDelay:f nextTimeTriggerable:f savedOtherVob:o countCanBeActivated isEnabled:b",
        Sound = " sndVolume:f sndMode:b sndDelay:f sndDelayVar:f sndStartOn:b sndAmbient:b sndObstr:b sndCone:f sndShape:b sndRadius:f sndName:s soundIsRunning:b soundAllowedToRun:b";

      static readonly Dictionary<string, Action<Fields>> Layouts = new Dictionary<string, Action<Fields>>
      {
        ["zCVob"] = f => f.Vob(), ["zCVobSpot"] = f => f.Vob(), ["oCItem"] = f => f.Vob(Item), ["oCMOB"] = f => f.Vob(Mob), ["oCMobInter"] = f => f.Vob(Inter), ["oCMobDoor"] = f => f.Vob(Lock),
        ["oCMobContainer"] = f => { f.Vob(Lock + " contains:s"); f.Contents(); },
        ["zCPFXControler"] = f => f.Vob("pfxName:s killWhenDone:b startOn:b"),
        ["zCVobLight"] = f => { f.Vob("preset:s type:b range:f color:x cone:f static:b quality:b lens:s"); f.Flicker(); }, ["zCVobSound"] = f => f.Vob(Sound),
        ["oCTriggerScript"] = f => f.Vob(Trigger + " scriptFunc:s"), ["zCMover"] = f => f.Mover(), ["oCNpc"] = f => f.Npc(), ["zCWaypoint"] = f => f.Many(Way),
        ["zCCamTrj_KeyFrame"] = f => f.Vob("time:f roll:f fov:f m1:b m2:b m3:b m4:b tension:f bias:f continuity:f timeScale:f timeFixed:b pose:16"),
        ["oCAIHuman"] = f => f.Many("waterLevel floorY:f waterY:f ceilY:f feetY:f headY:f fallDistY:f fallStartY:f aiNpc:o walkMode weaponMode wmodeLast wmodeSelect changeWeapon:b actionMode"),
        ["zCSkyControler_Outdoor"] = f => f.Many("masterTime:f rainWeight:f rainStart:f rainStop:f rainSctTimer:f rainSndVol:f dayCtr:f fadeScale:f renderLightning:b"),
        ["zCEventManager"] = f => f.Many("cleared:b active:b emCutscene:o"), ["oCNpcTalent"] = f => f.Many("talent value skill"),
      };

      const int Flags = 4 + 24 + 12 + 36 + 1;   // behind "packed", box, place, turn and the first eight flags

      public void Read()
      {
        if (!Layouts.TryGetValue(t.Class, out var layout) && t.IsVob) layout = f => f.Vob();
        if (layout != null)
          try { layout(this); }
          catch (Exception e) when (e is Failure || e is ArgumentException || e is IndexOutOfRangeException) { Add("unreadable", "at " + (p - t.Body)); }
        // What the layout does not know: plain bytes between the objects.
        var starts = pieces.Keys.Where(k => k >= p).OrderBy(k => k).ToList();
        for (int i = 0, k = 0; p < t.End; i++)
        {
          while (k < starts.Count && starts[k] < p) k++;
          int next = k < starts.Count ? starts[k] : t.End;
          if (next == p) { Object("other" + i); continue; }
          var rest = new byte[Math.Min(next - p, 4000)];
          Array.Copy(b, p, rest, 0, rest.Length);
          // The flags of a vob, 15 in 16 bits: zCVob::ArchivePacked 0x5FEB0E writes the last bit as it was on the stack.
          if (i == 0 && layout == null && rest.Length > Flags && BitConverter.ToInt32(rest, 0) == 1) rest[Flags] &= 0x7F;
          Add("rest" + i, BitConverter.ToString(rest).Replace("-", ""));
          p = next;
        }
      }

      int Number(string name) { Add(name, world.Int(p).ToString()); p += 4; return world.Int(p - 4); }

      string Floats(int n)
      {
        var s = new StringBuilder();
        for (int i = 0; i < n; i++, p += 4) s.Append(i > 0 ? "," : "").Append(BitConverter.ToSingle(b, p).ToString("R", CultureInfo.InvariantCulture));
        return s.ToString();
      }

      void String(string name)
      {
        int end = Array.IndexOf(b, (byte)0, p, t.End - p);
        if (end < 0) throw new Failure("no end of a text");
        Add(name, Encoding.GetEncoding(28591).GetString(b, p, end - p).Replace('\t', ' ').Replace('\n', ' '));
        p = end + 1;
      }

      void Object(string name)
      {
        if (!pieces.TryGetValue(p, out var q)) throw new Failure("no object here");
        All.Add((name, "none", q.Object ?? (q.Reference < 0 ? null : world.Things[q.Reference]), q.Object != null));
        p = q.End;
      }

      void Objects(string name) { for (int i = 0, n = Number(name); i < n; i++) Object($"{name}[{i}]"); }

      /// <summary>A chest, sorted: the engine turns the order round with every load.</summary>
      void Contents()
      {
        int first = All.Count + 1;
        Objects("in");
        var things = All.Skip(first).OrderBy(f => f.Other == null ? "" : string.Join(" ", world.Read(f.Other).All.Where(v => v.Other == null && v.Name != "flags").Select(v => v.Value).Reverse()), StringComparer.Ordinal).ToList();
        for (int i = 0; i < things.Count; i++) All[first + i] = ($"in[{i}]", things[i].Value, things[i].Other, things[i].Inside);
      }

      /// <summary>name:kind - s text, o object, b byte, f float, v three of them, x a number in hex, a digit so many floats, nothing a number.</summary>
      void Many(string all)
      {
        foreach (string part in all.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries))
        {
          int colon = part.IndexOf(':');
          string name = colon < 0 ? part : part.Substring(0, colon), kind = colon < 0 ? "" : part.Substring(colon + 1);
          if (kind == "") Number(name);
          else if (kind == "s") String(name);
          else if (kind == "o") Object(name);
          else if (kind == "b") Add(name, b[p++].ToString());
          else if (kind == "x") { Add(name, world.Int(p).ToString("X8")); p += 4; }
          else Add(name, Floats(kind == "f" ? 1 : kind == "v" ? 3 : int.Parse(kind)));
        }
      }

      void Vob(string more = "")
      {
        if (world.Int(p) != 1) throw new Failure("not a packed object");
        p += 4;
        Many("bbox:6 pos:v rot:9");
        int flags = b[p] | b[p + 1] << 8 | b[p + 2] << 16;
        p += 3;
        Add("flags", (flags & ~0x8000).ToString("X6"));   // nobody sets bit 15
        Many("aniStrength:f farClip:f");
        foreach (var (bit, field) in new[] { (9, "vobName:s"), (10, "visualName:s"), (11, "visual:o"), (12, "ai:o"), (13, "events:o") })
          if ((flags >> bit & 1) != 0) Many(field);
        Many("sleepMode:b nextOnTimer:f");
        if ((flags >> 14 & 1) != 0) Many("body.velocity:v body.mode:b body.gravityOn:b body.gravity:f body.slide:v");
        Many(more);
      }

      /// <summary>With several colours to go through, "color" is only the one of this moment. A list reads "(253 207 134) 192 ".</summary>
      void Flicker() { if (Regex.Matches(Encoding.ASCII.GetString(b, p, t.End - p), @"\([\d ]+\) |\d+ ").Count > 1) All.RemoveAll(f => f.Name == "color"); }

      void Mover()
      {
        Vob(Trigger + " behavior:b touchDamage:f stayOpen:f moverLocked:b autoLink:b autoRotate:b");
        int n = b[p] | b[p + 1] << 8;
        p += 2;
        if (n > 0) Many("moveSpeed:f posLerp:b speedType:b keyframes:" + 7 * n);
        Many("actKeyPosDelta:v actKeyframeF:f actKeyframe nextKeyframe moveSpeedUnit:f advanceDir:f moverState:b numTriggerEvents stayOpenTimeDest:f "
          + string.Join(" ", Enumerable.Range(0, 8).Select(i => $"sound{i}:s")));
      }

      void Npc()
      {
        Vob("npcInstance:s modelScale:v fatness:f");
        int first = All.Count;
        for (int i = 0, n = Number("overlays"); i < n; i++) String("overlay");
        string overlays = string.Join(";", All.Skip(first + 1).Select(f => f.Value));
        All.RemoveRange(first, All.Count - first);
        Add("overlay", overlays);
        Many("npcFlags guild guildTrue level xp xpNext learnPoints");
        Objects("talent");
        Many("fightTactic fightMode wounded:b mad:b madTime player:b");
        foreach (var (name, n) in new[] { ("attribute", 8), ("hitChance", 4), ("mission", 5) }) for (int i = 0; i < n; i++) Number($"{name}[{i}]");
        String("startAIState");
        for (int i = 0; i < 100; i++) Number($"aivar[{i}]");
        Many("scriptWp:s attitude tmpAttitude nameNr spells news carryVob:o enemy:o moveLock:b inventoryPacked:s");
        int items = Number("inventory");
        for (int i = 0; i < items; i++)
        {
          Object($"inventory[{i}]");
          // A rune in the spell book is followed by its key.
          bool last = i == items - 1;
          if (!pieces.ContainsKey(p) && (last ? world.Int(p) != 8 && world.Int(p + 4) == 8 : pieces.ContainsKey(p + 4))) Number($"inventory[{i}].key");
        }
        for (int i = 0, n = Number("slots"); i < n; i++)
        {
          bool used = b[p] != 0;
          Many($"slot[{i}].used:b slot[{i}].name:s");
          if (used) Many($"slot[{i}].vob:o slot[{i}].inInventory:b");
        }
        Many("state.valid:b state.name:s state.index state.isRoutine:b next.valid:b next.name:s next.index next.isRoutine:b lastAIState hasRoutine:b routineChanged:b routineOverlay:b "
          + "routineOverlayCount walkmodeRoutine weaponmodeRoutine:b startNewRoutine:b aiStateDriven aiStatePos:v currentRoutine:s respawn:b respawnTime:f");
        for (int i = 0; i < 8; i++) Number($"protection[{i}]");
        Many("interruptable npcType spellMana");
      }
    }
  }
}
