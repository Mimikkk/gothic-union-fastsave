using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>
  /// The plugin must never load quietly what is not in the files, and never lose a good savegame: not when the files of the slot are
  /// replaced or cut off, not when the computer goes off in the middle of a save, not when the disk is full.
  /// </summary>
  sealed partial class Check
  {
    const int Menu = 5;   // the slot that is saved over and over
    static readonly double[] Parts = { .02, .5, .97 };

    void Damage() => Attempt("damage", "savegames that were replaced, cut off or only half written", folder =>
    {
      Replaced(folder);
      if (quickload) { CutOff(); OneByte(folder); }
      else report.Skip("wrong bytes", "left out: the engine itself reads the savegames of this plugin, and crashes with a damaged one as it always did");
      Baseline(folder);
      NoThread(folder);
      if (!Plugin.KeepsPrevious(plugin))
      {
        report.Skip("power off", "left out: this plugin keeps no previous savegame (no \"previous-\" in it), so a savegame that is cut off is lost, as in the game alone");
        Told(folder, "disk full 100000", "a save on a full disk");
        return;
      }
      PowerOff(folder, quick ? Parts.Skip(1).Take(1) : Parts);
      FullDisk(folder, quick ? Parts.Take(1) : Parts);
      AfterAFailure(folder);
      if (!quick) OwnFolder(folder);
      NoPicture(folder);   // the last one: without the fix the game hangs
    });

    string First => copy.IsArcholos ? "ARCHOLOS_MAINLAND" : "NEWWORLD";

    void Restart(string folder) => Restart(folder, plugin);
    void Restart(string folder, string with)
    {
      game?.Dispose();
      game = null;
      game = Game.Start(copy, with, renderer, First, folder);
    }

    static double Away(Dictionary<string, string> a, Dictionary<string, string> b) => new[] { "x", "y", "z" }.Max(c => Math.Abs(Game.Number(a[c]) - Game.Number(b[c])));

    void Replaced(string folder)
    {
      Restart(folder);
      var there = game.Ask("where");
      Play(new[] { "harbour" });
      if (Away(there, game.Ask("where")) < 5000) Play(new[] { "road" });   // it has to be another place than in the savegame of the start
      Play(new[] { "mess 2" });
      int slot = game.Quicksave();
      WaitForSave(slot);
      Copy.CopyFolder(copy.Start(First), copy.Slot(slot));
      game.Log();
      game.Quickload();
      var lines = game.Log();
      bool read = !new LoadLog(lines).Fast || lines.Any(l => l.Contains("read from its file"));
      if (read && Away(there, game.Ask("where")) < 500) report.Ok("another savegame in the slot", "loaded from its files");
      else report.Fault("another savegame in the slot", "the plugin loaded its snapshot, although the files in the slot had been replaced since");
    }

    void CutOff()
    {
      const string what = "a savegame that is cut off";
      Play(new[] { "market" });
      int slot = game.Quicksave();
      WaitForSave(slot);
      using (var world = File.OpenWrite(copy.Slot(slot) + "\\" + Savegame.WorldOf(copy.Slot(slot)) + ".SAV")) world.SetLength(world.Length / 2);
      game.Log();
      try { game.Quickload(); }
      catch (Crash) { report.Ok(what, "the engine reads it and crashes, as it does without the plugin"); return; }
      var lines = game.Log();
      if (lines.Any(l => l.Contains("previous-"))) report.Ok(what, "the plugin loaded the previous one instead");
      else if (new LoadLog(lines).Fast) report.Fault(what, "loaded from the snapshot without a word, although the next start of the game cannot load it");
      else report.Ok(what, "the engine loaded what is there");
    }

    /// <summary>One wrong byte in a savegame that is not the last one. The plugin reads its file, and has to leave to the engine what it does not understand.</summary>
    void OneByte(string folder)
    {
      Restart(folder);
      Play(new[] { "market" });
      game.Ask($"mode 1 0; save {Menu}");
      WaitForSave(Menu);
      string file = copy.Slot(Menu) + "\\" + Savegame.WorldOf(copy.Slot(Menu)) + ".SAV";
      byte[] good = File.ReadAllBytes(file), item = Encoding.ASCII.GetBytes("%\0oCItem:zCVob\0");
      int at = good.Length / 3;   // [4 length][2 version][4 number][name][class][1 version, place...]
      while (at < good.Length - 200 && !item.Select((b, i) => good[at + i] == b).All(same => same)) at++;
      if (at >= good.Length - 200) throw new Failure("no item in the savegame");
      foreach (var (part, where, known) in new[] { ("the place of an item", at + item.Length + 30, true), ("the number of an item", at - 4, false), ("the length of an item", at - 10, false), ("the class of an item", at + 4, false) })
      {
        string what = "a wrong byte in " + part;
        Play(new[] { "road", "mess 2" });
        game.Quicksave();
        var bytes = (byte[])good.Clone();
        bytes[where] ^= 0x21;
        File.WriteAllBytes(file, bytes);
        game.Log();
        bool crashed = false;
        try
        {
          game.Ask($"mode 1 0; load {Menu}");
          game.Wait(3);
        }
        catch (Crash) { crashed = true; }
        var lines = game.Log();
        bool left = lines.Any(l => l.Contains("left to the engine")), read = lines.Any(l => l.Contains("read from its file"));
        if (!left && !read) report.Fault(what, "the plugin never looked at the file, so this proves nothing");
        else if (crashed && read) report.Fault(what, "the game crashed in a load that the plugin did");
        else if (known != read) report.Fault(what, read ? "the plugin read it, although nobody can know what it means" : "the plugin left a plain value to the engine");
        else report.Ok(what, crashed ? "left to the engine, which crashes, as it does without the plugin" : read ? "loaded by the plugin" : "left to the engine, which loads it");
        if (crashed) Restart(folder);
      }
    }

    /// <summary>Null when every file is there and complete, else what is wrong.</summary>
    static string Broken(string folder, Savegame good)
    {
      try
      {
        var it = new Savegame(folder);
        if (it.Variables != good.Variables || it.Dialogs != good.Dialogs) return $"{it.Summary} instead of {good.Summary}";
        string missing = string.Join(", ", Directory.GetFiles(good.Folder).Select(Path.GetFileName).Where(f => !File.Exists(folder + "\\" + f)));
        return missing == "" ? null : "without " + missing;
      }
      catch (Exception e) when (e is Failure || e is IOException || e is ArgumentException) { return e.Message; }   // the last one: a file that is cut off
    }

    /// <summary>Name, date and picture come from SAVEINFO.SAV and THUMB.SAV. Null when the first one was written since then.</summary>
    static string Older(string folder, DateTime since)
    {
      var date = Regex.Match(File.ReadAllText(folder + @"\SAVEINFO.SAV"), @"\ndate (\d+)\.(\d+)\.(\d+) (\d+):(\d+):(\d+)").Groups.Cast<Group>().Skip(1).Select(g => int.Parse(g.Value)).ToArray();
      var written = new DateTime(date[2], date[1], date[0], date[3], date[4], date[5]);
      return written < since.AddSeconds(-2) ? $"SAVEINFO.SAV is of another savegame, from {written:yyyy-MM-dd HH:mm:ss}, so the menu shows the name, the date and the picture of that one" : null;
    }

    (Savegame Good, long Size) Baseline(string folder, params string[] first)
    {
      Restart(folder);
      Play(first.Concat(new[] { "market" }));
      game.Ask($"mode 1 0; save {Menu}");
      WaitForSave(Menu);
      Copy.CopyFolder(copy.Slot(Menu), folder + @"\good");
      return (new Savegame(folder + @"\good"), Directory.GetFiles(folder + @"\good").Sum(f => new FileInfo(f).Length));
    }

    void PowerOff(string folder, IEnumerable<double> parts)
    {
      var (good, size) = Baseline(folder);
      foreach (double part in parts)
      {
        string what = $"power off after {part * 100:0}% of a save";
        Play(new[] { "harbour", "mess 2" });
        game.Send($"disk off {(long)(size * part)}; save {Menu}");
        int code = game.End(120);
        if (code != Game.PowerOff) throw new Failure($"{what}: the game ended with code {code} instead");
        string slot = copy.Slot(Menu);
        var reasons = new[] { slot, slot + ".old", Previous(slot) }.Where(Directory.Exists).ToDictionary(Path.GetFileName, f => Broken(f, good));
        if (!reasons.ContainsValue(null)) { report.Fault(what, "no complete savegame is left: " + string.Join("; ", reasons.Select(r => r.Key + ": " + r.Value))); return; }
        Restart(folder);   // the plugin puts things right when it starts
        string broken = Broken(slot, good);
        if (broken == null) game.Ask($"load {Menu}");
        if (broken == null && game.Ask("where")["loaded"] == Menu.ToString()) report.Ok(what, "the older savegame is back and loads");
        else report.Fault(what, "after the next start the slot is still broken: " + broken);
      }
    }

    void FullDisk(string folder, IEnumerable<double> parts)
    {
      var (good, size) = Baseline(folder);
      foreach (double part in parts)
      {
        string what = $"disk full after {part * 100:0}% of a save";
        Play(new[] { "harbour", "mess 2" });
        game.Ask($"disk full {(long)(size * part)}; save {Menu}");
        WaitForSave(Menu);
        game.Ask("disk fine 0");
        string broken = Broken(copy.Slot(Menu), good);
        if (broken == null) report.Ok(what, "a complete savegame is in the slot");
        else report.Fault(what, "the slot is broken: " + broken);
      }
      var before = game.Ask($"save {Menu}; where");
      WaitForSave(Menu);
      Play(new[] { "market" });
      game.Ask($"save {Menu}");
      WaitForSave(Menu);
      string previous = Previous(copy.Slot(Menu));
      if (Broken(previous, good) is string wrong) { report.Fault("the previous savegame", wrong); return; }
      Copy.CopyFolder(previous, copy.Slot(Menu + 1));
      Restart(folder);   // the engine looks only at its start which slots there are
      game.Ask($"load {Menu + 1}");
      if (Away(before, game.Ask("where")) < 500) report.Ok("the previous savegame", "complete, and it loads");
      else report.Fault("the previous savegame", "it loads something else than what was saved before the last save");
    }

    /// <summary>The first Quicksave fails, and the next one comes before the game has told the player so.</summary>
    void AfterAFailure(string folder)
    {
      const string what = "a Quicksave right after one that failed";
      Play(new[] { "harbour" });
      game.Log();
      var saved = game.Ask($"disk full 100000; save {Menu}; sleep 5000; disk fine 0; save {Menu}; where");
      if (!game.Log().Any(l => l.StartsWith("WRONG: the savegame could not be written"))) throw new Failure(what + ": the first one did not fail, so this proves nothing");
      string said = game.Ask("messages")["text"];
      if (said.Contains("could_not_be_written") || said.Contains("Nie_uda")) report.Ok("a save that failed", "the player reads about it");
      else report.Fault("a save that failed", "the player reads nothing about it: " + said);
      WaitForSave(Menu);
      string broken = Broken(copy.Slot(Menu), new Savegame(folder + @"\good"));
      Play(new[] { "market" });
      game.Log();
      game.Ask($"load {Menu}");
      bool fast = new LoadLog(game.Log()).Fast;
      if (broken != null || Away(saved, game.Ask("where")) > 500) report.Fault(what, "the slot is not right: " + (broken ?? "it loads another place"));
      else if (!fast) report.Fault(what, "the savegame is good, but the engine had to load it: the plugin threw its snapshot away for the one before");
      else report.Ok(what, "complete, and the Quickload after it is a fast one");
    }

    /// <summary>
    /// Something ends the clone that writes a savegame: the game has to notice and to save again, on its own and before a load.
    /// A load empties the folder "current" first, and a save copies the other maps from there: CGameManager::Read_Savegame 0x42A262.
    /// </summary>
    void CloneDies() => Attempt("clone-dies", "a background save that dies, once alone and once with a load right after it", folder =>
    {
      bool been = Savegame.OtherMaps(copy.Start(First)).Any();
      Baseline(folder, been ? new string[0] : new[] { "other map", "wait 2", "way back", "wait 2" });
      if (!Savegame.OtherMaps(folder + @"\good").Any()) throw new Failure("the savegame has no other map, so this proves nothing");
      UseClone();
      foreach (bool load in new[] { false, true })
      {
        string what = "the clone that writes a save dies" + (load ? ", and a load comes at once" : "");
        Play(new[] { load ? "road" : "harbour", "mess 2" });
        game.Log();
        var began = DateTime.Now;
        var saved = game.Ask($"save {Menu}; killclone 30; where");
        if (saved["killed"] == "0") { report.Skip(what, "this plugin made none, so there was nothing to kill"); return; }
        Crash stuck = null;
        if (!load) game.Wait(3);
        else try { game.Ask($"load {Menu}"); } catch (Crash e) { stuck = e; }   // scripts and plugins complain when their file is not there
        var lines = game.Log();
        if (stuck == null && !lines.Any(l => l.StartsWith("!!! BackgroundSave"))) { report.Fault(what, "nothing in the log says that the save has failed"); continue; }
        if (stuck == null) WaitForSave(Menu); else WaitForFiles(copy.Slot(Menu));
        string broken = string.Join("; ", new[] { Savegame.Lost(copy.Slot(Menu), folder + @"\good"), Broken(copy.Slot(Menu), new Savegame(folder + @"\good")) ?? Older(copy.Slot(Menu), began), stuck?.Message }.Where(b => b != null));
        if (stuck == null && !load) { Play(new[] { "market" }); game.Ask($"load {Menu}"); }
        if (broken == "" && Away(saved, game.Ask("where")) < 500) report.Ok(what, "the game saved again, complete, and it loads");
        else report.Fault(what, "the slot is not right: " + (broken != "" ? broken : "it loads another place"));
        if (stuck != null) return;
      }
    });

    /// <summary>The engine alone writes half a savegame and says nothing at all. The line "Game saved" is a promise of the plugin.</summary>
    void Told(string folder, string trouble, string what)
    {
      Play(new[] { "road" });
      game.Ask($"{trouble}; save {Menu}");
      bool told = false;
      for (int i = 0; i < 30 && !told; i++, game.Wait(.2)) told = Regex.IsMatch(game.Ask("messages")["text"], Saved);
      WaitForSave(Menu);
      game.Ask("disk fine 0");
      string broken = Broken(copy.Slot(Menu), new Savegame(folder + @"\good"));
      if (broken == null) throw new Failure(what + ": the savegame is complete, so this proves nothing");
      if (told) report.Fault(what, "the player reads \"Game saved\", and the savegame is broken: " + broken);
      else report.Ok(what, "the savegame is broken, as in the game alone, and nothing says that it was saved");
    }

    /// <summary>No room just for the picture. The engine leaves its texture locked then, and the next picture gets the same surface and waits forever.</summary>
    void NoPicture(string folder)
    {
      const string what = "a save after one without room for its picture";
      Play(new[] { "market" });
      game.Ask($"disk picture 0; save {Menu}");
      WaitForSave(Menu);
      if (game.Ask("disk fine 0")["failed"] == "0") throw new Failure(what + ": there was room, so this proves nothing");
      var saved = game.Ask($"save {Menu}; where");
      WaitForSave(Menu);
      string broken = Broken(copy.Slot(Menu), new Savegame(folder + @"\good"));
      Play(new[] { "road" });
      game.Ask($"load {Menu}");
      if (broken == null && Away(saved, game.Ask("where")) < 500) report.Ok(what, "complete, and it loads");
      else report.Fault(what, "the slot is not right: " + (broken ?? "it loads another place"));
    }

    /// <summary>After hours of play there may be no 8 MB in a row any more, and then no thread can start.</summary>
    void NoThread(string folder)
    {
      const string what = "a Quicksave without room for another thread";
      Play(new[] { "harbour" });
      game.Ask($"save {Menu}");   // the plugin has its memory by now, as in a long game
      WaitForSave(Menu);
      Play(new[] { "road" });
      var saved = game.Ask($"nothreads 1; save {Menu}; where");
      game.Ask("frames");
      WaitForSave(Menu);
      if (game.Ask("nothreads 0")["refused"] == "0") { report.Skip(what, "this plugin starts none for a save"); return; }
      string broken = Broken(copy.Slot(Menu), new Savegame(folder + @"\good"));
      Play(new[] { "market" });
      game.Ask($"load {Menu}");
      if (broken == null && Away(saved, game.Ask("where")) < 500) report.Ok(what, "complete, and it loads");
      else report.Fault(what, "the slot is not right: " + (broken ?? "it loads another place"));
    }

    /// <summary>Somebody may have made a copy that is called "slot.old" as well. Only a marker inside makes it the plugin's.</summary>
    void OwnFolder(string folder)
    {
      const string what = "a folder of the player that is called slot.old";
      var (good, _) = Baseline(folder);
      string slot = copy.Slot(Menu), own = slot + ".old";
      Copy.CopyFolder(slot, own);
      File.WriteAllText(own + @"\mine.txt", "mine");
      string Now() => string.Join("; ", new DirectoryInfo(own).GetFiles().OrderBy(f => f.Name).Select(f => $"{f.Name} {f.Length} {f.LastWriteTimeUtc.Ticks}"));
      string before = Now();
      Play(new[] { "harbour" });
      game.Ask($"save {Menu}");
      WaitForSave(Menu);
      string broken = Broken(slot, good);
      var saved = game.Ask("where");
      Restart(folder);
      game.Ask($"load {Menu}");
      if (!Directory.Exists(own) || Now() != before) report.Fault(what, "the plugin changed it");
      else if (broken != null || Away(saved, game.Ask("where")) > 500) report.Fault(what, "the savegame next to it is not right: " + (broken ?? "it loads another place"));
      else report.Ok(what, "left alone, and the savegame next to it loads");
      Directory.Delete(own, true);
    }
  }
}
