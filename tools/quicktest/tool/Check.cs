using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

namespace QuickTest
{
  /// <summary>What was checked and what came out, for the console and for summary.txt.</summary>
  sealed class Report
  {
    readonly string file;
    readonly StringBuilder waiting = new StringBuilder();
    public int Faults, Good;
    public Report(string file) { this.file = file; File.Delete(file); }

    public void Title(string text) => Line("\n" + text);
    public void Line(string text) { waiting.AppendLine(text); File.AppendAllText(file, text + "\n"); }

    /// <summary>One scenario at a time, because the copies are tested next to each other.</summary>
    public void Print()
    {
      lock (typeof(Report)) Console.Write(waiting);
      waiting.Clear();
    }

    public void Ok(string what, string found) { Good++; Line($"  ok    {what}: {found}"); }
    public void Skip(string what, string why) => Line($"  -     {what}: {why}");
    public void Fault(string what, string found) { Faults++; Line($"  FAIL  {what}: {found}"); }

    /// <summary>The verdict goes to a file as a whole, and the first differences to the console.</summary>
    public void Verdict(string what, Verdict verdict, string counted, string path)
    {
      using (var to = new StreamWriter(path)) verdict.Write(to);
      if (verdict.Count == 0) { Ok(what, counted + ", 0 differences"); return; }
      Fault(what, $"{counted}, {verdict.Count} differences, all of them in {path}");
      foreach (string line in File.ReadLines(path).Skip(1).Take(12)) Line("        " + QuickTest.Verdict.Cut(line, 230));
    }
  }

  /// <summary>
  /// The chain that every scenario goes through. A Quicksave against two that the engine wrote at the same moment, Quickloads against those of a
  /// game without the plugin, and the save after each of them.
  /// </summary>
  sealed partial class Check
  {
    const int Later = 5;    // another savegame, see Scenario.Other
    const int Again = 6;    // takes the savegame that is written right after a load
    const int Theirs = 8;   // and the two behind it: the savegames that a game without the plugin loads

    readonly Copy copy;
    readonly string plugin, renderer;   // plugin: null for the engine against itself, which shows what is chance
    readonly bool quickload, sign;      // the plugin has the Quickload that keeps the world, and a sign instead of the loading screen
    readonly bool quick;
    readonly Report report;
    readonly HashSet<string> worked = new HashSet<string>();   // options that were seen at work
    Game game;
    int round, seed;   // which of Between is next, and the last number for "chaos #"

    public Check(Copy copy, string plugin, string renderer, Report report, bool quick)
    {
      (this.copy, this.plugin, this.renderer, this.report, this.quick) = (copy, plugin, renderer, report, quick);
      (quickload, sign) = (Plugin.HasQuickload(plugin), Plugin.HasSign(plugin));
    }

    string Results(string name) => copy.Own + @"\results\" + name + "-" + renderer;

    /// <summary>Runs one after another; what goes wrong in one does not stop the next. Somebody who starts to play does.</summary>
    public void Attempt(string name, string what, Action<string> run, bool keep = false)
    {
      Game.WaitWhilePlaying();
      Console.Error.WriteLine($"... {DateTime.Now:HH:mm} {copy.Name}: {name}");
      report.Title($"{copy.Name}, {(renderer == "none" ? "without GD3D11" : renderer)}, {name}: {what}");
      string folder = Results(name);
      Again:
      if (Directory.Exists(folder)) Directory.Delete(folder, true);
      Directory.CreateDirectory(folder);
      foreach (string slot in Directory.GetDirectories(copy.Saves).Where(d => !d.EndsWith(@"\current"))) Directory.Delete(slot, true);
      var clock = Stopwatch.StartNew();
      int before = report.Faults;
      bool played = false;
      try { run(folder); }
      catch (Playing) { played = true; }
      catch (Exception e) when (e is Failure || e is IOException || e is UnauthorizedAccessException) { report.Fault(name, e.Message); }
      catch (AggregateException e) when (e.GetBaseException() is Failure f) { report.Fault(name, f.Message); }
      finally
      {
        foreach (string note in game?.Notes ?? new List<string>()) report.Line("  note  " + note);
        game?.Dispose();
        game = null;
      }
      if (played)
      {
        report.Line("  note  somebody played meanwhile, so this scenario begins again");
        Game.WaitWhilePlaying();
        goto Again;
      }
      if (report.Faults == before && !keep) Forget(folder);
      report.Line($"        {clock.Elapsed.TotalMinutes:0.0} min");
      report.Print();
    }

