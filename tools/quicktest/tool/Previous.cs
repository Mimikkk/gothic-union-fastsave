using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;

namespace QuickTest
{
  /// <summary>KeepPreviousSave: whatever ends a save, the slot holds the new savegame or the older one, never a part of one.</summary>
  sealed partial class Check
  {
    Savegame good;   // what a complete one looks like
    long goodSize;

    string Slot5 => copy.Slot(Menu);
    /// <summary>The clone has ended, and the game has seen that. 1.8.0 leaves no folder that would tell.</summary>
    void WaitForSave(string slot)
    {
      int Games()
      {
        int n = 0;
        foreach (var p in System.Diagnostics.Process.GetProcessesByName("Gothic2"))
          using (p) if (HiddenProcess.PathOf(p) is string path && path.StartsWith(copy.Root + "\\", StringComparison.OrdinalIgnoreCase)) n++;
        return n;
      }
      for (int i = 0; i < 1200 && Games() > 1; i++) Thread.Sleep(50);
      if (Games() == 1) game.Wait(.2);
      WaitForFiles(slot);
    }

    static string Old(string slot) => slot + ".old";

    /// <summary>Another place for every save, so that a load tells which one it was.</summary>
    static readonly string[] Places = { "market", "harbour", "road" };
    int place;
    Dictionary<string, string> Elsewhere() { Play(new[] { Places[++place % 3] }); return game.Ask("where"); }

    void Judge(string what, bool fine, string bad, string ok) { if (fine) report.Ok(what, ok); else report.Fault(what, bad); }

    /// <summary>Loads a slot after a new start of the game, and says how far that is from a place.</summary>
    double LoadedAt(int slot, Dictionary<string, string> place)
    {
      game.Ask($"load {slot}");
      return Away(place, game.Ask("where"));
    }

    void WaitForLog(string text, int seconds = 40)
    {
      for (int i = 0; i < seconds * 5; i++, Thread.Sleep(200)) if (File.Exists(copy.Log) && ReadLog().Contains(text)) return;
      throw new Failure($"\"{text}\" never came in zFastSaveLoad.log");
    }
    string ReadLog() { using (var r = new StreamReader(new FileStream(copy.Log, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))) return r.ReadToEnd(); }

    /// <summary>Whether the game goes on while a savegame is written. By default it waits.</summary>
    void WhilePlaying(bool on) { if (plugin != null) game.Ask($"option {Plugin.WhilePlaying(plugin)} {(on ? 1 : 0)}"); }

    /// <summary>Only a clone can die alone. With FastKeepWorld another thread of the game writes the savegame, and there is none.</summary>
    void UseClone() => LeaveToEngine(true);
    void LeaveToEngine(bool clone)
    {
      if (quickload) game.Ask("option FastKeepWorld 0");
      WhilePlaying(clone);
    }

    void Previously(string name, Action<string> run) => Attempt("previous-" + name, "the older savegame while a new one is written", folder =>
    {
      Restart(folder);
      Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      Copy.CopyFolder(Slot5, folder + @"\good");
      good = new Savegame(folder + @"\good");
      goodSize = Directory.GetFiles(folder + @"\good").Sum(f => new FileInfo(f).Length);
      run(folder);
    });

