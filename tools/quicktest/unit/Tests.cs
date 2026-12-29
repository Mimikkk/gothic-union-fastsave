using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace QuickTest
{
  /// <summary>What the verdict rests on, without a game: the comparison, the rules, the files of a savegame and the log of the plugin.</summary>
  static class Tests
  {
    static readonly string Temp = Path.Combine(Path.GetTempPath(), "quicktest " + Guid.NewGuid().ToString("N"));
    static string filter = "";
    static int passed, failed;

    static int Main(string[] args)
    {
      filter = args.FirstOrDefault() ?? "";
      Directory.CreateDirectory(Temp);
      try
      {
        Run("equal in any order", EqualInAnyOrder);
        Run("every kind of difference is found", EveryDifference);
        Run("things with the same name", SameNames);
        Run("chance", Chance);
        Run("one wrong script variable is never chance", OneVariable);
        Run("what one more game without the plugin has exactly like this is chance", OneMoreGameAloneTellsChance);
        Run("as it was saved", AsSaved);
        Run("the first load of a game", FirstLoad);
        Run("who stays in memory", Staying);
        Run("what moves", Moving);
        Run("rules for a world that stayed", OnlyIfTheWorldStayed);
        Run("nothing that a player sees is excused", NeverExcused);
        Run("rules", RulesHaveReasons);
        Run("the scripts of Archolos", ScriptsAscii);
        Run("the scripts of Gothic II", ScriptsBinary);
        Run("a world", ReadWorld);
        Run("a damaged world", DamagedWorld);
        Run("a whole savegame", WholeSavegame);
        Run("the maps where the hero is not", OtherMaps);
        Run("the log of a load", Log);
        Run("the log of a session", Sessions);
        Run("the switches of the options", Switches);
        Run("the scripts of the plugin", PluginScripts);
        Run("settings of a copy", Settings);
        Run("only a game that is known is copied", OtherGame);
        Run("bags", Bags);
        Run("scenarios", Scenarios);
        Run("times", Median);
      }
      finally { Directory.Delete(Temp, true); }
      Console.WriteLine($"{passed} passed, {failed} failed");
      return failed == 0 && passed > 0 ? 0 : 1;
    }

    static void Run(string name, Action test)
    {
      if (name.IndexOf(filter, StringComparison.OrdinalIgnoreCase) < 0) return;
      try { test(); passed++; }
      catch (Exception e) { failed++; Console.WriteLine($"FAIL {name}: {e.Message}{(e is Wrong ? "" : "\n" + e.StackTrace)}"); }
    }

    sealed class Wrong : Exception { public Wrong(string message) : base(message) { } }
    static void Equal(object expected, object found, string what = "") { if (!Equals(expected, found)) throw new Wrong($"{what} expected <{expected}>, found <{found}>"); }
    static void Fails(string part, Action act)
    {
      try { act(); }
      catch (Failure e) { if (!e.Message.Contains(part)) throw new Wrong($"expected \"{part}\" in \"{e.Message}\""); return; }
      throw new Wrong("nothing failed, expected: " + part);
    }

    // ---- The comparison

    static Snapshot State(params string[] lines) => new Snapshot(Encoding.GetEncoding(28591).GetBytes(string.Join("\n", lines.Select(l => l.Replace(' ', '\t'))) + "\n"));
    static string Differences(Snapshot a, Snapshot b) => string.Join("; ", Snapshot.Compare(a, b).Select(c => $"{c.Section} {c.Class} {c.Field} {c.Name}: {c.Before}>{c.After}").OrderBy(l => l, StringComparer.Ordinal));
    static string Faults(Snapshot[] engine, Snapshot ours, Snapshot saved = null, bool kept = true) =>
      string.Join("; ", Verdict.Of(engine.Select(s => (Func<Snapshot>)(() => s)).ToList(), new Func<Snapshot>[] { () => ours }, saved == null ? (Func<Snapshot>)null : () => saved, kept: new[] { kept }).Faults.Select(f => $"{f.Section} {f.Class} {f.Field} x{f.Examples.Count}"));

    static void EqualInAnyOrder() => Equal("", Differences(State("sym A v=1", "sym B v=2", "vob npc:X class=oCNpc hp=5 str=1"), State("vob npc:X str=1 class=oCNpc hp=5", "sym B v=2", "sym A v=1")));

    static void EveryDifference()
    {
      Equal("sym  v A: 1>2", Differences(State("sym A v=1"), State("sym A v=2")));
      Equal("vob oCNpc hp npc:X: 5>-", Differences(State("vob npc:X class=oCNpc hp=5"), State("vob npc:X class=oCNpc")));
      Equal("info  MISSING TALK: told=1>-", Differences(State("info TALK told=1", "sym A v=1"), State("sym A v=1")));
      Equal("info  EXTRA TALK: ->told=1", Differences(State("sym A v=1"), State("info TALK told=1", "sym A v=1")));
      Equal("vob oCNpc/asleep hp npc:X: 5>6", Differences(State("vob npc:X class=oCNpc state=asleep hp=5"), State("vob npc:X class=oCNpc state=asleep hp=6")));
      Equal("list  members npcs: 1 gone: c>1 new: d", Differences(State("list npcs a;b;c"), State("list npcs a;b;d")));
      Equal("list  order npcs: from place 0: a>b", Differences(State("list npcs a;b"), State("list npcs b;a")));
    }

    static void SameNames()
    {
      // Two of a kind, in another order, one changed: only that one counts.
      Equal("vob oCItem amount item:GOLD: 7>8", Differences(State("vob item:GOLD class=oCItem amount=1 x=1", "vob item:GOLD class=oCItem amount=7 x=2"), State("vob item:GOLD class=oCItem amount=8 x=2", "vob item:GOLD class=oCItem amount=1 x=1")));
      // Two in one place, and what a rule excuses must not decide who is who.
      Equal(false, Differences(State("vob npc:S class=oCNpc hp=1 lightColorStat=7 lightColorDyn=7", "vob npc:S class=oCNpc hp=2 lightColorStat=8 lightColorDyn=8"),
        State("vob npc:S class=oCNpc hp=2 lightColorStat=7 lightColorDyn=7", "vob npc:S class=oCNpc hp=1 lightColorStat=8 lightColorDyn=8")).Contains(" hp "));
      // Moved: another name, still the same wolf, and what it says about itself is no difference.
      Equal("vob oCNpc pos npc:WOLF@1,2,3: 1>9", Differences(State("vob npc:WOLF@1,2,3 class=oCNpc pos=1 owner=@npc:WOLF@1,2,3"), State("vob npc:WOLF@9,2,3 class=oCNpc pos=9 owner=@npc:WOLF@9,2,3")));
      Equal("vob oCNpc EXTRA npc:WOLF@1,2,3: ->class=oCNpc", Differences(State("vob npc:WOLF@1,2,3 class=oCNpc"), State("vob npc:WOLF@1,2,3 class=oCNpc", "vob npc:WOLF@1,2,3 class=oCNpc")));
    }

    // ---- What is a fault

    static void Chance()
    {
      Equal("", Faults(new[] { State("vob npc:X class=oCNpc hunger=1"), State("vob npc:X class=oCNpc hunger=2") }, State("vob npc:X class=oCNpc hunger=3")), "differs between two loads of the engine");
      string[] People(int hunger) => Enumerable.Range(0, 6).Select(i => $"vob npc:{i} class=oCNpc hunger={(i == 5 ? 0 : hunger)}").ToArray();
      Equal("", Faults(new[] { State(People(1)), State(People(2)) }, State(People(1).Select(l => l.Replace("npc:5 class=oCNpc hunger=0", "npc:5 class=oCNpc hunger=9")).ToArray())), "random for five others of its kind");
      Equal("vob oCNpc hp x1", Faults(new[] { State(People(1).Append("vob npc:Z class=oCNpc hp=1").ToArray()), State(People(2).Append("vob npc:Z class=oCNpc hp=1").ToArray()) }, State(People(1).Append("vob npc:Z class=oCNpc hp=2").ToArray())));
    }

    static void OneVariable()
    {
      string[] Variables(int n) => Enumerable.Range(0, 20).Select(i => $"sym V{i} v[0]={n}").Append("sym MIS_QUEST v[0]=1").ToArray();
      Equal("sym  v[] x1", Faults(new[] { State(Variables(1)), State(Variables(2)) }, State(Variables(1).Select(l => l.Replace("MIS_QUEST v[0]=1", "MIS_QUEST v[0]=0")).ToArray())));
    }

    static void AsSaved()
    {
      var engine = new[] { State("vob npc:X/item class=oCItem flags=1"), State("vob npc:X/item class=oCItem flags=1") };
      Equal("", Faults(engine, State("vob npc:X/item class=oCItem flags=2"), State("vob npc:X/item class=oCItem flags=2")), "the value of the time of the save");
      Equal("vob oCItem flags x1", Faults(engine, State("vob npc:X/item class=oCItem flags=3"), State("vob npc:X/item class=oCItem flags=2")), "neither the engine's value nor the saved one");
      int FirstVisit(string field, int value) => Verdict.Of(Enumerable.Repeat<Func<Snapshot>>(() => State($"vob npc:X state=asleep class=oCNpc {field}=1"), 2).ToArray(), new Func<Snapshot>[] { () => State($"vob npc:X state=asleep class=oCNpc {field}={value}") },
        () => State($"vob npc:X state=asleep class=oCNpc {field}=2"), true, kept: new[] { true }).Count;
      Equal(0, FirstVisit("selfDist", 2), "no body yet, on a map that was never loaded");
      Equal(1, FirstVisit("selfDist", 3), "neither of the two, on a map that was never loaded");
      Equal(1, FirstVisit("spawnPoint", 2), "what does not belong to the body, on a map that was never loaded");
    }

    static void OneMoreGameAloneTellsChance()
    {
      Func<Snapshot> Wolf(int place) => () => State($"vob npc:X class=oCNpc guild={place}");
      int Count(int ours, params int[] alone) => Verdict.Of(new[] { Wolf(1), Wolf(1) }, new[] { Wolf(ours) }, more: alone.Select(Wolf).ToList()).Count;
      Equal(0, Count(1, 2));
      Equal(0, Count(2, 1, 2));
      Equal(1, Count(3, 1, 2), "a third value:");
      Equal(1, Count(2));
    }

    static void FirstLoad()
    {
      Snapshot Potion(int heals) => State($"vob item:POTION class=oCItem change_value[0]={heals}");
      int Count(int ours, int? first) => Verdict.Of(Enumerable.Repeat<Func<Snapshot>>(() => Potion(30), 2).ToArray(), new Func<Snapshot>[] { () => Potion(ours) }, first: first is int n ? () => Potion(n) : (Func<Snapshot>)null).Count;
      Equal(0, Count(15, 15), "as after the first load of a game without the plugin");
      Equal(1, Count(15, 20), "neither as after the first load nor as after a later one");
      Equal(1, Count(15, null), "nobody knows what the first load gives");
      Equal(1, Count(15, 30), "the first load gives the same as the later ones");
    }

    static void Staying()
    {
      bool Worse(double[] ours, double[] theirs)
      {
        List<double[]> Loads(double[] strays) => strays.Select(n => new[] { 0.0, 0, 0, n }).ToList();
        Check.Staying(Loads(ours), Loads(theirs), 1, out bool worse);
        return worse;
      }
      double[] still = { 3, 3, 3, 3, 3 }, leaks = { 3, 3, 14, 14, 25 };
      Equal(false, Worse(still, still), "some always live outside the world");
      Equal(true, Worse(leaks, still), "only with the plugin");
      Equal(false, Worse(new[] { 0.0, 0, 1, 1, 2, 2, 3 }, still), "one with every second load, as in the game alone");
      Equal(true, Worse(new[] { 0.0, 1, 2, 3, 4, 5, 6 }, still), "one with every load");
      Equal(false, Worse(leaks, leaks), "the engine loses them as well");
      Equal(false, Worse(new[] { 0.0, 9, 9, 9, 9 }, still), "the first load still fetches things");
    }

    static void Moving()
    {
      Snapshot Wolf(int x) => State($"obj oCNpc:WOLF class=oCNpc pos={x},0,0");
      Equal("", Faults(new[] { Wolf(20), Wolf(20) }, Wolf(23), Wolf(0)), "it runs while the game loads");
      Equal("obj oCNpc pos x1", Faults(new[] { Wolf(20), Wolf(20) }, Wolf(40), Wolf(0)), "it runs, but never that far");
      Equal("obj oCNpc pos x1", Faults(new[] { Wolf(20), Wolf(20) }, Wolf(23), Wolf(20)), "it stands");
      Snapshot Runs(int x, int speed) => State($"obj oCNpc:WOLF class=oCNpc pos={x},0,0 body.velocity={speed},0,0");
      Equal("", Faults(new[] { Runs(20, 5), Runs(25, 5) }, Runs(22, 4)), "its speed, when two games alone had it in two places");
      Equal("obj oCNpc body.velocity x1", Faults(new[] { Runs(20, 5), Runs(20, 5) }, Runs(20, 4)), "its speed in one place");
    }

    /// <summary>A plugin that lets the engine build the world has to give what the engine gives. Only a world that stayed may still be as it was saved.</summary>
    static void OnlyIfTheWorldStayed()
    {
      Snapshot Item(int flags) => State("vob npc:X/item class=oCItem flags=" + flags);
      Equal("", Faults(new[] { Item(1), Item(1) }, Item(2), Item(2), true), "the world stayed");
      Equal("vob oCItem flags x1", Faults(new[] { Item(1), Item(1) }, Item(2), Item(2), false), "the engine loaded");
      Snapshot Clock(int seconds) => State("game manager playTime=" + seconds);
      Equal("", Faults(new[] { Clock(10), Clock(10) }, Clock(12), null, false), "what no two games agree on");
      Equal("game manager playTime x1", Faults(new[] { Clock(10), Clock(10) }, Clock(900), null, false), "the same, but far too much");
    }

    static void NeverExcused()
    {
      foreach (string line in new[] {
        "sym MIS_QUEST v[0]", "variable MIS_QUEST v[0]", "dialog DIA_A told", "info DIA_A told", "quest TOPIC topicstatus", "log TOPIC status", "guild 1 attitudes", "data day v",
        "obj oCNpc:X class=oCNpc attribute[0]", "obj oCNpc:X class=oCNpc state=asleep attribute[0]", "obj oCNpc:X class=oCNpc state=asleep pos", "obj oCNpc:X class=oCNpc aivar[3]", "obj oCNpc:X class=oCNpc inventory[2].amount",
        "obj oCMobContainer:X class=oCMobContainer in[0].itemInstance", "obj oCMobDoor:X class=oCMobDoor locked", "obj oCItem:X class=oCItem amount", "obj zCMover:GATE class=zCMover nextKeyframe",
        "vob npc:X class=oCNpc attribute[0]", "vob npc:X class=oCNpc state=asleep attribute[0]", "vob npc:X class=oCNpc state=asleep trafoObjToWorld", "vob npc:X class=oCNpc state=asleep state.rtnNow", "vob npc:X class=oCNpc state=asleep wpname", "vob item:X class=oCItem amount",
        "vob npc:SHADOWBEAST_ADDON_FIRE class=oCNpc effectList", "vob npc:X class=oCNpc state=asleep effectList", "vob oCMobDoor:X class=oCMobDoor locked", "vob oCMobFire:X class=oCMobFire state", "vob zCCSCamera:KM_TRIALOG class=zCCSCamera camKeysRefVob", "file ARCHOLOS_SEWERS.SAV content", "game timer worldTime" })
      {
        var engine = new[] { State(line + "=1"), State(line + "=1") };
        if (Faults(engine, State(line + "=2"), State(line + "=2")) == "") throw new Wrong("excused: " + line);
      }
      Snapshot Turned(string place) => State("obj zCVob:X class=zCVob pos=" + place, "obj oCNpc:X class=oCNpc rot=" + place);
      Equal(2, Faults(new[] { Turned("1,2,3"), Turned("1,2,3") }, Turned("1,2,4"), Turned("1,2,4")).Split(';').Length, "moved by more than a step of rounding");
      var one = new[] { State("vob npc:X class=oCNpc", "obj oCItem:X class=oCItem", "sym A v=1"), State("vob npc:X class=oCNpc", "obj oCItem:X class=oCItem", "sym A v=1") };
      Equal(3, Faults(one, State("note x")).Split(';').Length, "a missing character, item and variable");
    }

    static void RulesHaveReasons()
    {
      if (Rules.All.Any(r => string.IsNullOrWhiteSpace(r.Reason) || r.Reason.Length < 10)) throw new Wrong("a rule without a reason");
      if (Rules.All.Any(r => r.Class == "" && r.Section.Split('|').Any(s => s == "vob" || s == "obj"))) throw new Wrong("a rule for objects without a class never applies");
      bool Excused(string section, string type, string name, string field, string a, string b) => Rules.For(new Change { Section = section, Class = type, Field = field, Name = name, Before = a, After = b }, false, false) != null;
      bool Hidden(string type, string a, string b) => Excused("vob", type, "a", "model.isVisible", a, b);
      foreach (string who in new[] { "ITEM_HELPER_INST", "VLK_1_BAKER" })
      {
        Equal(who == "ITEM_HELPER_INST", Excused("obj", "oCNpc/asleep", "oCNpc:" + who, "inventoryPacked", "A:1,B:2", "B:2,A:1"), who);
        Equal(false, Excused("obj", "oCNpc/asleep", "oCNpc:" + who, "inventoryPacked", "A:1,B:2", "B:2"), who);
        Equal(false, Excused("vob", "oCItem", "npc:" + who + "/ITMI_GOLD", "MISSING", "class=oCItem", "-"), who);
      }
      Equal(true, Excused("vob", "oCNpc/dead", "npc:X", "groundPoly", "#1", "#2"));
      Equal(false, Excused("vob", "oCNpc/dead", "npc:X", "groundPoly", "#1", "-"));
      Equal(false, Excused("vob", "oCNpc", "npc:X", "groundPoly", "#1", "#2"));
      Equal(true, Excused("sym", "", "_KMLIB_GAMESERVICES_GETSTAT_PTR", "v", "1740838544", "1563498128"));
      Equal(false, Excused("sym", "", "_KMLIB_GAMESERVICES_GETSTAT_PTR", "v", "1740838544", "1740838608"), "another function of the library:");
      Equal(false, Excused("sym", "", "_KMLIBHNDL", "v", "1740832768", "0"));
      Equal(true, Excused("variable", "", "_TIMERGT", "v[0]", "71426463", "71426461"));
      Equal(false, Excused("variable", "", "_TIMERGT", "v[0]", "71426463", "70583241"));
      Equal(true, Excused("sym", "", "CURRENTMUSICZONE", "v[0]", "COL_NGT_STD", "CIT_DAY_STD"));
      Equal(false, Excused("variable", "", "CURRENTMUSICZONE", "v[0]", "COL_NGT_STD", "CIT_DAY_STD"));
      Equal(true, Excused("sym", "", "TRIA_NPCPTR", "v[0]", "-1609615128", "@rtn:npc:X#22:00-07:00 TOT ZS_X"));
      Equal(true, Excused("sym", "", "TRIA_LAST", "v", "-1609615128", "@npc:X"));
      Equal(false, Excused("sym", "", "TRIA_NPCPTR", "v[0]", "-1609615128", "-1609615129"));
      const string Turned = "-.7,.7,0,0,-.7,-.7,0,0,0,0,1,0,0,0,0,1", Unturned = "1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1";
      bool Arrow(string name, string field, string x, string y) => Excused("vob", "oCItem", name, field, x, y);
      Equal(true, Arrow("npc:PC_HERO/ITRW_ARROW", "trafoObjToWorld", Turned, Unturned));
      Equal(true, Arrow("npc:PC_HERO/ITRW_ADDON_FIREARROW", "bbox3D", "1,2,3,4,5,6", "-"));
      Equal(true, Arrow("npc:PC_HERO/ITRW_BOLT", "showVisual", "-", "1"));
      Equal(false, Arrow("npc:PC_HERO/ITRW_ARROW", "showVisual", "1", "0"));
      Equal(false, Arrow("npc:PC_HERO/ITRW_ARROW", "trafoObjToWorld", Unturned, Turned));
      Equal(false, Arrow("npc:PC_HERO/ITRW_ARROW", "amount", "533", "-"));
      Equal(false, Arrow("npc:PC_HERO/ITRW_BOW_L_01", "trafoObjToWorld", Turned, Unturned));
      Equal(false, Arrow("oCItem:ITRW_ARROW@1,2,3", "bbox3D", "1,2,3,4,5,6", "-"));
      Equal(true, Hidden("zCVob", "1", "-"));
      Equal(false, Hidden("zCVob", "-", "1"));
      Equal(false, Hidden("oCNpc", "1", "-"));
      const string Box = "0100000051E6DEC75045C2421623D5C76FA5DEC721B61B4393E3D4C7";
      Equal(true, Rules.SameButBox("", Box + "AB", Box.Replace("5045C242", "4E45C242") + "AB"), "a rounded box:");
      Equal(false, Rules.SameButBox("", Box + "AB", Box + "AC"), "other bytes:");
      Equal(false, Rules.SameButBox("", Box + "AB", Box.Replace("5045C242", "5045D242") + "AB"), "another box:");
      Equal(false, Excused("sym", "", "OTHER_LASTFUNCTIONSCOUNT", "v", "198", "9"));
      Equal(true, Rules.For(new Change { Section = "living", Class = "", Field = "n", Name = "npc:WOLF", Before = "1", After = "2" }, false, false) != null);
      Equal(true, Rules.For(new Change { Section = "lost", Class = "", Field = "EXTRA", Name = "npc:PC_HERO", Before = "-", After = "1" }, false, false) == null, "a hero that stays in memory:");
      Equal(true, Rules.Reordered("2:a;b", "2:b;a"));
      Equal(false, Rules.Reordered("2:a;b", "2:b;c"));
      Equal(false, Rules.Reordered("2:a;a", "2:a"));
      string Overlays(string ours) => Differences(State("vob npc:X class=oCNpc activeOverlays=2:A;B"), State("vob npc:X class=oCNpc activeOverlays=" + ours));
      Equal("", Overlays("2:B;A"), "another order:");
      Equal("vob oCNpc activeOverlays npc:X: 2:A;B>1:B", Overlays("1:B"), "one is missing:");
      Equal(true, Rules.FellDown("", "2:SCAVENGER_FELLDOWN.MDS;A", "1:A"));
      Equal(true, Rules.FellDown("", "SCAVENGER_FELLDOWN.MDS", "-"));
      Equal(false, Rules.FellDown("", "2:SCAVENGER_FELLDOWN.MDS;A", "1:B"));
      Equal(true, Rules.Near("1,2,3", "1,2.005,3", .01));
      Equal(false, Rules.Near("1,2,3", "1,2.02,3", .01));
      Equal(false, Rules.Near("1,2,3", "1,2", .01));
      Equal(true, Rules.SamePlace("", "1,0,0,5,0,1,0,6,0,0,1,7,0,0,0,1", ".5,0,0,5,0,1,0,6,0,0,.5,7,0,0,0,1"));
      Equal(true, Rules.SameOne("", "@npc:WOLF@6994,353,-4870", "@npc:WOLF@6994,353,-4867"));
      Equal(false, Rules.SameOne("", "@npc:WOLF@6994,353,-4870", "@npc:WOLF@6994,353,-4770"));
      Equal(false, Rules.SameOne("", "@npc:WOLF@6994,353,-4870", "@npc:WARG@6994,353,-4870"));
      Equal(false, Rules.SamePlace("", "1,0,0,5,0,1,0,6,0,0,1,7,0,0,0,1", "1,0,0,5,0,1,0,6,0,0,1,8,0,0,0,1"));
      Equal(true, Rules.SameOne("", "@zCVob:FIRE.pfx@10508,2530,20034", "@zCVob:FIRE.pfx@9547,2283,18133"));
      Equal(false, Rules.SameOne("", "@npc:WOLF@10508,2530,20034", "@npc:WOLF@9547,2283,18133"));
      Equal(false, Rules.Far("10508,2530,20034", "9547,2283,8133"));
      Rule Healing(string item) => Rules.For(new Change { Section = "vob", Class = "oCItem", Field = "change_value[0]", Name = "item:" + item + "@1,2,3", Before = "-", After = "5" }, false, false);
      Equal(true, Healing("ITPO_HEALTH_01") != null, "what a potion heals:");
      Equal(true, Healing("ITRI_HP_01") == null, "what a ring gives:");
      Equal(true, Rules.OnePlace("", "@oCMobDoor:A:DOOR.MDS@-67589,2023,-54123", "@oCMobDoor:B:DOOR.MDS@-67587,2025,-54123"));
      Equal(false, Rules.OnePlace("", "@oCMobDoor:A:DOOR.MDS@-67589,2023,-54123", "@oCMobDoor:B:DOOR.MDS@-67489,2025,-54123"));
      Equal(false, Rules.OnePlace("", "@oCMobDoor:A:DOOR.MDS@-67589,2023,-54123", "-"));
    }

    // ---- The files

    static string ScriptText((int, int, int) counts, StringWriter text) => $"{counts} {text.ToString().Replace("\t", " ").Replace("\n", "; ")}";

    static void ScriptsAscii()
    {
      string file = "ZenGin Archive\nver 1\nASCII\nsaveGame 1\nEND\nobjects 1\nEND\n\nday=int:12\nTold=bool:1\nInstName=string:DIA_A\nTOPICDESCRIPTION=string:Quest\nTOPICSTATUS=enum:2\nENTRYDESCRIPTION=string:first\nENTRYDESCRIPTION=string:second\n"
        + "symName0=string:MIS_A\nsymName0cnt=int:2\nsymValue0_0=int:4\nsymValue0_1=int:5\nsymName1=string:C_NPC.HP\nsymName1cnt=int:1\nsymValue1_0=int:77\n";
      var text = new StringWriter();
      Equal("(3, 1, 1) data day v=12; dialog DIA_A told=1 number=1; quest Quest number=1 topicstatus=2 entrydescription[0]=first entrydescription[1]=second; variable MIS_A count=2 v[0]=4 v[1]=5; variable C_NPC.HP count=1 v[0]=77; ",
        ScriptText(Savegame.Scripts(Encoding.ASCII.GetBytes(file.Replace("\n", "\r\n")), text), text));
    }

    static void ScriptsBinary()
    {
      var names = new[] { "Told", "InstName", "symName0", "symValue0_0" };
      var body = new List<byte>();
      void Name(int i) { body.Add(0x12); body.AddRange(BitConverter.GetBytes(i)); }
      void Text(int i, string value) { Name(i); body.Add(1); body.AddRange(BitConverter.GetBytes((ushort)value.Length)); body.AddRange(Encoding.ASCII.GetBytes(value)); }
      void Number(int i, byte kind, int value) { Name(i); body.Add(kind); body.AddRange(BitConverter.GetBytes(value)); }
      Number(0, 6, 1); Text(1, "DIA_A"); Text(2, "MIS_A"); Number(3, 2, -4);
      byte[] head = Encoding.ASCII.GetBytes("ZenGin Archive\nver 1\nBIN_SAFE\nsaveGame 1\nEND\n");
      byte[] File(int cut)
      {
        var all = new List<byte>(head);
        foreach (int n in new[] { 2, 1, head.Length + 12 + body.Count }) all.AddRange(BitConverter.GetBytes(n));
        all.AddRange(body);
        all.AddRange(BitConverter.GetBytes(names.Length));
        for (int i = 0; i < names.Length; i++) { all.AddRange(BitConverter.GetBytes((ushort)names[i].Length)); all.AddRange(BitConverter.GetBytes((ushort)i)); all.AddRange(new byte[4]); all.AddRange(Encoding.ASCII.GetBytes(names[i])); }
        return all.Take(all.Count - cut).ToArray();
      }
      var text = new StringWriter();
      Equal("(1, 1, 0) dialog DIA_A told=1 number=1; variable MIS_A v[0]=-4; ", ScriptText(Savegame.Scripts(File(0), text), text));
      Fails("cut off", () => Savegame.Scripts(File(90), new StringWriter()));
    }

    /// <summary>A world with one item and one character that is asleep and only known as the enemy of nobody. Its layout is unknown here, as for any new class.</summary>
    static byte[] MakeWorld(int promised = 3, string item = "ITMI_GOLD")
    {
      byte[] Chunk(int index, string name, string type, params byte[][] inner)
      {
        byte[] head = Encoding.ASCII.GetBytes(name + "\0" + type + "\0"), body = inner.SelectMany(b => b).ToArray();
        return BitConverter.GetBytes(10 + head.Length + body.Length).Concat(new byte[2]).Concat(BitConverter.GetBytes(index)).Concat(head).Concat(body).ToArray();
      }
      byte[] Int(int n) => BitConverter.GetBytes(n);
      byte[] Text(string s) => Encoding.ASCII.GetBytes(s + "\0");
      byte[] gold = Chunk(1, "vob0", "oCItem:zCVob", Int(1), new byte[24], new byte[12], new byte[36], new byte[] { 0, 2, 0 }, new byte[8], Text(item), new byte[5], Text(item), Int(5), Int(0));
      byte[] tree = Chunk(0, "VobTree", "", Int(1), gold, Int(0));
      byte[] somebody = Chunk(2, "npc0", "oCNpc:zCVob", new byte[100]);
      byte[] world = Chunk(0, "world", "oCWorld:zCWorld", tree, somebody);
      return Encoding.ASCII.GetBytes($"ZenGin Archive\nver 1\nzCArchiverGeneric\nBINARY\nsaveGame 1\ndate 1.1.2026 10:00:00\nuser x\nEND\nobjects {promised}        \nEND\n\n").Concat(world).ToArray();
    }

    static void ReadWorld()
    {
      var world = new World(MakeWorld(), "NEWWORLD.SAV");
      Equal("1 1", world.Characters + " " + world.Items);
      var text = new StringWriter();
      world.Write(text);
      string all = text.ToString().Replace("\t", " ");
      if (!all.Contains("obj oCItem:ITMI_GOLD@0,0,0 class=oCItem state=tree") || !all.Contains("itemInstance=ITMI_GOLD amount=5 itemFlags=0") || !all.Contains("class=oCNpc state=asleep")) throw new Wrong(all);
    }

    static void DamagedWorld()
    {
      byte[] good = MakeWorld();
      Fails("objects", () => new World(MakeWorld(4), "NEWWORLD.SAV"));
      foreach (int left in new[] { 20, good.Length / 2, good.Length - 1 }) Fails("NEWWORLD.SAV", () => new World(good.Take(left).ToArray(), "NEWWORLD.SAV"));
    }

    static string Slot(string name, string item = "ITMI_GOLD", string date = "1", string told = "1", bool scripts = true)
    {
      string folder = Path.Combine(Temp, name);
      Directory.CreateDirectory(folder);
      File.WriteAllText(folder + @"\SAVEHDR.SAV", @"NEWWORLD\NEWWORLD.ZEN" + "\r\n");
      File.WriteAllText(folder + @"\SAVEINFO.SAV", $"ZenGin Archive\ndate {date}.1.2026\n[% savegame 0 0]\nTitle=string:x{date}\nTimeDay=int:3\n[]\n");
      if (scripts) File.WriteAllText(folder + @"\SAVEDAT.SAV", $"ZenGin Archive\nASCII\ndate {date}\nEND\n\nTold=bool:{told}\nInstName=string:DIA_A\n");
      File.WriteAllBytes(folder + @"\NEWWORLD.SAV", MakeWorld(3, item));
      return folder;
    }

    static void OtherMaps()
    {
      string With(string name, params byte[][] maps)
      {
        string folder = Slot(name);
        for (int i = 0; i < maps.Length; i++) if (maps[i] != null) File.WriteAllBytes($@"{folder}\MAP{i}.SAV", maps[i]);
        return folder;
      }
      string good = With("maps", MakeWorld(), MakeWorld(3, "ITMI_SILVER"));
      Equal("MAP0.SAV MAP1.SAV", string.Join(" ", Savegame.OtherMaps(good)), "not the one where he is, and no other file");
      Equal(null, Savegame.Lost(With("same", MakeWorld(), MakeWorld(3, "ITMI_SILVER")), good));
      Equal("what the hero did on other maps is lost: MAP1.SAV", Savegame.Lost(With("gone", MakeWorld()), good));
      Equal("what the hero did on other maps is lost: MAP0.SAV", Savegame.Lost(With("changed", MakeWorld(3, "ITMI_SILVER"), MakeWorld(3, "ITMI_SILVER")), good));
      Equal(0, Savegame.OtherMaps(Slot("alone")).Length);
    }

    static void WholeSavegame()
    {
      string Compare(string a, string b) { var (x, y) = (new Savegame(a), new Savegame(b)); return Faults(new[] { x.Content, x.Content }, y.Content); }
      string good = Slot("good");
      Equal("", Compare(good, Slot("later", date: "2")), "only the date and the title");
      Equal("dialog  told x1", Compare(good, Slot("told", told: "0")));
      Equal(true, Compare(good, Slot("item", item: "ITMI_SILVER")).Contains("obj oCItem MISSING"));
      Fails("not complete", () => new Savegame(Slot("half", scripts: false)));
      File.WriteAllBytes(Slot("empty") + @"\SCRPTSAVE.SAV", new byte[0]);
      Fails("empty", () => new Savegame(Path.Combine(Temp, "empty")));
      Fails("not a savegame", () => new Savegame(Temp));
    }

    // ---- The rest

    static readonly string[] Written =
    {
      "===== 2026-12-29 04:01:48  SAVE slot 3  [------]  TOTAL 812.0 ms  =====", "  -- read: served=0 fills=0 seeks in buffer=0 badpos=0  lines: fast=0 checked=0 BAD=0",
      "===== 2026-12-29 04:01:50  SAVE slot 15  [K-WR]  TOTAL 41.5 ms  =====", "     1  40.0  zFastSaveLoad::CloneProcess",
      "===== 2026-12-29 04:01:51  SAVE slot 15 (in the background)  [K-WR]  TOTAL 700.0 ms  =====", "     buffer writes: 120 BAD=0  log entries: fast=7 BAD=0",
      "04:01:52  save slot 15 was written in the background, done after 730 ms", "  not a part of it: lines: fast=9",
      "===== 2026-12-29 04:02:04  LOAD slot 15  [K-WR]  TOTAL 2412.7 ms  =====", "  -- read: served=5000 fills=20 seeks in buffer=0 badpos=0  lines: fast=0 checked=0 BAD=0  string map: fast=12 BAD=2",
    };

    static void Sessions()
    {
      var all = Session.In(Written.Select(LoadLog.Plain));
      Equal("SAVE 3 False False,SAVE 15 True False,SAVE 15 True True,LOAD 15 True False", string.Join(",", all.Select(s => $"{s.Kind} {s.Slot} {s.On} {s.InClone}")));
      Equal("False True False", $"{all[0].Cloned} {all[1].Cloned} {all[2].Cloned}", "only the game itself makes a clone:");
      Equal("|SaveWhilePlaying|FastBufferWrite,FastLogSave|FastFileRead,FastStringMap", string.Join("|", all.Select(s => string.Join(",", s.Worked.OrderBy(k => k, StringComparer.Ordinal)))), "options at work:");
      Equal("0 0 0 1", string.Join(" ", all.Select(s => s.Wrong.Count())), "results that the plugin itself calls wrong:");
      var load = new LoadLog(Written.Select(LoadLog.Plain).ToList());
      Equal("True False True", $"{load.Seen} {load.Fast} {load.Load.On}");
      Equal(1, load.Wrong.Length);
      Equal(0, LoadLog.WrongIn(new List<string> { "!!! low memory: 90 MB", "!!! The previous run (started x) did not exit cleanly" }).Length, "about the computer, or the run before:");
      Equal(1, LoadLog.WrongIn(new List<string> { "!!! FastWords: word is 'a', the original has 'b'" }).Length);
    }

    /// <summary>The .map has to belong to the file, or the test would write anywhere into the game.</summary>
    static void Switches()
    {
      string dll = Path.Combine(Temp, "zFastSaveLoad.dll"), map = Path.Combine(Temp, "zFastSaveLoad.map");
      var file = new byte[200];
      BitConverter.GetBytes(0x80).CopyTo(file, 0x3C);
      BitConverter.GetBytes(0x6B331F30).CopyTo(file, 0x88);
      File.WriteAllBytes(dll, file);
      Fails(".map", () => Plugin.Switches(dll));
      string Map(string stamp) => $" zFastSaveLoad\n\n Timestamp is {stamp} (Tue Dec 29 03:47:12 2026)\n\n Preferred load address is 10000000\n\n"
        + " 0003:00000100       ?g_optKeys@Gothic_II_Addon@@3QBQBDB 10041100     Plugin.obj\n 0003:00000200       ?g_optLetters@Gothic_II_Addon@@3QBDB 10041200     Plugin.obj\n"
        + " 0004:00000010       ?g_optMode@Gothic_II_Addon@@3PAHA 10050010     Plugin.obj\n 0004:00000110       ?g_optOn@Gothic_II_Addon@@3PA_NA 10050110     Plugin.obj\n";
      File.WriteAllText(map, Map("6b331f30"));
      Equal("41100,41200,50010,50110", Plugin.Switches(dll));
      File.WriteAllText(map, Map("6b331f31"));
      Fails("another build", () => Plugin.Switches(dll));
      Equal(false, Plugin.HasQuickload(dll));
      File.WriteAllBytes(dll, file.Concat(Encoding.ASCII.GetBytes("\0QuickloadMode\0")).ToArray());
      Equal(true, Plugin.HasQuickload(dll));
      Copy.PluginSettings.Add("FastKeepWorld=0");
      Equal(false, Plugin.HasQuickload(dll), "switched off with --set:");
      Copy.PluginSettings.Clear();
      Equal(false, Plugin.HasSign(dll));
      File.WriteAllBytes(dll, file.Concat(Encoding.ASCII.GetBytes("\0LoadNotice\0")).ToArray());
      Equal(true, Plugin.HasSign(dll));
    }

    static void PluginScripts()
    {
      Script Of(params string[] lines) { string file = Path.Combine(Temp, "one.txt"); File.WriteAllLines(file, lines); return new Script(file); }
      var one = Of("# load 5", "opts 1", "load 17", "save 14", "load 14", "rawsave 12", "load 3", "quit");
      Equal("17,3 False False True", $"{string.Join(",", one.Needs)} {one.Crashes} {one.ForArcholos} {one.Quits}");
      Equal("True True", $"{Of("load 17", "crash").Crashes} {Of("load 17", "level ARCHOLOS_SEWERS.ZEN X").ForArcholos}");
      Equal(true, Of("load 1", "level WORLD.ZEN X").ForGothic1);
      string folder = AppDomain.CurrentDomain.BaseDirectory + @"..\..\..\..\tests";
      foreach (string file in Directory.GetFiles(folder, "*.txt"))
      {
        var s = new Script(file);
        if (!s.Quits && !s.Crashes) throw new Wrong(s.Name + " never ends");
        if (!s.Needs.Any()) throw new Wrong(s.Name + " loads no savegame");
      }
    }

    static void Log()
    {
      const string Seen = "===== 2026-12-29 04:02:04  LOAD slot 15  [K-WR]  TOTAL 475.8 ms  =====";
      var fast = new LoadLog(new List<string> { Seen, "cleaned: put back=8 changed=3", "  restoring began 25.1 after the load did", "  view: EnterWorld 43.1 ms, renderer 2 ms", "  dialogs: list 1.1, 5 with functions 0.0, told 0.3 ms", "load slot=15 took 475.8 ms", "cleaned: of the next load" });
      Equal("True 475.8 0 0", $"{fast.Fast} {fast.Ms.ToString(System.Globalization.CultureInfo.InvariantCulture)} {fast.LeftToEngine.Length} {fast.Wrong.Length}");
      var engine = new LoadLog(new List<string> { Seen, "  view: EnterWorld 78.5 ms, the engine's way", "  dialogs: the engine reads them, 37.1 ms", "  variables: read by the engine in 13.0 ms", "  fires by the engine: 60.0 ms", "load slot=3 took 2301.6 ms", "WRONG fire X" });
      Equal("False True view,dialogs,variables,fires 1", $"{engine.Fast} {engine.Seen} {string.Join(",", engine.LeftToEngine)} {engine.Wrong.Length}");
      Equal(false, new LoadLog(new List<string> { Seen, "cleaned: x", "  the snapshot cannot be read back, the engine loads the savegame", "load slot=0 took 9 ms" }).Fast, "gave up half way:");
      Equal(false, new LoadLog(new List<string> { "cleaned: x" }).Fast, "a load that never ended:");
      Equal("False True", $"{fast.Screen} {new LoadLog(new List<string> { Seen, "       0.4 ms  @    1.0    oCGame::OpenLoadscreen " }).Screen}", "the loading screen of the engine:");
      string Lamps(int n, int near) => $"WRONG lamps baked only after a full load: {n} of 1021, the nearest {near} from the hero";
      Equal("True False True False", $"{LoadLog.Known(Lamps(40, 3001))} {LoadLog.Known(Lamps(41, 9000))} {LoadLog.Known(Lamps(3, 1678))} {LoadLog.Known("WRONG number: oCItem")}", "lamps:");
      const string Movable = "WRONG  movable objects of the renderer: 43973, wrong 0, not in the list 1";
      Equal("0 1 1", $"{new LoadLog(new List<string> { Movable, "cleaned: x" }).Wrong.Length} {new LoadLog(new List<string> { "cleaned: x", Movable }).Wrong.Length} {new LoadLog(new List<string> { Movable }).Wrong.Length}", "before and after the load:");
    }

    static void Settings()
    {
      string file = Path.Combine(Temp, "Gothic.ini");
      File.WriteAllText(file, "[GAME]\r\nplayLogoVideos=1\r\n; note\r\n[SOUND]\r\nsoundEnabled=0\r\n[ENGINE]\r\nsoundEnabled=7\r\n");
      Copy.Edit(file, "SOUND", "soundEnabled=1", "soundVolume=0");
      Copy.Edit(file, "NEW", "a=b");
      Copy.Edit(file, "ZFASTSAVELOAD", "FastHeap=0");
      Copy.Edit(file, "AFTER", "c=d");
      Copy.Drop(file, "ZFASTSAVELOAD");
      Equal("[GAME]|playLogoVideos=1|; note|[SOUND]|soundVolume=0|soundEnabled=1|[ENGINE]|soundEnabled=7|[NEW]|a=b|[AFTER]|c=d", string.Join("|", File.ReadAllLines(file)));
    }

    static void OtherGame()
    {
      string game = Path.Combine(Temp, "game"), copy = Path.Combine(Temp, "copy");
      Directory.CreateDirectory(game + @"\System");
      Fails("No System", () => Copy.Prepare(game, copy, new List<string>(), new List<string>()));
      File.WriteAllText(game + @"\System\Gothic2.exe", "another version");
      Fails("another version", () => Copy.Prepare(game, copy, new List<string>(), new List<string>()));
      Equal(false, Directory.Exists(copy));
      Fails("left alone", () => new Copy(game));
    }

    static void Bags()
    {
      bool Drained(string engine, string ours, params string[] engines) => Verdict.Drained(new Change { Field = "inventoryPacked", Before = engine, After = ours }, engines);
      Equal(true, Drained("PAN:1,KNIFE:2", "PAN:1,KNIFE:1", "2:@npc/KNIFE;ROBE1:@npc/ROBE"), "the engine loses knives as well:");
      Equal(false, Drained("PAN:1,KNIFE:2", "PAN:1,KNIFE:1"), "the engine agrees with itself:");
      Equal(false, Drained("PAN:1,KNIFE:2", "KNIFE:1", "2:@npc/KNIFE;ROBE1:@npc/ROBE"), "something else is gone too:");
      Equal(false, Drained("PAN:1,KNIFE:9", "PAN:1", "2:@npc/KNIFE;ROBE1:@npc/ROBE"), "all of them gone:");
    }

    static void Scenarios()
    {
      Equal(Scenario.All.Length + Check.Others.Count, Scenario.All.Select(s => s.Name).Union(Check.Others.Keys).Count(), "names");
      var orders = new[] { "beam", "run", "wait", "level", "time", "save", "load", "talks", "talk", "skip", "mess", "death", "name", "chaos", "lamps", "arm", "cast", "swim", "usemob", "keys", "newgame", "flames", "wake", "doze", "knock" };
      foreach (bool archolos in new[] { true, false })
        foreach (var s in Scenario.All)
          foreach (string step in s.Before.Concat(s.Play.SelectMany(p => p)))
            if (!orders.Contains(Scenario.Place(archolos, step).Split(' ')[0])) throw new Wrong($"{s.Name}: \"{step}\" is no step");
      if (Scenario.Quick.Any(q => Scenario.All.All(s => s.Name != q))) throw new Wrong("--quick names a scenario that is not there");
    }

    static void Median()
    {
      Equal("0.50 s (0.40 to 9.00)", Times.Seconds(new List<double> { 9000, 400, 500 }));
      Equal("0.45 s (0.40 to 0.50)", Times.Seconds(new List<double> { 400, 500 }));
    }
  }
}