    /// <summary>Dumps are large, and nobody reads the good ones.</summary>
    static void Forget(string folder) { foreach (string dump in Directory.GetFiles(folder, "state-*.txt")) File.Delete(dump); }

    // ---- Steps

    void Play(IEnumerable<string> steps) { foreach (string step in steps) Step(step); }

    void Step(string step)
    {
      string order = Scenario.Place(copy.IsArcholos, step);
      if (order.Contains("#")) order = order.Replace("#", (++seed).ToString());
      string[] p = order.Split(new[] { ' ' }, 2);
      switch (p[0])
      {
        case "beam": game.Beam(p[1]); break;
        case "run": game.Run(int.Parse(p[1])); break;
        case "wait": game.Wait(Game.Number(p[1])); break;
        case "level": game.Level(p[1].Split(',')[0], p[1].Split(',')[1]); break;
        case "time": game.Ask(order); game.Wait(2); break;
        case "save": game.Quicksave(); break;
        case "load":   // "load engine": without the help of the plugin
          if (p.Length > 1) game.Ask("mode 0 0");
          game.Quickload(game.Ask("where")["saved"]);
          if (p.Length > 1) game.Ask("mode 1 0");
          break;
        case "talks": Talks(int.Parse(p[1])); break;
        case "name":   // right before a load: the next hour changes it again
          if (game.Ask(order)["named"] == "0") throw new Failure("nobody sleeps here, so nobody can hold the hero");
          break;
        case "chaos":
          if (game.Ask(order)["silent"] == "0") report.Line("  note  no fire burned, so none lost its sound");
          game.Wait(2);
          break;
        default: game.Ask(order); game.Wait(p[0] == "keys" || p[0] == "talk" ? 0 : 2); break;
      }
    }

    /// <summary>Steps of a scenario that is not written yet. "dump x" writes the state of the game to state-x.txt, "put 11 C:older" brings a savegame before the game starts.</summary>
    public void Try(IEnumerable<string> steps) => Attempt("try", string.Join(", ", steps), folder =>
    {
      foreach (string[] put in steps.Where(s => s.StartsWith("put ")).Select(s => s.Split(new[] { ' ' }, 3))) Copy.CopyFolder(put[2], copy.Slot(int.Parse(put[1])));
      game = Game.Start(copy, plugin, renderer, First, folder);
      foreach (string step in steps.Where(s => !s.StartsWith("put ")))
      {
        Step(step.StartsWith("dump ") ? "dump state-" + step.Substring(5) : step);
        Console.WriteLine($"{step}: {string.Join(" ", game.Ask("where").Select(p => p.Key + "=" + p.Value))}");
      }
      game.Quit();
      report.Fault("try", "nothing was compared, the files are in " + folder);
    });

    /// <summary>Whole talks with the people around: each answer once, the last one, which leaves, in the end.</summary>
    void Talks(int people)
    {
      for (int who = 0, met = 0; met < people && who < 12; who++)
      {
        game.Ask("talk " + who);
        game.Wait(1);
        if (game.Ask("where")["talk"] == "1") met++;
        var clock = Stopwatch.StartNew();
        for (int picked = 0; game.Ask("where") is var now && now["talk"] == "1"; Thread.Sleep(200))
        {
          int choices = int.Parse(now["choices"]);
          if (clock.Elapsed.TotalSeconds > 90) throw new Failure($"the talk with person {who} did not end within 90 s, {picked} answers given, {choices} on the screen");
          if (clock.Elapsed.TotalSeconds > 45) { game.Ask("leave"); game.Wait(2); }   // some send the hero somewhere first
          else game.Ask(choices > 0 ? "answer " + (picked >= choices || clock.Elapsed.TotalSeconds > 25 ? 99 : ++picked) : "skip");
        }
      }
    }

    // ---- The chain

