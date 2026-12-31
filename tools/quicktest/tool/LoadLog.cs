using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>One load, save or level change in zFastSaveLoad.log: "===== time  SAVE slot 3  [K-WR...]  TOTAL 12.3 ms ... =====" and the lines below it.</summary>
  sealed class Session
  {
    static readonly Regex Head = new Regex(@"^===== \S+ \S+  (LOAD|SAVE|LEVEL|NEW)(?: slot (-?\d+))?(.*?)  \[(.*?)\]  TOTAL ([\d.]+) ms");
    static readonly Regex Bad = new Regex(@"([^\s:][^:=]*?:[^:]*?)?\b(BAD|badpos|failed)=(\d+)");

    /// <summary>What shows that an option did something: its key in Gothic.ini and a number in the log.</summary>
    static readonly (string Key, Regex Number)[] Proofs = new[]
    {
      ("FastFileRead", @"read: served=(\d+)"), ("FastLineRead", @"lines: fast=(\d+)"), ("FastStringMap", @"string map: fast=(\d+)"), ("FastInfoSort", @"fast rebuilds=(\d+)"),
      ("FastRayCacheList", @"ray caches=(\d+)"), ("FastGroundTraces", @"ground traces: remembered=(\d+)"), ("FastInventoryLoad", @"inventory items: fast=(\d+)"),
      ("FastLightCache", @"light cache: skipped=(\d+)"), ("FastProtect", @"protect calls: skipped=(\d+)"), ("FastLightPolys", @"light polygons: remembered=(\d+)"),
      ("FastWaypointLoad", @"waypoints: count=\d+ order=\w+ fast=(\d+)"), ("FastRayTree", @"ray trees: fast=(\d+)"), ("FastHeap", @"small blocks: (\d+)"),
      ("FastFileExists", @"file lookups: fast=(\d+)"), ("FastZoneSort", @"zone sorts: (\d+)"), ("FastBufferRead", @"buffer: lines=(\d+)"), ("FastVarReset", @"variable resets: (\d+)"),
      ("FastAniSearch", @"animation searches: (\d+)"), ("FastWords", @"words: (\d+)"), ("FastNpcDelete", @"NPCs left asleep: (\d+)"), ("FastRoutines", @"routines: fast=(\d+)"),
      ("FastBufferWrite", @"buffer writes: (\d+)"), ("FastLogSave", @"log entries: fast=(\d+)"), ("FastMeshLookup", @"meshes known: (\d+)"), ("FastSaveCopy", @"copies skipped: (\d+)"),
      ("FastFireSave", @"fires kept: (\d+)"), ("FastLoadCopy", @"copied by another thread: (\d+)"), ("FastMonitorLookup", @"monitor lookups: fast=(\d+)"),
      ("FastSkip", @"blocks left out: (\d+)"), ("FastClassLookup", @"class lookups: fast=(\d+)"), ("FastSymbolLookup", @"symbol lookups: fast=(\d+)"), ("FastListRemove", @"list removals: fast=(\d+)"),
      ("FastKeepObjects", @"objects kept: (\d+)"), ("FastItemScripts", @"item scripts: run=\d+ copied=(\d+)"), ("FastScriptHooks", @"script hooks without the script machine: (\d+)"),
      ("SaveWhilePlaying", @"(zFastSaveLoad::CloneProcess)"), ("KeepResources", @"kept resources: (\d+)"),
    }.Select(p => (p.Item1, new Regex(p.Item2))).ToArray();
    public static IEnumerable<string> Keys => Proofs.Select(p => p.Key);

    public string Kind, Options;
    public int Slot = -1;
    public bool InClone;
    public double Ms;
    public readonly List<string> Lines = new List<string>();

    /// <summary>With every option off the log shows a dash for each.</summary>
    public bool On => Options.Any(char.IsLetter);
    public bool Cloned => Lines.Any(l => l.Contains("zFastSaveLoad::CloneProcess"));

    /// <summary>The options that did something here.</summary>
    public IEnumerable<string> Worked => Proofs.Where(p => Lines.Select(l => p.Number.Match(l)).Any(m => m.Success && m.Groups[1].Value.Trim('0') != "")).Select(p => p.Key);

    /// <summary>Results that the plugin itself found to be other ones than the engine's (option = 3), or that broke.</summary>
    public IEnumerable<string> Wrong => Lines.SelectMany(l => Bad.Matches(l).Cast<Match>()).Where(m => m.Groups[3].Value.Trim('0') != "").Select(m => $"{Kind} slot {Slot}: {m.Value.Trim()}");

    public static List<Session> In(IEnumerable<string> lines)
    {
      var all = new List<Session>();
      bool inside = false;
      foreach (string line in lines)
      {
        var head = Head.Match(line);
        if (head.Success)
          all.Add(new Session
          {
            Kind = head.Groups[1].Value, Slot = head.Groups[2].Success ? int.Parse(head.Groups[2].Value) : -1, InClone = head.Groups[3].Value.Contains("in the background"),
            Options = Regex.Replace(head.Groups[4].Value, @"\+verify$", ""), Ms = double.Parse(head.Groups[5].Value, CultureInfo.InvariantCulture),
          });
        inside = head.Success || inside && line.StartsWith("  ");
        if (inside && !head.Success) all.Last().Lines.Add(line);
      }
      return all;
    }
  }

  /// <summary>What the plugin wrote about one load. A test counts only if its shortcuts really ran.</summary>
  sealed class LoadLog
  {
    static readonly Regex Took = new Regex(@"^load slot=(-?\d+) took ([\d.]+) ms");
    static readonly Regex Renewed = new Regex(@"^slot \d+ read from its file: \d+ objects, about (\d+) of them new");
    // A part of the Quickload leaves its work to the engine. That is right, but then nothing was tested.
    static readonly Regex Left = new Regex(@"^\s+(\w+):?.*(the engine reads|read by the engine|by the engine:|the engine's way|the engine plays)");

    // A lamp that a script changed comes back as a new object, which is not in the bake of GD3D11. Near the hero it shines like any other light, and
    // the renderer looks every 120 frames for lamps that are gone and bakes again. "chaos" changes 40 of them, playing none.
    static readonly Regex Lamps = new Regex(@"^WRONG lamps baked only after a full load: (\d+) of \d+, the nearest \d+ from the hero");

    // GD3D11 lists an object only once it moves, so one that a script made movable is missing. The check after the load counts.
    static readonly Regex Early = new Regex(@"^WRONG\s+movable objects of the renderer: \d+, wrong 0,");

    static readonly Regex TooMuch = new Regex(@"too much has changed, (\d+) of (\d+) ");

    // About the run before, or about a computer that is full. Neither is a result of the plugin.
    static readonly Regex Harmless = new Regex(@"^!!! (The previous run|low memory)");

    public readonly Session Load;             // null: the plugin did not see it
    public readonly bool Kept, GaveUp;        // the living world stayed; the engine had to load after all
    public readonly bool AtLimit;             // not far above the part of the world that the Quickload still puts back, 1 of 24
    public readonly double Ms;
    public readonly int New;                  // objects that the world did not have like this
    public readonly string[] LeftToEngine, Wrong;
    public readonly bool Screen;              // the plugin left the loading screen to the engine: with its sign the function is not called
    public bool Seen => Load != null;
    /// <summary>The Quickload that keeps the world did it.</summary>
    public bool Fast => Seen && Kept && !GaveUp;
    /// <summary>Its rule for the loading screen: none for a load that takes about half a second.</summary>
    public bool Brief => Fast && New <= 500 && !LeftToEngine.Contains("dialogs");

    public LoadLog(List<string> lines)
    {
      Screen = lines.Any(l => l.Contains("oCGame::OpenLoadscreen"));
      Load = Session.In(lines).LastOrDefault(s => s.Kind == "LOAD");
      var took = lines.Select(l => Took.Match(l)).FirstOrDefault(m => m.Success);
      Ms = took != null ? double.Parse(took.Groups[2].Value, CultureInfo.InvariantCulture) : Load?.Ms ?? 0;
      var load = lines.TakeWhile(l => !Took.IsMatch(l)).ToList();
      New = load.Select(l => Renewed.Match(l)).Where(m => m.Success).Select(m => int.Parse(m.Groups[1].Value)).FirstOrDefault();
      Kept = load.Any(l => l.StartsWith("cleaned:"));
      AtLimit = load.Select(l => TooMuch.Match(l)).Any(m => m.Success && int.Parse(m.Groups[1].Value) * 15 < int.Parse(m.Groups[2].Value));
      GaveUp = load.Any(l => l.Contains("cannot be read back"));
      LeftToEngine = load.Select(l => Left.Match(l)).Where(m => m.Success).Select(m => m.Groups[1].Value).Distinct().ToArray();
      int cleaned = lines.FindIndex(l => l.StartsWith("cleaned:"));
      Wrong = WrongIn(lines.Where((l, i) => i > cleaned || !Early.IsMatch(l)).ToList());
    }

    /// <summary>No more lamps than "chaos" changes.</summary>
    public static bool Known(string wrong) => Lamps.Match(wrong) is var m && m.Success && int.Parse(m.Groups[1].Value) <= 40;

    /// <summary>Whatever the plugin complains about: lines with "!!!" or "WRONG", and numbers of wrong results.</summary>
    public static string[] WrongIn(List<string> lines) =>
      lines.Where(l => l.Contains("WRONG") || l.StartsWith("!!!") && !Harmless.IsMatch(l)).Select(l => l.Trim()).Concat(Session.In(lines).SelectMany(s => s.Wrong)).ToArray();

    static readonly Regex Clock = new Regex(@"^\d\d:\d\d:\d\d  ");
    /// <summary>A line without the time in front of it.</summary>
    public static string Plain(string line) => Clock.Replace(line, "");
  }
}
