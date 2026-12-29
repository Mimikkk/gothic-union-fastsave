using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading.Tasks;

namespace QuickTest
{
  static class Program
  {
    const string Help = @"Does the plugin load and save the same game as the engine alone? Tested in hidden copies of Gothic II and Archolos.

  quicktest prepare <folder of the game> <new folder> [--save <folder of a savegame>]... [--add <folder>]...
      Makes a copy to test in. The game itself is only read. Large files are shared with it (hard links) when both are on one disk.
      --save  start from these savegames instead of the newest one of every map
      --add   puts the System, Data and _work folders of another folder on top, such as Union or GD3D11
      --later leaves the first start of the copy to its first test, so that no game runs now
  quicktest check [--quick] [scenario]...
      Everything, before a release. --quick takes only the first scenario and a few short tests. ""check x"" lists the names.
      --again only compares what the last run left behind, without the game: for work on the rules.
  quicktest script all | <name>...
      The scripts of tests\ in the hidden copies instead of your own game, several at once: a crash, a hang, ""!!!"" and ""BAD="" in the log
      are faults. Those that measure times run alone in the end, and you read their logs. tools\selftest.ps1 runs one in your own game.
  quicktest time [number of loads]
      A table: the game alone against the plugin. Close everything else first.
  quicktest compare <a> <b>
      Two savegames (folders of slots) or two dumps of the game's state.
  quicktest try <step>...
      Plays the steps of a scenario that is not written yet (Scenarios.cs), such as: market save 'wait 5' load 'dump a'
  quicktest text <savegame>
      What the comparison sees of a savegame, one object in a line.

For check, script, time and try:
  --plugin <file>       another zFastSaveLoad.dll than build\zFastSaveLoad.dll, with its .map next to it. ""none"": the game against itself
  --set KEY=VALUE       a setting for [ZFASTSAVELOAD] in Gothic.ini, such as FastHeap=0. All others have their defaults
  --copy <folder>       only this copy instead of all that were prepared
  --renderer <name>     none (the game's own), D3D11 or D3D12

Exit code 0: everything passed. tools\quicktest\quicktest.ini knows the copies; ""ignore=<folder>"" there names folders with copies of other
tools, whose games do not count as somebody playing.";

    static readonly string Here = AppDomain.CurrentDomain.BaseDirectory, Settings = Path.GetFullPath(Here + @"..\quicktest.ini");

    static List<FileStream> turns;   // a field, or the garbage collector gives the copies back

    static int Main(string[] args)
    {
      var options = new Dictionary<string, List<string>>();
      var rest = new List<string>();
      for (int i = 1; i < args.Length; i++)
      {
        if (!args[i].StartsWith("--")) { rest.Add(args[i]); continue; }
        if (!options.TryGetValue(args[i], out var values)) options[args[i]] = values = new List<string>();
        if (args[i] != "--quick" && args[i] != "--again" && args[i] != "--later" && i + 1 < args.Length) values.Add(args[++i]);
      }
      List<string> All(string name) => options.TryGetValue(name, out var values) ? values : new List<string>();
      var settings = File.Exists(Settings) ? File.ReadAllLines(Settings).Select(l => l.Split(new[] { '=' }, 2)).Where(p => p.Length == 2).ToLookup(p => p[0].Trim(), p => p[1].Trim()) : new string[0][].ToLookup(p => "", p => "");
      Game.Ignored.AddRange(settings["ignore"]);
      try
      {
        switch (args.FirstOrDefault())
        {
          case "prepare" when rest.Count == 2:
            var made = Copy.Prepare(rest[0], rest[1], All("--save"), All("--add"));
            if (options.ContainsKey("--later")) File.WriteAllText(made.Unsettled, ""); else Game.Settle(made);
            File.AppendAllText(Settings, "copy=" + made.Root + Environment.NewLine);
            Console.WriteLine($"Ready: {made.Root}, starts from {string.Join(", ", made.Starts)}, renderers {string.Join(", ", made.Renderers)}");
            return 0;
          case "check": case "script": case "time": case "try":
            // Before anything else: "check x" only lists the names.
            if (args[0] == "check" && rest.FirstOrDefault(n => Scenario.All.All(s => s.Name != n) && !QuickTest.Check.Others.ContainsKey(n)) is string unknown)
              throw new Failure($"No scenario \"{unknown}\". There are: {string.Join(", ", Scenario.All.Select(s => s.Name).Concat(QuickTest.Check.Others.Keys))}");
            string plugin = All("--plugin").FirstOrDefault() ?? Path.GetFullPath(Here + @"..\..\..\build\zFastSaveLoad.dll");
            if (plugin == "none") plugin = null;
            else if (!File.Exists(plugin)) throw new Failure("No plugin to test: " + plugin + ". Build it first, see README.md");
            Copy.PluginSettings.AddRange(All("--set"));
            var copies = (All("--copy").Count > 0 ? All("--copy") : settings["copy"].ToList()).ConvertAll(c => new Copy(c));
            if (copies.Count == 0) throw new Failure("No copy to test in. Make one with \"quicktest prepare\"");
            string renderer = All("--renderer").FirstOrDefault();
            if (!options.ContainsKey("--again")) turns = copies.ConvertAll(Game.Turn);
            foreach (var copy in copies.Where(c => !options.ContainsKey("--again") && File.Exists(c.Unsettled))) { Game.Settle(copy); File.Delete(copy.Unsettled); }
            if (args[0] == "try") { new Check(copies[0], plugin, renderer ?? copies[0].Renderers[0], new Report(copies[0].Own + @"\try.txt"), true).Try(rest); return 0; }
            if (args[0] == "script") return Scripts.Run(copies, plugin, renderer, Path.GetFullPath(Here + @"..\..\..\tests"), rest);
            return args[0] == "time" ? Times.Measure(copies, plugin, renderer, rest.Count > 0 ? int.Parse(rest[0]) : 9)
              : Check(copies, plugin, renderer, options.ContainsKey("--quick"), options.ContainsKey("--again"), rest);
          case "text" when rest.Count == 1: foreach (string section in new[] { "list", "obj", "variable", "quest", "dialog", "data", "file", "picture" }) foreach (string line in new Savegame(rest[0]).Content.Lines(section)) Console.WriteLine(line); return 0;
          case "compare" when rest.Count == 2: return Compare(rest[0], rest[1]);
        }
        Console.WriteLine(Help);
        return 2;
      }
      catch (Exception e) when (e is Failure || e is IOException || e is UnauthorizedAccessException) { Console.Error.WriteLine(e.Message); return 1; }
    }

    static int Check(List<Copy> copies, string plugin, string renderer, bool quick, bool again, List<string> names)
    {
      var clock = Stopwatch.StartNew();
      Report All(Copy copy)
      {
        Directory.CreateDirectory(copy.Own + @"\results");
        var report = new Report(copy.Own + @"\results\summary.txt");
        report.Line($"{copy.Root}, {DateTime.Now:yyyy-MM-dd HH:mm}, {(plugin == null ? "the game against itself" : FileVersion(plugin))}{string.Concat(Copy.PluginSettings.Select(s => ", " + s))}");
        foreach (string on in renderer != null ? new[] { renderer } : quick ? copy.Renderers.Take(1) : copy.Renderers)
        {
          var check = new Check(copy, plugin, on, report, quick);
          // The other renderers share everything but the picture, so a few scenarios are enough there.
          var these = Scenario.All.Where(s => names.Count > 0 ? names.Contains(s.Name) : Scenario.Quick.Contains(s.Name) || !quick && (on == copy.Renderers[0] || s.Name == "travel")).ToList();
          if (again) { check.JudgeAgain(these); continue; }
          check.Run(these);
          // Quick: writing files is the same everywhere, so only with the game that starts faster.
          bool here = names.Count == 0 && on == copy.Renderers[0] && (!quick || copy == copies.OrderBy(c => c.IsArcholos).First());
          foreach (var other in QuickTest.Check.Others.Where(o => here && (!quick || QuickTest.Check.QuickOthers.Contains(o.Key)) || names.Contains(o.Key))) check.Other(other.Key);
          check.Options();
        }
        report.Print();
        return report;
      }
      var runs = copies.ConvertAll(c => Task.Factory.StartNew(() => All(c), TaskCreationOptions.LongRunning));
      try { Task.WaitAll(runs.ToArray()); }
      catch (AggregateException e) { throw e.InnerException; }
      var reports = runs.ConvertAll(r => r.Result);
      int faults = reports.Sum(r => r.Faults), good = reports.Sum(r => r.Good);
      Console.WriteLine($"\n{(faults == 0 && good > 0 ? "PASSED" : "FAILED")}: {good} checks fine, {faults} failed, {clock.Elapsed.TotalMinutes:0} min. The files are in {string.Join(" and ", copies.Select(c => c.Own + @"\results"))}");
      return faults == 0 && good > 0 ? 0 : 1;
    }

    static string FileVersion(string plugin) => $"{Path.GetFileName(plugin)} of {File.GetLastWriteTime(plugin):yyyy-MM-dd HH:mm}";

    static int Compare(string a, string b)
    {
      Func<Snapshot> Open(string path)
      {
        if (!Directory.Exists(path)) return () => Snapshot.Read(path);
        var savegame = new Savegame(path);
        Console.WriteLine(path + ": " + savegame.Summary);
        return () => savegame.Content;
      }
      var verdict = Verdict.Of(new[] { Open(a) }, new[] { Open(b) });
      verdict.Write(Console.Out, "first", "second");
      return verdict.Count == 0 ? 0 : 1;
    }
  }
}