    /// <summary>Why this one cannot run here, or null.</summary>
    string Missing(Scenario s) =>
      s.OnlyQuickload && !quickload ? "left out: it tests the Quickload that keeps the world, and this plugin has none (no export QuickloadMode)"
      : !copy.Starts.Contains(s.Start ?? First) ? "left out: the copy has no savegame on the map " + s.Start + " to start from, see \"quicktest prepare\"" : null;

    public void Run(IEnumerable<Scenario> scenarios)
    {
      const int each = 3;   // so many share a game without the plugin. More of them would fill the disk with dumps
      var these = scenarios.Where(s => (s.Start ?? First).StartsWith("ARCHOLOS") == copy.IsArcholos).ToList();
      foreach (var s in these.Where(s => Missing(s) != null)) { report.Title(s.Name); report.Skip(s.Name, Missing(s)); }
      these.RemoveAll(s => Missing(s) != null);
      for (int from = 0; from < these.Count; from += each)
      {
        var some = these.Skip(from).Take(each).ToList();
        foreach (var s in some) Attempt(s.Name, s.What, folder => Run(s, folder), true);
        some.RemoveAll(s => s.Engine == 0 || !Directory.Exists(Results(s.Name) + @"\saved-plugin") || !File.Exists(Results(s.Name) + @"\loads.txt"));
        if (some.Count == 0) continue;
        Alone(some, 1);
        Alone(some, 2);
        foreach (var s in some)
        {
          report.Title($"{copy.Name}, {renderer}, {s.Name}: against a game without the plugin");
          int before = report.Faults;
          try { Judge(s, Results(s.Name)); }
          catch (Failure e) { report.Fault(s.Name, e.Message); }
          if (report.Faults == before) Forget(Results(s.Name));
          report.Print();
        }
      }
    }

    void Run(Scenario s, string folder)
    {
      game = Game.Start(copy, plugin, renderer, s.Start ?? First, folder);
      seed = 0;   // "chaos #" is the same one in the games without the plugin
      game.Wait(2);
      Play(s.Before);
      game.Ask("mode 0 0; save 2; mode 1 0");   // the first save of a run changes a few things in the world itself
      var moment = Save(folder);
      if (s.Loaded) game.Ask($"mode 0 0; mode {s.Mode} 0; load {moment["saved"]}");   // mode 0 forgets the snapshot of the save
      var loads = new List<LoadLog>();
      for (int i = 0; i < s.Fast; i++)
      {
        game.Ask($"mode {s.Mode} 0");
        bool last = i == s.Fast - 1;
        loads.Add(Load(s, "fast" + (i + 1), i, last ? $"; saveafterload 1 {Again}" : "", moment));
        if (last) Wrong("the save right after it", LoadLog.WrongIn(WaitForSave(Again)));
      }
      Keep(folder, "again", ("plugin", Again));
      if (s.Quits)
      {
        game.Ask("mode 1 0; twins 3 4");
        int slot = game.Quicksave();
        game.Quit();
        Keep(folder, "left", ("engine1", 3), ("engine2", 4), ("plugin", slot));
      }
      else game.Quit();
      File.WriteAllLines(folder + @"\loads.txt", loads.Select(l => l.Fast ? "kept the world" : "loaded all"));
      if (plugin != null) report.Ok("played", $"{s.Fast} Quickloads, {loads.SelectMany(l => l.Load.Worked).Distinct().Count()} options at work");
      Files("Quicksave", folder, "saved", quickload);
      if (s.Quits) Files("Quicksave and leaving at once", folder, "left", quickload);
    }

