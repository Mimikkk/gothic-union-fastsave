using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>What does not fit into the chain of a scenario.</summary>
  sealed partial class Check
  {
    public static readonly Dictionary<string, Action<Check>> Others = new Dictionary<string, Action<Check>> { ["no-save"] = c => c.NoSave(), ["console-save"] = c => c.ConsoleSave(), ["told"] = c => c.Told(), ["triggers"] = c => c.Triggers(), ["damage"] = c => c.Damage(), ["clone-dies"] = c => c.CloneDies(), ["first"] = c => c.First1(), ["first-checked"] = c => c.FirstChecked(), ["turns"] = c => c.Turns(), ["far"] = c => c.Far(), ["after-loads"] = c => c.AfterLoads(), ["twenty"] = c => c.Twenty(),
      ["previous-plain"] = c => c.PreviousPlain(), ["previous-clone"] = c => c.PreviousClone(), ["previous-power"] = c => c.PreviousPower(), ["previous-disk"] = c => c.PreviousDisk(), ["previous-held"] = c => c.PreviousHeld(), ["previous-maps"] = c => c.PreviousMaps(), ["previous-many"] = c => c.PreviousMany(), ["previous-own"] = c => c.PreviousOwn(), ["previous-times"] = c => c.PreviousTimes(), ["previous-off"] = c => c.PreviousOff() };
    public static readonly string[] QuickOthers = { "no-save", "damage", "clone-dies" };
    static readonly string[] OnlyQuickload = { "triggers", "first-checked" };

    /// <summary>One of Others, or a line that says why it cannot run.</summary>
    public void Other(string name)
    {
      if (quickload || !OnlyQuickload.Contains(name)) { Others[name](this); return; }
      report.Title(name);
      report.Skip(name, "left out: it tests the Quickload that keeps the world, and this plugin has none (no export QuickloadMode)");
    }

    /// <summary>The plugin gets its memory and threads ready in the first frame, and here nothing ever needs them.</summary>
    void NoSave() => Attempt("no-save", "a new game, and out again without a single save or load", folder =>
    {
      game = Game.Start(copy, plugin, renderer, null, folder);
      game.Wait(8);
      game.Quit();   // fails with any other code than 0
      report.Ok("leaving the game", "code 0");
    });

    /// <summary>zParserExtender names a character by its place among all that were read, and a fast load reads only a few.</summary>
    void Triggers() => Attempt("triggers", "a savegame with a trigger script of zParserExtender: the engine has to load it", folder =>
    {
      const string what = "a savegame with trigger scripts", none = "TriggersNum=int:0";
      Restart(folder);
      Play(new[] { "market" });
      int slot = game.Quicksave();
      WaitForSave(slot);
      string file = copy.Slot(slot) + @"\TRIGGERS.SAV", text = File.Exists(file) ? File.ReadAllText(file) : "";
      if (text == "") { report.Skip(what, "this copy has no zParserExtender"); return; }
      if (!text.Contains(none)) throw new Failure("TRIGGERS.SAV has no line " + none);
      game.Log();
      game.Quickload(slot.ToString());
      if (!new LoadLog(game.Log()).Fast) throw new Failure("without trigger scripts it was no fast load either, so this proves nothing");
      File.WriteAllText(file, text.Replace(none, "TriggersNum=int:1"));
      try { game.Quickload(slot.ToString()); }
      catch (Failure e) when (!(e is Playing)) { game.Note("the engine stumbles over the script that is not there: " + e.Message); }
      var lines = game.Log();
      if (lines.Any(l => l.Contains("this savegame has trigger scripts")) && !lines.Any(l => l.StartsWith("cleaned:"))) report.Ok(what, "left to the engine");
      else report.Fault(what, "loaded from the snapshot, which does not know which character is meant");
    });

    const string Saved = "Game_saved|Gra_zapisana", Words = "Somebody|printed_before_the_load";

    /// <summary>What the plugin says about a Quicksave, and what is left of the words on the screen after a Quickload.</summary>
    void Told() => Attempt("told", "the line about a Quicksave", folder =>
    {
      bool Reads(string words) => Regex.IsMatch(game.Ask("messages")["text"], words);
      Restart(folder);
      Play(new[] { "market" });
      int slot = game.Quicksave();
      WaitForSave(slot);
      bool told = false;
      for (int i = 0; i < 25 && !told; i++, game.Wait(.2)) told = Reads(Saved);
      if (plugin == null) report.Skip("a Quicksave", "left out: the game alone says nothing about it");
      else if (told) report.Ok("a Quicksave", "the player reads that the game was saved");
      else report.Fault("a Quicksave", "the player reads nothing about it");
      game.Wait(5);
      if (Reads(Saved)) report.Fault("5 s later", "the line is still there");
      else report.Ok("5 s later", "it is gone");
      foreach (bool load in new[] { true, false })
      {
        game.Ask("speak 20000");
        game.Wait(.3);
        if (!Reads(Words)) { report.Fault("words on the screen", load ? "nobody says anything" : "after a load they do not show any more"); return; }
        if (!load) continue;
        game.Quickload(slot.ToString());
        game.Wait(.3);
        if (Reads(Words) && !quickload) report.Ok("a Quickload while somebody talks", "the words outlive the load, as in the game alone");
        else if (Reads(Words)) report.Fault("a Quickload while somebody talks", "the words outlive the load");
        else report.Ok("a Quickload while somebody talks", "nothing is left of the words");
      }
      report.Ok("the next words", "are there again");
    });

    /// <summary>The console and scripts save past CGameManager, so nothing tells the plugin where such a save ends.</summary>
    void ConsoleSave() => Attempt("console-save", "\"save game\" in the console, into the slot of the last Quicksave", folder =>
    {
      Restart(folder);
      Play(new[] { "market" });
      game.Ask("mode 0 0; save 2; mode 1 0; twins 3 4");
      int slot = game.Quicksave();
      WaitForSave(slot);
      Play(new[] { "harbour", "mess 2" });
      game.Log();
      var saved = game.Ask($"console 3 4 {slot}; where");
      game.Wait(2);
      string said = game.Ask("messages")["text"];
      Wrong("console", LoadLog.WrongIn(WaitForSave(slot)));
      if (said.Contains("could_not_be_written") || said.Contains("Nie_uda")) report.Fault("console", "the player is told that the savegame could not be written");
      if (Directory.Exists(copy.Slot(slot) + ".old")) report.Fault("console", "the folder of the older savegame is still there");
      Keep(folder, "saved", ("engine1", 3), ("engine2", 4), ("plugin", slot));
      Files("console", folder, "saved", quickload);
      Play(new[] { "road" });
      int loaded = game.Quickload(slot.ToString());
      if (loaded == slot && Away(saved, game.Ask("where")) < 500) report.Ok("Quickload after it", "loads what the console saved");
      else report.Fault("Quickload after it", "it loads something else than what the console saved last into this slot");
    });
  }
}
