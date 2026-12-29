using System.Collections.Generic;
using System.Linq;

namespace QuickTest
{
  /// <summary>
  /// A moment to save, and what is played before every load. Check.cs does the rest: Quicksave, fast loads, loads of the engine,
  /// and the comparison of the files and of the game's state. Steps: names of Places, "run 5", "wait 3", "save" for a Quicksave, "load" for a Quickload
  /// that is not looked at, and every order of quicklab.dll. '#' becomes another number for every load.
  /// </summary>
  sealed class Scenario
  {
    public string Name, What;
    public string Start;                       // the map of the savegame to start from, null for the first one
    public string[] Before = { };              // from the start to the save
    public string[][] Play = { new string[0] };  // before each load, in turn
    public int Fast = 2, Engine = 2;           // so many loads of each kind
    public int Mode = 1;                       // 2: the plugin compares its own results with the engine's. 5: every Quickload fails half way
    public bool OnlyQuickload;                 // about the Quickload that keeps the world, so nothing for a plugin without it
    public bool Leaves;                        // that Quickload has to leave these loads to the engine
    public bool FirstVisit;                    // the map was never loaded, so as before the save is right as well
    public bool Loaded;                        // the engine loads the savegame once more before the fast ones, so the snapshot is from that load
    public bool Other;                         // before every load another savegame is written, so it is not the last one
    public string[] After = { };               // what is played after that one
    public bool Either;                        // it may load, or leave it to the engine
    public bool Quits;                         // in the end once more: save, and leave the game at once

    static readonly Dictionary<string, string> Archolos = new Dictionary<string, string>
    {
      ["market"] = "beam VILLAGE_MARKET_EZEKIEL", ["road"] = "beam VILLAGE_PATH_171", ["harbour"] = "beam HARBOUR_MARKETSTALLBUY_01", ["house"] = "beam VILLAGE_HOUSE_02",
      ["other map"] = "level ARCHOLOS_SEWERS.ZEN,FP_M6_2_SEWERS", ["way back"] = "level ARCHOLOS_MAINLAND.ZEN,FP_SEWERS_2_M6",
    };
    static readonly Dictionary<string, string> Gothic = new Dictionary<string, string>
    {
      ["market"] = "beam NW_CITY_MERCHANT_TRADE_01", ["road"] = "beam NW_FOREST_PATH_04", ["harbour"] = "beam NW_CITY_MAINSTREET_01", ["house"] = "beam NW_CITY_BED_BOSPER",
      ["other map"] = @"level ADDON\ADDONWORLD.ZEN,ADW_ENTRANCE", ["way back"] = @"level NEWWORLD\NEWWORLD.ZEN,NW_CITY_MERCHANT_TRADE_01",
    };
    public static string Place(bool archolos, string step) => (archolos ? Archolos : Gothic).TryGetValue(step, out string order) ? order : step;

    static readonly string[] Mess = { "mess 4", "run 5" }, Chaos = { "chaos #", "mess 6", "run 5" };