    /// <summary>The usual save, twice: the first one becomes the previous one.</summary>
    void PreviousPlain() => Previously("plain", folder =>
    {
      var first = Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      var second = Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      Judge("two saves", Broken(Slot5, good) == null && Broken(Previous(Slot5), good) == null && !Directory.Exists(Old(Slot5)), $"slot: {Broken(Slot5, good)}, previous: {Broken(Previous(Slot5), good)}", "both are complete");
      // zUtilities or the engine, by its key
      Elsewhere();
      int quick = game.Quicksave();
      WaitForSave(copy.Slot(quick));
      Judge("Quicksave by its key, slot " + quick, Broken(copy.Slot(quick), good) == null && !Directory.Exists(Old(copy.Slot(quick))), Broken(copy.Slot(quick), good), "complete");
      // The console writes no SAVEINFO.SAV of its own
      game.Ask("console 6 7 8");
      foreach (int slot in new[] { 6, 7, 8 }) WaitForSave(copy.Slot(slot));
      game.Ask($"console 6 7 {Menu}");
      WaitForSave(Slot5);
      string console = new Savegame(Slot5).Variables == good.Variables ? null : new Savegame(Slot5).Summary;
      Judge("the console", console == null && !Directory.Exists(Old(Slot5)) && Broken(Previous(Slot5), good) == null, console ?? "the previous one is not right", "complete, and the one before is the previous one");
      var wrong = ReadLog().Split('\n').Where(l => l.Contains("!!!") && !l.Contains("engine error")).ToList();
      Judge("the log", wrong.Count == 0, string.Join("; ", wrong), "nothing went wrong in it");

      // By hand, as the settings say: the game is closed, the folder gets the name of the slot
      Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      var kept = Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      game.Quit();
      game.Dispose();
      Directory.Delete(Slot5, true);
      Directory.Move(Previous(Slot5), Path.Combine(Path.GetDirectoryName(Slot5), "SaveGame" + Menu));
      Restart(folder);
      double away = LoadedAt(Menu, kept);
      Judge("the previous one by hand, the game closed", away < 500, $"{away:0} away from where it was saved", "the renamed folder loads, whatever the case of its letters");
      // And while the game runs
      var open = Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      Directory.Delete(Slot5, true);
      Directory.Move(Previous(Slot5), Slot5);
      away = LoadedAt(Menu, open);
      Judge("the previous one by hand, the game open", away < 500, $"{away:0} away from where it was saved", "it loads as well");
      Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      Judge("a save after that", Broken(Slot5, good) == null && Broken(Previous(Slot5), good) == null, Broken(Slot5, good) + Broken(Previous(Slot5), good), "complete, with a previous one");

      WhilePlaying(true);   // the next steps come while the savegame is written
      game.Ask($"save {Menu}");
      Play(new[] { "other map" });
      WaitForSave(Slot5);
      Judge("a level change right after a save", Broken(Slot5, good) == null && !Directory.Exists(Old(Slot5)), Broken(Slot5, good), "the save is complete");
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      Judge("a save on the other map", File.Exists(Slot5 + "\\" + Savegame.WorldOf(copy.Start(First)) + ".SAV") && !Directory.Exists(Old(Slot5)), "the file of the first map is missing", "with the files of both maps");
      game.Ask($"save {Menu}");
      game.Quit();
      Judge("quit right after a save", !Directory.Exists(Old(Slot5)) && new Savegame(Slot5).Variables > 0, "the slot is not settled", "the save is complete");
    });

    /// <summary>Something ends the clone alone, at several moments.</summary>
    void PreviousClone() => Previously("clone", folder =>
    {
      UseClone();
      int ended = 0;
      foreach (int after in new[] { 1, 40, 150, 400, 900 })
      {
        string what = $"the clone dies after {after} ms";
        var older = Elsewhere();
        game.Ask($"save {Menu}");
        WaitForSave(Slot5);
        var saved = Elsewhere();
        game.Log();
        game.Ask($"save {Menu}");
        File.WriteAllText(Slot5 + @"\OTHER.SAV", what);   // scripts and other plugins write theirs once, right after the save
        string killed = game.Ask($"killclone {after}")["killed"];
        game.Wait(4);
        WaitForSave(Slot5);
        bool again = game.Log().Any(l => l.Contains("saving again"));
        if (again) ended++;
        string broken = Broken(Slot5, good) ?? Broken(Previous(Slot5), good);
        if (Directory.Exists(Old(Slot5))) broken = "savegame.old is left";
        // The engine alone puts those of the savegame there that was loaded last
        foreach (string own in new[] { "\\SAVEINFO.SAV", "\\THUMB.SAV" })
          if (File.ReadAllBytes(Slot5 + own).SequenceEqual(File.ReadAllBytes(copy.Saves + "\\current" + own))) broken = own + " belongs to another savegame";
        if (!File.Exists(Slot5 + @"\OTHER.SAV") || File.ReadAllText(Slot5 + @"\OTHER.SAV") != what) broken = "the file of another plugin is gone, or older than the save";
        Elsewhere();
        double away = LoadedAt(Menu, saved);
        Judge(what, broken == null && away < 500, $"{broken}, {away:0} away", $"killed {killed}, {(again ? "saved again" : "it was done already")}, complete, with SAVEINFO.SAV, the picture and the file of another plugin, and the older one is the previous one");
      }
      if (ended == 0) report.Fault("the clone", "it was always done before it could die, so this proves nothing");
      game.Quit();
    });