    /// <summary>The same savegames in a game without the plugin, twice, because only what both games agree on is no chance. What the plugin wrote has to load there as well.</summary>
    void Alone(List<Scenario> some, int number) => Attempt("without-plugin" + number, "the savegames of " + string.Join(", ", some.Select(s => s.Name)), folder =>
    {
      // One slot for each: how long somebody played is read at the start of the game only.
      int Slot(Scenario s) => Theirs + some.IndexOf(s);
      void Put(Scenario s, string part) => Copy.CopyFolder($@"{Results(s.Name)}\saved-{part}", copy.Slot(Slot(s)));
      foreach (var s in some) foreach (string old in Directory.GetFiles(Results(s.Name), $"state-engine{number}*.txt").Concat(Directory.GetFiles(Results(s.Name), $"state-file{number}.txt"))) File.Delete(old);
      foreach (var s in some) Put(s, "plugin");   // the engine looks only at its start which slots there are
      game = Game.Start(copy, null, renderer, First, folder);
      foreach (var s in some)
      {
        void Look(string part, string name, int i, string then)
        {
          Play(s.Play[i % s.Play.Length]);
          if (s.Other) { game.Ask($"save {Later}"); game.Wait(2); Play(s.After); }
          Put(s, part);
          game.Ask($"dumpload state-one{then}; load {Slot(s)}");
          File.Move(folder + @"\state-one.txt", $@"{Results(s.Name)}\state-{name}.txt");
        }
        void Plugins()
        {
          int count = number == 1 && s.Fast >= Many ? s.Engine : s.Play.Length;   // after everything that comes before a load with the plugin
          for (int i = 0; i < count; i++) Look("plugin", $"engine{number}{(i == 0 ? "" : "-" + i)}", i, i == count - 1 ? $"; saveafterload 0 {Again}" : "");
          Keep(Results(s.Name), "again", ("engine" + number, Again));
        }
        void Engines() => Look("engine" + number, "file" + number, 0, "");
        seed = 0;
        // The other way round in the second game, so that being the first or the second load counts as chance.
        Put(s, "plugin");
        game.Ask("load " + Slot(s));
        if (number == 1) { Plugins(); Engines(); } else { Engines(); Plugins(); }
      }
      game.Quit();
    });

    /// <summary>Reads only what the games left behind.</summary>
    void Judge(Scenario s, string folder)
    {
      Func<Snapshot>[] States(string pattern) => Directory.GetFiles(folder, $"state-{pattern}.txt").OrderBy(f => f.Length).ThenBy(f => f, StringComparer.Ordinal).Select(f => (Func<Snapshot>)(() => Snapshot.Read(f))).ToArray();
      var (engine, fast, files) = (States("engine*"), Range(s.Fast, i => State(folder, "fast" + i)), States("file*"));
      if (engine.Length < 2 || files.Length < 2) { report.Fault(s.Name, "the games without the plugin left no states to compare with"); return; }
      bool[] kept = File.ReadAllLines(folder + @"\loads.txt").Select(l => l == "kept the world").ToArray();
      report.Verdict("Quickload", Verdict.Of(engine, fast, State(folder, "saved"), s.FirstVisit, kept: kept, more: files), $"{s.Fast} loads, each {Count(fast[0]())}", folder + @"\verdict-load.txt");
      Growth(States("engine1*"), fast);
      Files("the save right after it", folder, "again", kept.Last(), s.FirstVisit);
      // The state of the files alone: whatever the savegame of the plugin holds, the engine makes the same of it as of its own.
      report.Verdict("the savegame without the plugin", Verdict.Of(files, new[] { State(folder, "engine1"), State(folder, "engine2") }, State(folder, "saved"), kept: new[] { quickload, quickload }), Count(files[0]()), folder + @"\verdict-file.txt");
    }

    static Func<Snapshot>[] Range(int count, Func<int, Func<Snapshot>> each) => Enumerable.Range(1, count).Select(each).ToArray();
    static Func<Snapshot> State(string folder, string name) => () => Snapshot.Read($@"{folder}\state-{name}.txt");

    /// <summary>The last run once more, without the game: for work on the rules. Only runs with a fault still have everything.</summary>
    public void JudgeAgain(IEnumerable<Scenario> scenarios)
    {
      foreach (var s in scenarios.Where(s => Directory.Exists(Results(s.Name)) && Directory.GetFiles(Results(s.Name), "state-engine*").Length > 1))
      {
        report.Title($"{copy.Name}, {renderer}, {s.Name}");
        Files("Quicksave", Results(s.Name), "saved", quickload);
        if (Directory.Exists(Results(s.Name) + @"\left-plugin")) Files("Quicksave and leaving at once", Results(s.Name), "left", quickload);
        Judge(s, Results(s.Name));
      }
    }

    static string Count(Snapshot state)
    {
      int Living(string type) => state.Lines("living").Where(l => l.StartsWith("living\t" + type + "\t")).Select(l => int.Parse(l.Split('=').Last())).FirstOrDefault();
      return $"{Living("oCNpc")} characters, {Living("oCItem")} items, {state.Lines("sym").Count()} script variables, {state.Lines("info").Count()} dialogs";
    }

