using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;

namespace QuickTest
{
  /// <summary>One of tests\*.txt. SelfTest.cpp in the plugin plays it.</summary>
  sealed class Script
  {
    // Their result is a time or a profile, which somebody has to read. They run alone, at the speed of a real game.
    static readonly Regex Times = new Regex("^(ab_.*|bench.*|play_(off|on)|picture_.*|first_picture_off|stutter.*|rank|(io_|load_)?profile|f12_ab|levels_ab|keep|idle|memory_off)$");

    /// <summary>Savegames of one moment, by slot: written with the options off, and on. What the off ones do not agree on is chance.</summary>
    static readonly Dictionary<string, (int[] Off, int[] On)> Pairs = new Dictionary<string, (int[], int[])>
    {
      ["save_verify"] = (new[] { 13, 11 }, new[] { 14, 10 }), ["background"] = (new[] { 13, 11 }, new[] { 14 }), ["keep_state"] = (new[] { 10, 11 }, new[] { 12, 13 }),
      ["items_state"] = (new[] { 10, 11 }, new[] { 12, 13 }),
    };

    public readonly string Name, File;
    readonly List<string[]> orders;
    public Script(string file)
    {
      (Name, File) = (Path.GetFileNameWithoutExtension(file), Path.GetFullPath(file));
      orders = System.IO.File.ReadAllLines(file).Select(l => l.Trim()).Where(l => l != "" && l[0] != '#').Select(l => l.Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries)).ToList();
    }

    IEnumerable<string> Values(params string[] names) => orders.Where(o => names.Contains(o[0]) && o.Length > 1).Select(o => o[1]);
    public bool Measures => Times.IsMatch(Name);
    public bool Crashes => orders.Any(o => o[0] == "crash" || o[0] == "crashthread");
    public bool Quits => orders.Any(o => o[0] == "quit");
    public bool ForGothic1 => Name.EndsWith("_g1") || Values("level").Any(w => w == "WORLD.ZEN" || w == "FREEMINE.ZEN");
    // The game crashes from that with every option off as well, 0x4A437C
    public bool SavesOverItself => Name == "loaded_state";
    public bool ForArcholos => Values("level", "beam", "sound").Any();
    public (int[] Off, int[] On)? Pair => Pairs.TryGetValue(Name, out var pair) ? pair : ((int[], int[])?)null;