    /// <summary>The power goes off, or only the game dies and the clone lives on.</summary>
    void PreviousPower() => Previously("power", folder =>
    {
      const string thread = "another thread", clone = "a clone", alone = "the game while it stands still";
      double[] all = quick ? new[] { .5 } : new[] { .001, .02, .3, .6, .9, .975 }, some = quick ? new[] { .5 } : new[] { .02, .6 };
      var moments = all.Select(part => (part, by: quickload ? thread : clone)).Concat(some.Select(part => (part, by: alone)));
      if (quickload) moments = moments.Concat(some.Select(part => (part, by: clone)));
      foreach (var (part, by) in moments.ToList())
      {
        string what = $"power off after {part * 100:0.#}% of a save by {by}";
        if (by != thread) LeaveToEngine(by == clone);
        var older = Elsewhere();
        game.Ask($"save {Menu}");
        WaitForSave(Slot5);
        Elsewhere();
        game.Send($"disk off {(long)(goodSize * part)}; save {Menu}");
        int code = game.End(120);
        Thread.Sleep(500);
        string left = string.Join(", ", new[] { Slot5, Old(Slot5), Previous(Slot5) }.Where(Directory.Exists).Select(d => $"{Path.GetFileName(d)} {Broken(d, good) ?? "complete"}"));
        bool cut = Directory.Exists(Old(Slot5));
        Restart(folder);
        string broken = Broken(Slot5, good);
        double away = broken == null ? LoadedAt(Menu, older) : 1e9;
        Judge(what, code == Game.PowerOff && broken == null && away < 500 && cut && !Directory.Exists(Old(Slot5)), $"code {code}, then {left}; after the start {broken}, {away:0} away", $"then {left}; after the start the older one is back and loads");
      }
      // The game alone dies: before it has told the clone that its part is done, and some frames later
      foreach (int frames in quick ? new[] { 1 } : new[] { 0, 1, 1, 1 })
      {
        string what = "only the game dies, " + (frames == 0 ? "in the same moment" : "some frames after the save");
        UseClone();
        var older = Elsewhere();
        game.Ask($"save {Menu}");
        WaitForSave(Slot5);
        var newer = Elsewhere();
        if (frames == 0) game.Send($"save {Menu}; killgame");
        else { game.Ask($"save {Menu}"); game.Send("killgame"); }
        int code = game.End(60);
        for (int i = 0; i < 60 && Directory.Exists(Old(Slot5)); i++) Thread.Sleep(250);   // the clone goes on
        string left = string.Join(", ", new[] { Slot5, Old(Slot5), Previous(Slot5) }.Where(Directory.Exists).Select(d => $"{Path.GetFileName(d)} {Broken(d, good) ?? "complete"}"));
        string log = string.Join("; ", ReadLog().Split('\n').Reverse().Take(6).Select(l => l.Trim()));
        Restart(folder);
        string broken = Broken(Slot5, good);
        double away = broken == null ? LoadedAt(Menu, frames == 0 ? older : newer) : 1e9;
        Judge(what, broken == null && away < 500 && !Directory.Exists(Old(Slot5)), $"code {code}, then {left}; after the start {broken}, {away:0} away. {log}", frames == 0 ? $"then {left}; the older one is back" : $"then {left}; the clone has finished the new one");
      }
      game.Quit();
    });