    /// <summary>A Quicksave with the key. Right before it the engine writes the same moment twice, and the two tell what is chance.</summary>
    Dictionary<string, string> Save(string folder)
    {
      game.Ask("twins 3 4; dumpsave state-saved");
      game.Log();
      int slot = game.Quicksave();
      var moment = game.Ask("where");
      var lines = WaitForSave(slot);
      if (plugin != null)
      {
        bool Written(int to, bool on) => Session.In(lines).Any(s => s.Kind == "SAVE" && s.Slot == to && s.On == on);
        if (!Written(3, false) || !Written(4, false)) throw new Failure("the options of the plugin were still on in a save that the engine has to write alone, so there is nothing to compare with");
        if (!Written(slot, true)) throw new Failure("the plugin did not see the Quicksave, or all of its options are off");
        foreach (var s in Session.In(lines).Where(s => s.Slot == slot)) worked.UnionWith(s.Worked);
        if (quickload && !lines.Any(l => l.StartsWith("in the background:"))) report.Fault("Quicksave", "the save was left to the engine, so this proves nothing, see zFastSaveLoad.log");
      }
      Wrong("Quicksave", LoadLog.WrongIn(lines));
      Keep(folder, "saved", ("engine1", 3), ("engine2", 4), ("plugin", slot));
      return moment;
    }

    /// <summary>Until the savegame is complete. SaveWhilePlaying writes it with a clone of the game and says in the log when that is done. Returns the log until then.</summary>
    List<string> WaitForSave(int slot)
    {
      game.Wait(.7);   // another thread of the plugin writes the log
      var lines = game.Log();
      bool Writing()
      {
        int began = game.History.FindLastIndex(l => l.StartsWith("=====") && l.Contains($"  SAVE slot {slot}  ["));
        bool Over(string line) => line.StartsWith($"save slot {slot} was written in the background") || line.StartsWith("!!! BackgroundSave");
        return began >= 0 && Session.In(game.History.Skip(began)).First().Cloned && !game.History.Skip(began).Any(Over);
      }
      bool dumped = false;
      for (var clock = Stopwatch.StartNew(); Writing(); lines.AddRange(game.Log()))
      {
        if (!dumped && clock.Elapsed.TotalSeconds > 22) dumped = game.DumpClones();
        if (clock.Elapsed.TotalSeconds > 45) throw new Failure($"the plugin never said that the save of slot {slot} was written");
        game.Wait(.1);
      }
      WaitForFiles(copy.Slot(slot));
      return lines;
    }

    /// <summary>The older savegame is on its way out. A folder "slot.old" without one of these belongs to the player.</summary>
    static bool Busy(string slot) => File.Exists(slot + @".old\unfinished.tmp") || File.Exists(slot + @".old\finished.tmp") || File.Exists(Previous(slot) + @"\finished.tmp");
    static string Previous(string slot) => Path.Combine(Path.GetDirectoryName(slot), "previous-" + Path.GetFileName(slot));

    /// <summary>Until nothing changes any more. A game that saves again after a failed save needs more than half a minute.</summary>
    static void WaitForFiles(string slot)
    {
      string before = null;
      for (int i = 0; i < 240; i++, Thread.Sleep(500))
      {
        if (!Directory.Exists(slot) || Busy(slot)) continue;
        string now = string.Concat(new DirectoryInfo(slot).GetFiles().Select(f => f.Name + f.Length + f.LastWriteTimeUtc.Ticks));
        if (now == before) return;
        before = now;
      }
      throw new Failure("the files of the savegame still change after 2 minutes");
    }

    void Keep(string folder, string name, params (string Part, int Slot)[] from)
    {
      foreach (var (part, slot) in from) if (Directory.Exists(copy.Slot(slot))) Copy.CopyFolder(copy.Slot(slot), $@"{folder}\{name}-{part}");
    }