    public static readonly Scenario[] All =
    {
      new Scenario { Name = "market", What = "in a crowd: people killed, things stolen, dropped and moved, new wolves, a walk", Before = new[] { "market", "mess 2" }, Play = new[] { Mess, Chaos }, Engine = 3 },
      new Scenario { Name = "at-once", What = "Quickload right after Quicksave, and leaving the game right after Quicksave", Before = new[] { "market" }, Quits = true },
      new Scenario { Name = "chaos", What = "everything a script can change, all over the map", Before = new[] { "market", "chaos 9" }, Play = new[] { Chaos } },
      new Scenario { Name = "travel", What = "through the harbour and the woods at night, so that other people wake up and fall asleep", Before = new[] { "market" }, Play = new[] { new[] { "harbour", "time 22 30", "wait 5", "road", "wait 3" } } },
      new Scenario { Name = "night", What = "saved at night, loaded at noon", Before = new[] { "house", "time 23 30", "wait 20" }, Play = new[] { new[] { "time 12 0", "mess 4", "run 5" } } },
      new Scenario { Name = "death", What = "loaded after the hero died", Before = new[] { "market", "mess 2" }, Play = new[] { new[] { "death 6", "wait 3" } } },
      new Scenario { Name = "fires", What = "lamps lit and put out against their hours, benches and fires in use", Before = new[] { "market", "time 19 50", "lamps burn use", "wait 15" }, Play = new[] { new[] { "time 12 0", "lamps burn", "wait 5" }, new[] { "time 3 0", "lamps burn use", "wait 5" } } },
      new Scenario { Name = "flames", What = "a monster that burns for good sleeps far away", Start = "NEWWORLD", Before = new[] { "road", "flames", "wait 3", "harbour", "wait 2", "save", "load engine", "wait 2" }, Play = new[] { Mess, new[] { "road", "wait 3", "harbour", "run 5" }, new[] { "wake", "wait 5", "doze", "wait 3" } } },
      new Scenario { Name = "talk", What = "loaded in the middle of a talk, after another one", Before = new[] { "market", "talks 2", "wait 2" }, Play = new[] { new[] { "talks 2", "talk 0", "wait 2" }, new[] { "talk 0", "wait 1", "skip", "wait 1" } } },
      new Scenario { Name = "fight", What = "saved with a drawn weapon, loaded while hitting", Before = new[] { "road", "arm 1", "wait 3" }, Play = new[] { new[] { "mess 3", "arm 1", "wait 2", "keys 1d+c8/400 1d+cb/400 1d+cd/400" } } },
      new Scenario { Name = "magic", What = "loaded while a spell flies", Before = new[] { "road", "arm 2", "wait 3" }, Play = new[] { new[] { "mess 3", "arm 2", "wait 3", "cast" } } },
      new Scenario { Name = "water", What = "saved while swimming", Before = new[] { "road", "swim", "wait 4" }, Play = new[] { new[] { "run 5", "mess 2" } } },
      new Scenario { Name = "in-use", What = "people at beds, benches and anvils", Before = new[] { "market", "usemob 4", "wait 8" }, Play = new[] { new[] { "usemob 4", "wait 4", "mess 4" } } },
      new Scenario { Name = "fifteen", What = "fifteen loads in a row: nothing may become more", Before = new[] { "market" }, Play = new[] { new[] { "mess 3", "run 3", "name" } }, Fast = 15, Engine = 4 },
      new Scenario { Name = "maps", What = "saved after a visit to another map", Before = new[] { "market", "other map", "run 3", "way back", "run 3" }, Play = new[] { Mess } },
      new Scenario { Name = "other-map", What = "saved on another map, at the first visit", FirstVisit = true, Before = new[] { "market", "other map", "run 3" }, Play = new[] { Mess } },
      new Scenario { Name = "come-back", What = "saved on another map that was loaded before", Before = new[] { "market", "other map", "save", "load engine", "run 3" }, Play = new[] { Mess } },
      new Scenario { Name = "far-away", What = "loaded from another map", Before = new[] { "market" }, Play = new[] { new[] { "other map", "mess 2", "wait 3" } }, Leaves = true },   // a run can end on the way back
      // The new game has the same world object and the same name, but another way net. One comes before the save, because the first
      // load after it differs from all later ones, also with the engine alone: the scripts of potions look at the hero of that moment.
      new Scenario { Name = "new-game", What = "loaded from a new game on the same map", Before = new[] { "market", "save", "newgame", "wait 5", "load engine" }, Play = new[] { new[] { "newgame", "wait 5" } }, Leaves = true },
      new Scenario { Name = "loaded", What = "the savegame was loaded by the engine and not saved in this session", Before = new[] { "market", "mess 2" }, Play = new[] { Mess, Chaos }, Fast = 4, Engine = 3, Loaded = true },
      new Scenario { OnlyQuickload = true, Name = "loaded-checked", What = "the same, and the plugin compares each of its results with the engine's", Before = new[] { "market" }, Play = new[] { Chaos }, Mode = 2, Engine = 0, Loaded = true },
      new Scenario { Name = "other", What = "not the last savegame, but the one before it", Before = new[] { "market", "mess 2" }, Play = new[] { Mess, Chaos }, Fast = 4, Engine = 3, Other = true },
      new Scenario { Name = "other-far", What = "the one before, after a long way through the harbour and the woods at night", Before = new[] { "market" }, Play = new[] { new[] { "harbour", "mess 6", "time 22 30", "wait 20", "road", "chaos #", "wait 5" } }, Fast = 3, Engine = 3, Other = true },
      new Scenario { OnlyQuickload = true, Name = "other-checked", What = "the one before, and the plugin compares each of its results with the engine's", Before = new[] { "market" }, Play = new[] { Mess, Chaos }, Mode = 2, Engine = 0, Other = true },
      new Scenario { OnlyQuickload = true, Name = "other-failure", What = "the one before, and it cannot be read back in the middle of a load: the engine has to finish it", Before = new[] { "market" }, Play = new[] { Mess }, Mode = 5, Fast = 1, Other = true, Loaded = true },   // the first load of a game takes everybody who sleeps for changed
      new Scenario { Name = "other-death", What = "the one before, after the hero died", Before = new[] { "road", "mess 6", "wait 4" }, Play = new[] { new[] { "mess 3" } }, After = new[] { "death 6", "wait 3" }, Other = true },
      new Scenario { Name = "other-away", What = "the one before, after a savegame on another map", Before = new[] { "market" }, Play = new[] { new[] { "other map", "mess 2", "run 3" } }, Other = true, Leaves = true },
      new Scenario { Name = "other-new-game", What = "the one before, after a savegame of a new game", Before = new[] { "market", "save", "newgame", "wait 5", "load engine" }, Play = new[] { new[] { "newgame", "wait 5" } }, After = new[] { "wait 2" }, Other = true, Either = true },
      new Scenario { OnlyQuickload = true, Name = "failure", What = "the snapshot cannot be read back in the middle of a load: the engine has to finish it", Before = new[] { "market" }, Play = new[] { Mess }, Mode = 5, Fast = 1 },
      new Scenario { Name = "checked", What = "the plugin compares each of its results with the engine's", Before = new[] { "market" }, Play = new[] { Chaos }, Mode = 2, Engine = 0 },
      new Scenario { Name = "end", What = "a savegame from the end of the story", Start = "ARCHOLOS_ENDGAME", Before = new[] { "run 3" }, Play = new[] { Mess } },
      new Scenario { Name = "ulryk", What = "a savegame of a small map", Start = "ARCHOLOS_ULRYK", Before = new[] { "run 3" }, Play = new[] { Mess } },
    };
    public static readonly string[] Quick = { "market" };
  }
}