    /// <summary>The clone dies, and a load or a new game empties the folder current before the game has noticed: the save has to keep every map.</summary>
    void PreviousMaps() => Attempt("previous-maps", "a load comes at once after a save whose clone has died", folder =>
    {
      bool option = Plugin.KeepsPrevious(plugin);
      foreach (int keep in option ? new[] { 1, 0 } : new[] { 0 })
        foreach (string next in copy.IsArcholos ? new[] { "load 5", "load 1" } : new[] { "load 5", "load 1", "newgame" })
        {
          string what = $"{(option ? "KeepPreviousSave=" + keep + ", " : "")}a save, its clone dies, and \"{(next == "load 5" ? "load it" : next == "load 1" ? "load another save" : "a new game")}\" at once";
          try
          {
            Restart(folder);
            UseClone();
            if (option) game.Ask($"option KeepPreviousSave {keep}");
            Play(new[] { "market" });
            if (!copy.IsArcholos) Play(new[] { "other map", "way back" });   // the savegame of the start knows one map only
            game.Ask($"save {Menu}");
            WaitForSave(Slot5);
            string whole = folder + $"\\whole-{keep}-{next.Replace(' ', '-')}";
            Copy.CopyFolder(Slot5, whole);
            var complete = new Savegame(whole);
            Play(new[] { "road" });
            var saved = game.Ask("where");
            game.Log();
            string killed = "-", trouble = null;
            try { killed = game.Ask($"save {Menu}; killclone 30; {next}")["killed"]; }
            catch (Failure e) when (!(e is Playing)) { trouble = e.Message; }
            if (trouble == null && !game.Log().Any(l => l.Contains("saving again"))) throw new Failure(what + ": the clone did not fail, so this proves nothing");
            if (trouble == null) WaitForSave(Slot5);
            var names = Directory.GetFiles(whole).Select(Path.GetFileName).ToList();
            int maps(string slot) => Directory.GetFiles(slot, "*.SAV").Count(f => !f.Contains("TRIGGERS") && names.Contains(Path.GetFileName(f)) && new FileInfo(f).Length > 100000 && !f.EndsWith("SAVEDAT.SAV") && !f.EndsWith("THUMB.SAV"));
            var missing = names.Where(f => !File.Exists(Slot5 + "\\" + f)).ToList();
            string bad = missing.Count > 0 ? $"{names.Count - missing.Count} files of {names.Count}, {maps(Slot5)} maps of {maps(whole)}, without {string.Join(", ", missing)}" : Broken(Slot5, complete);
            foreach (string own in new[] { "\\SAVEINFO.SAV", "\\THUMB.SAV" })
              if (keep == 1 && bad == null && File.ReadAllBytes(Slot5 + own).SequenceEqual(File.ReadAllBytes(copy.Start(First) + own))) bad = own + " belongs to another savegame";
            if (keep == 1 && bad == null) bad = Directory.Exists(Old(Slot5)) ? "savegame5.old is left" : Broken(Previous(Slot5), complete) is string p ? "the previous one: " + p : null;
            if (keep == 0 && bad == null && Directory.Exists(Old(Slot5))) bad = "savegame5.old is left";
            if (bad != null || trouble != null) { report.Fault(what, bad + (trouble != null ? "; then " + trouble : "")); continue; }
            // The game has to find it at its next start, and the other map in it has to be the visited one
            game.Quit();
            Restart(folder);
            double away = LoadedAt(Menu, saved);
            Play(new[] { "other map" });
            game.Ask("save 6");
            WaitForSave(copy.Slot(6));
            Judge(what, away < 500, $"it loads {away:0} away from where it was saved", $"all {names.Count} files with {maps(Slot5)} maps, it loads after a new start, and so does its other map{(keep == 1 ? ", and the previous one is complete" : "")}");
          }
          catch (Failure e) when (!(e is Playing)) { report.Fault(what, e.Message); }
        }
      game.Quit();
    });

    void PreviousOwn() => Attempt("previous-own", "a folder of the player that is called slot.old, and a save without room for its picture", folder =>
    {
      OwnFolder(folder);
      Judge("the log", !ReadLog().Contains("is the previous one now"), "it says that the older one is the previous one now, but the folder of the player was not touched", "it says nothing about that folder");
      OwnFolder(folder);
      NoPicture(folder);
      game.Quit();
    });