    /// <summary>One savegame of the plugin against two of the engine. kept: it was made by the way that keeps the world.</summary>
    void Files(string what, string folder, string name, bool kept, bool asBefore = false)
    {
      string Part(string part) => $@"{folder}\{name}-{part}";
      string[] Names(string part) => Directory.GetFiles(Part(part)).Select(f => Path.GetFileName(f).ToUpperInvariant()).OrderBy(f => f).ToArray();
      bool picture = name != "again";   // written before the first frame, so the engine takes a picture of the loading screen
      var ours = new Savegame(Part("plugin"), picture);
      if (!Names("engine1").SequenceEqual(Names("plugin"))) report.Fault(what, "other files than the engine writes: " + string.Join(", ", Names("plugin").Except(Names("engine1")).Concat(Names("engine1").Except(Names("plugin")))));
      var verdict = Verdict.Of(Range(2, i => () => new Savegame(Part("engine" + i), picture).Content), new Func<Snapshot>[] { () => ours.Content }, name == "again" ? () => new Savegame(folder + @"\saved-plugin", picture).Content : (Func<Snapshot>)null, asBefore, kept: new[] { kept });
      report.Verdict(what, verdict, $"{Names("plugin").Length} files, {ours.Summary}", $@"{folder}\verdict-{name}.txt");
    }

    /// <summary>After every load: the lists of the world are whole, and no hero of a game before stays in memory.</summary>
    void Whole(string what, bool engine)
    {
      var lists = game.Ask("check");
      if (lists["gone"] != "0" || lists["twice"] != "0") report.Fault(what, $"the lists of the world are damaged: {lists["gone"]} objects are gone, {lists["twice"]} are in it twice");
      int heroes = int.Parse(lists["oldheroes"]);
      if (heroes > game.OldHeroes && engine) game.Note($"{what}: a load of the engine left the hero in memory");   // zCAICamera loses the camera of a talk
      else if (heroes > game.OldHeroes) report.Fault(what, $"{heroes} heroes of the games before are still in memory, {game.OldHeroes} until this load");
      game.OldHeroes = heroes;
    }

    /// <summary>After every load: the loading screen is gone, or was never there when the plugin shows its sign. The Quickload that keeps the world shows no empty picture.</summary>
    void Screen(string what, LoadLog log)
    {
      var frames = game.Ask("frames");
      int drawn = int.Parse(frames["loading"]);
      if (frames["open"] != "0") report.Fault(what, "the loading screen is still there after the load");
      // LoadNotice_Begin wants the active window of the game, and a hidden game without GD3D11 has none
      const string none = "the hidden game has no window for the sign, so it showed the loading screen as usual";
      if (sign && log.Seen && drawn > 0 && renderer == "none" && log.Screen) game.Note(none);
      else if (sign && log.Seen && drawn > 0) report.Fault(what, $"the loading screen was drawn {drawn} times, and not only the sign in the corner");
      if (!log.Fast) return;
      if (!sign && drawn > 0 == log.Brief) report.Fault(what, $"the loading screen was drawn {drawn} times: loaded from the snapshot with {log.New} new objects");
      if (frames["empty"] != "0") report.Fault(what, $"{frames["empty"]} pictures after the load are empty, D3D12 shows them black");
    }

