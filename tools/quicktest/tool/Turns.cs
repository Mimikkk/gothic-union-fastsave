using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace QuickTest
{
  /// <summary>Several savegames of one map, loaded in turn. Each one has to be what the engine makes of the same files, whatever was played before.</summary>
  sealed partial class Check
  {
    sealed class Moment
    {
      public string Name;
      public int Slot;
      public bool Key;   // with the Quickload key, else as from the menu
    }

    const int Menu1 = 10, Menu2 = 11;   // slots for whole savegames of the player, they have to be there before the game starts
    static readonly string[][] Between = { new[] { "mess 4", "run 5" }, new[] { "chaos #", "mess 6", "run 5" }, new[] { "harbour", "time 22 30", "mess 3", "wait 5" } };

    /// <summary>One load. Returns the log of the plugin.</summary>
    LoadLog Load(Moment m, out List<string> lines)
    {
      game.Log();
      game.Ask("frames");
      if (m.Key) { int slot = game.Quickload(m.Slot.ToString()); if (slot != m.Slot) throw new Failure($"{m.Name}: the key loaded slot {slot} instead of {m.Slot}"); }
      else game.Ask("load " + m.Slot);
      lines = game.Log();
      var log = new LoadLog(lines);
      Screen(m.Name, log);
      Whole(m.Name + (log.Fast ? "" : ", loaded by the engine"), !log.Fast);
      return log;
    }

    string Reason(List<string> lines) => lines.FirstOrDefault(l => l.Contains("left to the engine") || l.Contains("read from its file") || l.Contains("on another map"))?.Trim() ?? (quickload ? "from the snapshot of the same savegame" : "from its files");

    /// <summary>Every savegame in turn with the plugin, then in turn in a game without it, with something else played before each load.</summary>
    void InTurn(string folder, Moment[] moments, int fast, int engine, bool mayLeave = false, Func<Snapshot> first = null)
    {
      var left = new HashSet<(Moment, string)>();
      var times = moments.ToDictionary(m => m.Name, m => new List<double>());
      int kept = 0;
      for (int i = 1; i <= fast; i++)
        foreach (var m in moments)
        {
          game.Ask("mode 1 0");
          Play(Between[round++ % Between.Length]);
          game.Ask($"dumpload state-{m.Name}-fast{i}" + (i == fast && m == moments[0] ? $"; saveafterload 1 {Again}" : ""));
          var log = Load(m, out var lines);
          Wrong($"{m.Name} {i}", log.Wrong);
          if (!log.Seen) throw new Failure($"{m.Name}: the plugin did not see the load");
          report.Line($"        {m.Name} {i}: {log.Ms:0} ms, {Reason(lines)}");
          times[m.Name].Add(log.Ms);
          if (log.Fast) kept++;
          else if (quickload && !mayLeave) report.Fault(m.Name, "the engine loaded, although the plugin should have");
          foreach (string part in log.Fast ? log.LeftToEngine.Where(p => p != "view") : new string[0]) left.Add((m, part));
        }
      Copy.CopyFolder(copy.Slot(moments[0].Slot), folder + @"\saved-plugin");
      WaitForSave(Again);
      Keep(folder, "again", ("plugin", Again));
      game.Quit();
      Restart(folder, null);
      for (int i = 1; i <= engine; i++)
        foreach (var m in moments)
        {
          Play(Between[round++ % Between.Length]);
          game.Ask($"dumpload state-{m.Name}-engine{i}" + (i <= 2 && m == moments[0] ? $"; saveafterload 0 {Again + i}" : ""));
          Load(m, out _);
        }
      game.Quit();
      Keep(folder, "again", ("engine1", Again + 1), ("engine2", Again + 2));
      foreach (var (m, part) in left) Left(m, part, new Savegame(folder + @"\again-engine1", false));
      foreach (var m in moments)
      {
        var saved = File.Exists($@"{folder}\state-{m.Name}-saved.txt") ? State(folder, m.Name + "-saved") : null;
        var theirs = Range(engine, i => State(folder, m.Name + "-engine" + i));
        report.Verdict(m.Name, Verdict.Of(theirs, Range(fast, i => State(folder, m.Name + "-fast" + i)), saved, first: first, kept: Range(fast, i => (Func<Snapshot>)null).Select(_ => kept > 0).ToArray()), $"{fast} loads, each {Count(theirs[0]())}" + $", {times[m.Name].DefaultIfEmpty().Average():0} ms", $@"{folder}\verdict-{m.Name}.txt");
      }
      Files("a save right after a load of " + moments[0].Name, folder, "again", kept > 0);
      if (quickload && mayLeave && kept == 0) report.Line("  note  the engine did every load here, so this proves nothing about the plugin's own way");
    }

    /// <summary>A savegame from before an update of the game has other dialogs and variables than its scripts, so the engine has to look up each of them.</summary>
    void Left(Moment m, string part, Savegame now)
    {
      var file = new Savegame(copy.Slot(m.Slot), false);
      if ((part == "dialogs" || part == "variables") && (file.Dialogs, file.Variables) != (now.Dialogs, now.Variables))
        report.Line($"  note  {m.Name}: the engine reads the {part}: older scripts wrote this savegame, with {file.Dialogs} dialogs and {file.Variables} values, now there are {now.Dialogs} and {now.Variables}");
      else report.Fault(m.Name, $"the shortcut \"{part}\" left its work to the engine, see zFastSaveLoad.log");
    }

    void First1() => Attempt("first", "the first load after the start of the game, and then the same savegame again", folder =>
    {
      foreach (int i in new[] { 1, 2 }) Game.Start(copy, null, renderer, First, folder, "state-engine" + i).Dispose();
      if (plugin != null)
      {
        // Once with everything to work out, and once with what the plugin has put into its file about this map.
        copy.ForgetWorldCache();
        Game.Start(copy, plugin, renderer, First, folder, "state-fast1").Dispose();
        if (!copy.HasWorldCache) report.Line("  note  the plugin left no file about the map, so the second load is one like the first");
        Game.Start(copy, plugin, renderer, First, folder, "state-fast2").Dispose();
        report.Verdict("the first load, without and with the file of WorldCacheFile", Verdict.Of(Range(2, i => State(folder, "engine" + i)), Range(2, i => State(folder, "fast" + i)), kept: new[] { false, false }), Count(State(folder, "engine1")()), folder + @"\verdict-first.txt");
      }
      Restart(folder);
      game.Wait(3);
      InTurn(folder, new[] { new Moment { Name = "start", Slot = 1 } }, 3, 3, first: State(folder, "engine1"));
    });

    /// <summary>A savegame of a game that was loaded before no longer has what only the first reading gives, like the club of a goblin. This one has.</summary>
    void FirstChecked() => Attempt("first-checked", "a savegame that nobody has loaded yet, and the plugin compares each of its shortcuts with the engine's work", folder =>
    {
      const string compared = "after a load of the engine:";
      Restart(folder);
      game.Ask("mode 0 0; mode 2 0");
      var start = new Moment { Name = "start", Slot = 1 };
      Wrong("engine", Load(start, out _).Wrong);
      for (int i = 1; i <= 3; i++)
      {
        Play(Between[round++ % Between.Length]);
        bool clubs = game.Ask("clubs")["touched"] != "0";
        var log = Load(start, out var lines);
        Wrong("start " + i, log.Wrong);
        string looks = lines.FirstOrDefault(l => l.Contains(compared))?.Trim();
        if (clubs && looks != null && looks.Contains(", 0 got what they hold")) report.Fault("start " + i, "nobody with a club was read again, so this proves nothing: " + looks);
        else if (!clubs && i == 1) report.Line("  note  nobody here sleeps with a thing in the hand that is in no bag");
        if (!log.Fast) report.Fault("start " + i, "the engine loaded: " + Reason(lines));
        else if (looks == null) report.Fault("start " + i, "nothing was compared with a load of the engine");
        else report.Ok("start " + i, looks);
      }
      game.Quit();
    });

    /// <summary>One savegame from the menu, then a Quicksave after a long way.</summary>
    Moment[] MenuAndKey()
    {
      Play(new[] { "market", "mess 2" });
      game.Ask($"mode 0 0; save 2; mode 1 0; dumpsave state-menu-saved; save {Later}");
      WaitForSave(Later);
      Play(new[] { "harbour", "time 22 30", "wait 20", "mess 6", "road", "chaos #", "wait 5" });   // no time for the wolves of "mess"
      game.Ask("dumpsave state-quicksave-saved");
      int slot = game.Quicksave();
      WaitForSave(slot);
      return new[] { new Moment { Name = "menu", Slot = Later }, new Moment { Name = "quicksave", Slot = slot, Key = true } };
    }

    void Turns() => Attempt("turns", "a savegame from the menu and a later Quicksave, loaded in turn", folder =>
    {
      Restart(folder);
      var moments = MenuAndKey();
      Restart(folder);   // so the first load is of another savegame than the last one, in a game that has not saved yet
      InTurn(folder, moments, 3, 3);
    });

    /// <summary>Savegames of the player that lie far apart: folders .quicktest\pairs\(name)\older and newer in the copy.</summary>
    void Far()
    {
      string pairs = copy.Own + @"\pairs";
      foreach (string pair in Directory.Exists(pairs) ? Directory.GetDirectories(pairs).OrderBy(p => p).ToArray() : new string[0])
        Attempt("far-" + Path.GetFileName(pair), "two savegames of the player that lie apart, loaded in turn", folder =>
        {
          Copy.CopyFolder(pair + @"\older", copy.Slot(Menu1));
          Copy.CopyFolder(pair + @"\newer", copy.Slot(Menu2));
          Restart(folder);
          game.Wait(2);
          game.Ask($"mode 0 0; load {Menu2}");   // the engine compares its later loads, so the plugin begins with one as well, see Rules.FirstLoad
          InTurn(folder, new[] { new Moment { Name = "newer", Slot = Menu2 }, new Moment { Name = "older", Slot = Menu1 } }, 3, 3, true);
        });
      if (!Directory.Exists(pairs)) report.Skip("far", "no savegames in " + pairs);
    }

    /// <summary>How much more of one number there is with every load, after the first ones.</summary>
    static double Each(List<double[]> all, int which, int from) => (all.Last()[which] - all[from][which]) / (all.Count - 1 - from);

    /// <summary>Characters that nobody can meet any more but that stay in memory. The engine and the plugins of a game lose some as well.</summary>
    public static string Staying(List<double[]> ours, List<double[]> theirs, int settled, out bool worse)
    {
      double each = Each(ours, 3, settled), engine = Each(theirs, 3, 1);
      worse = each - Math.Max(0, engine) > .7;   // the game alone keeps the hero of every second load as well, in most sessions but not in all
      return FormattableString.Invariant($"{each:0.0} more outside the world with every load, {engine:0.0} without the plugin");
    }

    /// <summary>The other threads of the game are busy right after a load, and a clone has only one. A lock that another one held stays locked there.</summary>
    void AfterLoads() => Attempt("after-loads", "thirty saves in the background, each in the first frame after a load", folder =>
    {
      const int times = 30;
      if (plugin == null) { report.Skip("after-loads", "left out: the game alone saves without a clone"); return; }
      Restart(folder);
      UseClone();
      Play(new[] { "market" });
      int slot = game.Quicksave(), good = 0;
      WaitForSave(slot);
      for (int i = 1; i <= times; i++)
      {
        game.Ask($"saveafterload 1 {Again}; load {slot}");
        var lines = WaitForSave(Again);
        string[] wrong = LoadLog.WrongIn(lines);
        Wrong("save " + i, wrong);
        if (wrong.Length == 0 && lines.Any(l => l.StartsWith($"save slot {Again} was written in the background"))) good++;
      }
      game.Quit();
      if (good > 0) report.Ok("saves", $"{good} of {times} were written in the background"); else report.Fault("saves", "none was written in the background, so this proves nothing");
    });

    /// <summary>The address space of the game is small, and a load that keeps the world never gives it a fresh start.</summary>
    void Twenty() => Attempt("twenty", "twenty loads of two savegames in turn, with the memory after each", folder =>
    {
      const int loads = 20, engines = 6, settled = 4;   // the first ones still fetch things
      Restart(folder);
      var moments = MenuAndKey();
      List<double[]> Series(bool with, int count)
      {
        var all = new List<double[]>();
        for (int i = 0; i < count; i++)
        {
          Play(i % 4 < 2 ? new[] { "mess 2", "run 3", "name" } : new[] { "mess 2", "knock", "run 3", "name" });   // twice 11 characters stayed after a load with the hero on the ground
          string lost = game.Ask("strays")["lost"];
          var log = Load(moments[i % 2], out var lines);
          Wrong("load " + (i + 1), log.Wrong);
          if (with && quickload && !log.Fast && log.AtLimit) game.Note($"load {i + 1}: the engine loaded, the walk changed a little more than the plugin puts back");
          else if (with && quickload && !log.Fast) report.Fault("load " + (i + 1), "the engine loaded: " + Reason(lines));
          game.Wait(2);
          var m = game.Ask("memory");
          all.Add(new[] { Game.Number(m["private"]), Game.Number(m["free"]), Game.Number(m["largest"]), Game.Number(m["strays"]) });
          report.Line($"        {(with ? "plugin" : "alone")} {i + 1}: {(log.Seen ? log.Ms : 0):0} ms, in use {all.Last()[0]:0} MB, free addresses {all.Last()[1]:0} MB, the largest piece {all.Last()[2]:0} MB, {all.Last()[3]:0} characters outside the world, {lost} things before the load and {m["lost"]} after it with a reference from no list{(m["listed"] == "0" ? "" : $", {m["listed"]} on the list of {m["by"]}")}");
        }
        return all;
      }
      var ours = Series(true, loads);
      game.Quit();
      Restart(folder, null);
      foreach (var m in moments) m.Key = false;   // the key takes the newest one, which this game does not know yet
      var theirs = Series(false, engines);
      game.Quit();
      double each = Each(ours, 0, settled), engine = Each(theirs, 0, 1);
      string text = FormattableString.Invariant($"{each:0.0} MB more with every load, {engine:0.0} MB without the plugin; the largest free piece was never below {ours.Skip(settled).Min(m => m[2]):0} MB");
      if (each - Math.Max(0, engine) > 1.5) report.Fault("memory", text); else report.Ok("memory", text);
      string stay = Staying(ours, theirs, settled, out bool worse);
      if (worse) report.Fault("characters", stay); else report.Ok("characters", stay);
      if (ours.Min(m => m[2]) < 60) report.Fault("memory", "less than 60 MB in one piece were left, the next load may find no room");
    });
  }
}