    /// <summary>Many saves, all over the map. How often does the clone fail?</summary>
    void PreviousMany() => Previously("many", folder =>
    {
      UseClone();
      int saves = quick ? 10 : 60, bad = 0;
      game.Log();
      for (int i = 0; i < saves; i++)
      {
        Elsewhere();
        game.Ask($"save {5 + i % 3}");
        WaitForSave(copy.Slot(5 + i % 3));
        if (Broken(copy.Slot(5 + i % 3), good) is string b && b.StartsWith("without")) bad++;
        if (i % 10 == 9) game.Ask($"load {5 + i % 3}");
      }
      var lines = game.Log().Where(l => l.Contains("BackgroundSave:") || l.Contains("probe")).ToList();
      foreach (string l in lines) report.Line("  note  " + l.Trim());
      Judge($"{saves} saves", bad == 0 && lines.Count == 0, $"{lines.Count(l => l.Contains("saving again"))} clones failed, {bad} savegames without all files", "no clone failed");
      game.Quit();
    });

    static readonly string[] Failed = { "could_not_be_saved", "Nie_uda" };
    string Read()
    {
      string all = "";
      for (int i = 0; i < 300; i++, game.Wait(.2))
      {
        string now = game.Ask("messages")["text"];
        if (!all.Contains(now)) all += now;
        if (Failed.Any(now.Contains)) return "failed";
        if (all.Contains("Game_saved") || all.Contains("Gra_zapisana")) return "saved";
      }
      return all;
    }

    /// <summary>No room, or somebody holds a file. The player keeps the older one and reads about it.</summary>
    void PreviousDisk() => Previously("disk", folder =>
    {
      foreach (double part in quick ? new[] { .02 } : new[] { 0, .02, .3, .6, .9, .975, .999 })
      {
        string what = $"disk full after {part * 100:0.#}% of a save";
        var older = Elsewhere();
        game.Ask($"save {Menu}");
        WaitForSave(Slot5);
        Elsewhere();
        game.Ask($"disk full {(long)(goodSize * part)}; save {Menu}");
        string read = Read();
        WaitForSave(Slot5);
        string failed = game.Ask("disk fine 0")["failed"];
        string broken = Broken(Slot5, good);
        double away = LoadedAt(Menu, older);
        Judge(what, broken == null && away < 500 && read == "failed" && !Directory.Exists(Old(Slot5)), $"{broken}, {away:0} away, {failed} writes failed, the player reads \"{read}\"", $"{failed} writes failed, the older one stays, and the player reads that");
      }
      var after = Elsewhere();
      game.Ask($"save {Menu}");
      WaitForSave(Slot5);
      string rest = Broken(Slot5, good) ?? Broken(Previous(Slot5), good);
      Elsewhere();
      double far = LoadedAt(Menu, after);
      Judge("a save when there is room again", rest == null && far < 500, $"{rest}, {far:0} away", "complete");
      game.Quit();
    });

    void PreviousHeld() => Previously("held", folder =>
    {
      string world = "\\" + Savegame.WorldOf(folder + @"\good") + ".SAV";
      foreach (var (name, share, seconds) in new[] { ("\\SAVEINFO.SAV", FileShare.ReadWrite | FileShare.Delete, 30.0), (world, FileShare.Read, .2), (world, FileShare.Read, 30), (world, FileShare.None, 30) })
      {
        string what = $"another program holds {name.Substring(1)}, sharing {share}, for {(seconds < 1 ? "a moment" : "the whole save")}";
        var older = Elsewhere();
        game.Ask($"save {Menu}");
        WaitForSave(Slot5);
        var newer = Elsewhere();
        game.Log();
        string read;
        using (var held = new FileStream(Slot5 + name, FileMode.Open, FileAccess.Read, share))
        {
          Timer timer = seconds < 1 ? new Timer(_ => held.Dispose(), null, (int)(seconds * 1000), -1) : null;
          game.Ask($"save {Menu}");
          read = Read();
          if (seconds > 1) game.Wait(2);
          timer?.Dispose();
        }
        WaitForSave(Slot5);
        var lines = game.Log();
        bool kept = !lines.Any(l => l.Contains("cannot be kept"));
        string broken = Broken(Slot5, good), previous = Broken(Previous(Slot5), good);
        double away = -1;
        if (read == "saved" && broken == null) { Elsewhere(); away = LoadedAt(Menu, newer); }
        // Never "Game saved" for a savegame that is not right
        Judge(what, read == "failed" ? !kept : read == "saved" && broken == null && away < 500, $"the player reads \"{read}\", {broken}, {away:0} away: {string.Join("; ", lines.Where(l => l.Contains("!!!")))}",
          read == "saved" ? $"saved, and it loads, the older one {(kept ? "is the previous one" : "could not be kept")}" : "the player reads that it could not be saved: " + string.Join("; ", lines.Where(l => l.Contains("!!!"))));
        if (read == "failed") { game.Ask($"save {Menu}"); WaitForSave(Slot5); Judge("a save after that", Broken(Slot5, good) == null, Broken(Slot5, good), "complete"); }
      }
      game.Quit();
    });