    LoadLog Load(Scenario s, string name, int number, string then, Dictionary<string, string> moment)
    {
      Play(s.Play[number % s.Play.Length]);
      if (s.Other) { game.Ask($"save {Later}"); game.Wait(2); Play(s.After); }
      game.Ask($"dumpload state-{name}{then}");
      game.Log();
      game.Ask("frames");
      if (s.Other) game.Ask("load " + moment["saved"]);   // the key takes the last one
      int slot = s.Other ? int.Parse(moment["saved"]) : game.Quickload(moment["saved"]);
      if (slot != int.Parse(moment["saved"])) throw new Failure($"{name}: Quickload took slot {slot} instead of {moment["saved"]}");
      var log = new LoadLog(game.Log());
      Screen(name, log);
      Whole(name, !log.Fast);
      if (plugin == null) return log;
      Ran(name, log);
      if (!quickload) return log;
      bool fast = !s.Leaves;
      if (s.Mode == 5) { if (!log.GaveUp) report.Fault(name, "mode 5 did not fail, so this proves nothing"); }
      else if (fast && !log.Fast && log.AtLimit) game.Note($"{name}: the engine loaded, the walk changed a little more than the Quickload puts back");
      else if (log.Fast != fast && !s.Either) report.Fault(name, fast ? "the engine loaded, although the snapshot should have fitted" : "loaded from the snapshot, although the world is another one");
      if (log.Fast)
        foreach (string part in log.LeftToEngine)
          if (part == "view") game.Note($"view: left to the engine, that shortcut was not tested with {(renderer == "none" ? "the game's own renderer" : "this GD3D11")}");
          else report.Fault(name, $"the shortcut \"{part}\" left its work to the engine, see zFastSaveLoad.log");
      return log;
    }

    /// <summary>A load proves something only if the plugin saw it with its options on, and if they did something.</summary>
    void Ran(string name, LoadLog log)
    {
      if (!log.Seen) throw new Failure($"{name}: the plugin did not see the load");
      if (!log.Load.On) throw new Failure($"{name}: every option of the plugin was off, so this proves nothing");
      var those = log.Load.Worked.ToList();
      if (those.Count == 0) report.Fault(name, "no option of the plugin did anything, so this proves nothing");
      worked.UnionWith(those);
      Wrong(name, log.Wrong);
    }

    /// <summary>In the end: which options were tested at all.</summary>
    public void Options()
    {
      if (plugin == null || worked.Count == 0) return;
      report.Title($"{copy.Name}, {renderer}: {worked.Count} options were seen at work");
      report.Line("  note  no work for them in these scenarios, or off: " + string.Join(", ", Session.Keys.Where(k => !worked.Contains(k))));
      report.Print();
    }

    void Wrong(string what, string[] lines)
    {
      foreach (string line in lines.Where(LoadLog.Known)) game.Note($"{what}: {line}");
      foreach (string line in lines.Where(l => !LoadLog.Known(l)).Take(5)) report.Fault(what, "the plugin says: " + line);
    }

    /// <summary>Kinds of objects that become more with every load, and faster than with the loads of the engine, which loses some as well.</summary>
    const int Many = 5;
    void Growth(Func<Snapshot>[] engine, Func<Snapshot>[] loads)
    {
      if (loads.Length < Many) return;
      const int Bytes = 1000;   // with every load. The engine loses more than that by itself
      List<Dictionary<string, int>> Counts(IEnumerable<Func<Snapshot>> of, string section = "living") => of.Select(l => l().Lines(section).ToDictionary(x => x.Split('	')[1], x => int.Parse(x.Split('=').Last()))).ToList();
      double Each(List<Dictionary<string, int>> counts, string type) => Math.Round((Of(counts.Last(), type) - Of(counts[0], type)) / (counts.Count - 1.0), 1);
      int Of(Dictionary<string, int> count, string type) => count.TryGetValue(type, out int n) ? n : 0;
      var (theirs, ours) = (Counts(engine), Counts(loads.Skip(1)));   // the first load still has more to fetch
      var sizes = loads[0]().Lines("living").Select(l => l.Split('	', '=')).ToDictionary(p => p[1], p => int.Parse(p[3]));
      int before = report.Faults;
      foreach (string type in ours.Last().Keys)
      {
        double each = Each(ours, type), more = each - Math.Max(0, Each(theirs, type));
        if (each < 1 || more < .5 * Math.Max(1, Each(theirs, type))) continue;
        string text = $"{type} become {each} more with every load, {Each(theirs, type)} without the plugin: {string.Join(" ", ours.Select(c => Of(c, type)))}";
        if (more * Of(sizes, type) >= Bytes) report.Fault("nothing grows", text); else report.Line($"  note  {more * Of(sizes, type):0} bytes, too little to matter: {text}");
      }
      if (report.Faults > before && Counts(new[] { loads[1], loads.Last() }, "lost") is var lost)
        report.Line("  note  items that nobody has any more, first and last load: " + string.Join(", ", lost[1].Where(i => i.Value > Of(lost[0], i.Key) + 1).OrderByDescending(i => i.Value).Take(8).Select(i => $"{i.Key} {Of(lost[0], i.Key)} to {i.Value}")));
      if (report.Faults == before) report.Ok("nothing grows", $"{ours.Last().Count} kinds of objects counted after {loads.Length} loads");
    }

  }
}