    /// <summary>The slots that have to be there before: loaded, and not written by the script earlier.</summary>
    public IEnumerable<int> Needs
    {
      get
      {
        var written = new HashSet<string>();
        foreach (var o in orders.Where(o => o.Length > 1))
          if (o[0] == "load" && !written.Contains(o[1])) yield return int.Parse(o[1]);
          else if (o[0] == "save" || o[0] == "rawsave") written.Add(o[1]);
      }
    }
  }

  /// <summary>quicktest script: the scripts of tests\ in the hidden copies, each once, in every copy that is free. No savegame of a player is near.</summary>
  static class Scripts
  {
    const int Silence = 300, Longest = 90 * 60;   // seconds without a new line in the log, and for a whole script

    public static int Run(List<Copy> copies, string plugin, string wanted, string folder, List<string> names)
    {
      if (plugin == null) throw new Failure("The plugin itself plays the scripts, so \"--plugin none\" cannot run them");
      var all = Directory.GetFiles(folder, "*.txt").OrderBy(f => f, StringComparer.OrdinalIgnoreCase).Select(f => new Script(f)).ToList();
      foreach (string name in names.Where(n => n != "all"))
        if (File.Exists(name)) all.Add(new Script(name));
        else if (all.All(s => s.Name != name)) throw new Failure($"No script \"{name}\". There are: {string.Join(", ", all.Select(s => s.Name))}");
      var these = all.Where(s => names.Contains("all") || names.Contains(s.Name) || names.Any(n => File.Exists(n) && Path.GetFullPath(n) == s.File)).ToList();
      if (these.Count == 0) throw new Failure("Which script? \"all\", or some of: " + string.Join(", ", all.Select(s => s.Name)));

      var clock = Stopwatch.StartNew();
      var reports = copies.ToDictionary(c => c, c => { Directory.CreateDirectory(c.Own + @"\results"); return new Report(c.Own + @"\results\scripts.txt"); });
      var waiting = new List<Script>();
      foreach (var s in these)
      {
        string why = s.ForGothic1 ? "left out: it is for Gothic I, and quicktest has no copies of that game. Run it with tools\\selftest.ps1"
          : s.SavesOverItself ? "left out: it saves over the slot that it loads, in the frame of a load, and the game crashes from that with every option off as well"
          : !copies.Any(c => Fits(c, s)) ? "left out: it plays in Archolos, and there is no copy of that game here" : null;
        if (why == null) waiting.Add(s); else { reports[copies[0]].Line(""); reports[copies[0]].Skip(s.Name, why); }
      }
      reports[copies[0]].Print();

      Script Next(Copy copy, bool measures)
      {
        lock (waiting)
        {
          // A copy of Gothic II first takes what fits there as well, so that Archolos has time for the others.
          var next = waiting.Where(s => s.Measures == measures && Fits(copy, s)).OrderBy(s => s.ForArcholos != copy.IsArcholos).FirstOrDefault();
          waiting.Remove(next);
          return next;
        }
      }
      void Work(Copy copy, bool measures) { while (Next(copy, measures) is Script s) Attempt(copy, s, plugin, wanted ?? copy.Renderers[0], reports[copy]); }
      var runs = copies.ConvertAll(c => Task.Factory.StartNew(() => Work(c, false), TaskCreationOptions.LongRunning));
      try { Task.WaitAll(runs.ToArray()); }
      catch (AggregateException e) { throw e.InnerException; }
      Game.Measuring = true;
      foreach (var copy in copies.OrderBy(c => !c.IsArcholos)) Work(copy, true);

      int good = reports.Values.Sum(r => r.Good), faults = reports.Values.Sum(r => r.Faults);
      Console.WriteLine($"\n{(faults == 0 && good > 0 ? "PASSED" : "FAILED")}: {good} scripts fine, {faults} faults, {clock.Elapsed.TotalMinutes:0} min. The logs are in {string.Join(" and ", copies.Select(c => c.Own + @"\results\script-*"))}");
      return faults == 0 && good > 0 ? 0 : 1;
    }

    static bool Fits(Copy copy, Script s) => !s.ForGothic1 && (copy.IsArcholos || !s.ForArcholos) && copy.Starts.Contains(First(copy));
    static string First(Copy copy) => copy.IsArcholos ? "ARCHOLOS_MAINLAND" : "NEWWORLD";

    static void Attempt(Copy copy, Script s, string plugin, string renderer, Report report)
    {
      string folder = $@"{copy.Own}\results\script-{s.Name}";
      Again:
      Game.WaitWhilePlaying();
      Console.Error.WriteLine($"... {DateTime.Now:HH:mm} {copy.Name}: script {s.Name}");
      if (Directory.Exists(folder)) Directory.Delete(folder, true);
      Directory.CreateDirectory(folder);
      var clock = Stopwatch.StartNew();
      var faults = new List<string>();
      try
      {
        foreach (string slot in Directory.GetDirectories(copy.Saves).Where(d => !d.EndsWith(@"\current"))) Directory.Delete(slot, true);
        foreach (int slot in s.Needs.Distinct()) Copy.CopyFolder(copy.Start(First(copy)), copy.Slot(slot));
        Play(copy, s, plugin, renderer, folder, faults);
      }
      catch (Playing) { goto Again; }
      catch (Exception e) when (e is Failure || e is IOException || e is UnauthorizedAccessException) { faults.Add(e.Message); }
      report.Line($"\n{copy.Name}, {renderer}, script {s.Name}");
      foreach (string fault in faults.Take(12)) report.Fault(s.Name, fault);
      if (faults.Count == 0)
        if (s.Measures) report.Line($"  time  {s.Name}: it measures, so read the times in {folder}\\zFastSaveLoad.log");
        else report.Ok(s.Name, s.Crashes ? "it crashed as it should, with a report" : Counted(folder));
      report.Line($"        {clock.Elapsed.TotalMinutes:0.0} min");
      report.Print();
    }

    static string Counted(string folder)
    {
      var sessions = Session.In(Lines(folder + @"\zFastSaveLoad.log"));
      return string.Join(", ", sessions.GroupBy(x => x.Kind).Select(g => $"{g.Count()} {g.Key}")) + $", {sessions.SelectMany(x => x.Worked).Distinct().Count()} options at work";
    }

    static List<string> Lines(string log) => Game.ReadShared(log).ConvertAll(LoadLog.Plain);

    static void Play(Copy copy, Script s, string plugin, string renderer, string folder, List<string> faults)
    {
      using (var game = Game.Hidden(copy, plugin, renderer, s.File))
        try
        {
          var (silent, whole) = (Stopwatch.StartNew(), Stopwatch.StartNew());
          for (long length = 0; !game.Wait(1000);)
          {
            Game.StopIfPlaying();
            long now = File.Exists(copy.Log) ? new FileInfo(copy.Log).Length : 0;
            if (now != length) { length = now; silent.Restart(); }
            if (game.MessageBox() is string text)
            {
              if (!s.Crashes) faults.Add("the game opened a message box: " + Verdict.Cut(text, 200));
              game.Kill();
            }
            // The window of a crash waits for a click, and by then the report is there.
            else if (copy.CrashReports.Any(f => f.EndsWith(".txt")) && silent.Elapsed.TotalSeconds > 8) game.Kill();
            else if (silent.Elapsed.TotalSeconds > Silence || whole.Elapsed.TotalSeconds > Longest)
            {
              game.Dump(folder + @"\hang.dmp");
              game.Kill();
              faults.Add($"the game stands still: nothing new in the log for {silent.Elapsed.TotalSeconds:0} s, see hang.dmp");
            }
          }
          int code = game.ExitCode ?? -1;
          game.WaitForAll(40000);
          Judge(copy, s, folder, code, faults);
        }
        finally
        {
          foreach (string file in new[] { copy.Log, copy.System + @"\zFastSaveLoad\metrics.csv" }.Concat(copy.CrashReports).Where(File.Exists)) File.Copy(file, folder + "\\" + Path.GetFileName(file), true);
          string scripts = copy.System + @"\zFastSaveLoad\scripts";
          if (Directory.Exists(scripts)) { if (Directory.Exists(folder + @"\scripts")) Directory.Delete(folder + @"\scripts", true); Copy.CopyFolder(scripts, folder + @"\scripts"); Directory.Delete(scripts, true); }
          foreach (string slot in Directory.GetDirectories(copy.Saves).Where(d => !d.EndsWith(@"\current"))) Copy.CopyFolder(slot, folder + @"\saves\" + Path.GetFileName(slot));
        }
    }

    static void Judge(Copy copy, Script s, string folder, int code, List<string> faults)
    {
      var lines = Lines(copy.Log);
      string report = copy.CrashReports.Where(f => f.EndsWith(".txt")).Select(Path.GetFileName).FirstOrDefault(), crash = lines.FirstOrDefault(l => l.StartsWith("!!! CRASH")) ?? report;
      if (!lines.Any(l => l.StartsWith("SELFTEST script "))) { faults.Add("the plugin never read the script, so nothing was tested"); return; }
      if (!Session.In(lines).Any(x => x.Kind == "LOAD")) faults.Add("no savegame was loaded, so nothing was tested");
      if (s.Crashes)
      {
        if (report == null) faults.Add("the script makes the game crash, and there is no report of it");
        return;
      }
      if (crash != null) faults.Add($"the game crashed: {crash}, see {report}");
      else if (s.Quits && !lines.Any(l => l.StartsWith("SELFTEST quit"))) faults.Add("the game ended before the script did");
      else if (code != 0 && faults.Count == 0) faults.Add($"the game left with code {code}");
      if (lines.Any(l => l.StartsWith("SELFTEST unknown command"))) faults.Add("the script has a command that this plugin does not know");
      faults.AddRange(LoadLog.WrongIn(lines).Select(l => "the plugin says: " + Verdict.Cut(l, 220)));
      if (faults.Count == 0 && s.Pair is var (off, on)) Compare(copy, folder, off, on, faults);
    }

    /// <summary>Instead of the tools that compare two of these files: the comparison of quicktest, field by field.</summary>
    static void Compare(Copy copy, string folder, int[] off, int[] on, List<string> faults)
    {
      Func<Snapshot> Open(int slot) => () => new Savegame(copy.Slot(slot), false).Content;
      foreach (int slot in off.Concat(on)) if (!File.Exists(copy.Slot(slot) + @"\SAVEDAT.SAV")) { faults.Add($"slot {slot} is empty, so there is nothing to compare"); return; }
      var verdict = Verdict.Of(off.Select(Open).ToArray(), on.Select(Open).ToArray(), kept: on.Select(_ => false).ToArray());
      using (var to = new StreamWriter(folder + @"\verdict.txt")) verdict.Write(to);
      if (verdict.Count > 0) faults.Add($"the savegames of slots {string.Join(", ", on)} differ from those with the options off in {verdict.Count} places, see {folder}\\verdict.txt");
    }
  }
}