    /// <summary>How long the game stands still: with the option and without, in turn. The version before has no option, so only without.</summary>
    void PreviousTimes() { Game.Measuring = true; try { MeasureTimes(); } finally { Game.Measuring = false; } }
    void MeasureTimes() => Previously("times", folder =>
    {
      UseClone();
      int kinds = Plugin.KeepsPrevious(plugin) ? 2 : 1;
      foreach (var (background, rounds) in new[] { ("1", 11), ("0", 6) })
      {
        var times = new[] { new List<double>(), new List<double>() };
        var gaps = new[] { new List<double>(), new List<double>() };
        var done = new[] { new List<double>(), new List<double>() };
        WhilePlaying(background == "1");
        for (int i = 0; i < rounds * kinds; i++)
        {
          int k = i % kinds;
          if (kinds > 1) game.Ask($"option KeepPreviousSave {k}");
          game.Wait(.7);
          game.Ask("frames");
          game.Log();
          double ms = Game.Number(game.Ask($"save {Menu}")["ms"]);
          game.Wait(.7);
          double gap = Game.Number(game.Ask("frames")["gap"]);
          WaitForSave(Slot5);
          game.Wait(.3);
          if (i < kinds) continue;   // the first of each kind gets its memory
          times[k].Add(ms);
          gaps[k].Add(gap);
          foreach (string l in game.Log().Where(l => l.Contains("done after"))) done[k].Add(Game.Number(l.Substring(l.IndexOf("done after") + 11).Split(' ')[0]));
        }
        string Of(List<double> l) => l.Count == 0 ? "-" : $"{l.OrderBy(x => x).ElementAt(l.Count / 2):0} ({l.Min():0}-{l.Max():0})";
        for (int k = 0; k < kinds; k++)
          report.Line($"  time  {(kinds == 1 ? "1.8.0" : "new, KeepPreviousSave=" + k)}, {Plugin.WhilePlaying(plugin)}={background}: standstill (longest frame) {Of(gaps[k])} ms, Write_Savegame {Of(times[k])} ms, clone done after {Of(done[k])} ms, {gaps[k].Count} saves");
      }
      report.Ok("times", "measured");
      game.Quit();
    });

    /// <summary>Switched off, nothing of it is left.</summary>
    void PreviousOff() => Previously("off", folder =>
    {
      game.Ask("option KeepPreviousSave 0");
      if (Directory.Exists(Previous(Slot5))) Directory.Delete(Previous(Slot5), true);
      foreach (string background in new[] { "1", "0" })
      {
        WhilePlaying(background == "1");
        Elsewhere();
        bool seen = false;
        game.Ask($"save {Menu}");
        for (int i = 0; i < 40; i++, Thread.Sleep(50)) seen |= Directory.Exists(Old(Slot5)) || Directory.Exists(Previous(Slot5));
        WaitForSave(Slot5);
        Judge($"KeepPreviousSave=0, {Plugin.WhilePlaying(plugin)}={background}", !seen && Broken(Slot5, good) == null, seen ? "a folder of it appeared" : Broken(Slot5, good), "as before: no other folder, and the save is complete");
      }
      // What 1.8.0 does when the clone dies
      Elsewhere();
      UseClone();
      game.Ask($"save {Menu}; killclone 30");
      game.Wait(4);
      WaitForSave(Slot5);
      report.Line($"  note  KeepPreviousSave=0 and a clone that dies: the slot is {Broken(Slot5, good) ?? "complete"}");
      game.Quit();
    });
  }
}
