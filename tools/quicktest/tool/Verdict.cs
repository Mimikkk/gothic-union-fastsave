using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace QuickTest
{
  /// <summary>
  /// Is the game after our work the same as after the engine's? What differs between two runs of the engine is chance. Of the rest,
  /// a rule can excuse a difference (Rules.cs, each with its reason). Whatever is left is a fault.
  /// </summary>
  sealed class Verdict
  {
    // Every one of these has its own name, so chance in one says nothing about another.
    static readonly string[] Single = { "sym", "variable", "dialog", "info", "quest", "log", "mission", "guild", "room", "data" };
    const int Many = 5;

    public sealed class Fault
    {
      public string Section, Class, Field;
      public bool AsSaved;   // the value of the time of the save, which a load of the engine changes
      public Rule Elsewhere;   // excuses it only for a Quickload that keeps the world
      public readonly List<Change> Examples = new List<Change>();
    }

    public readonly List<Fault> Faults = new List<Fault>();
    readonly Dictionary<Rule, int> excused = new Dictionary<Rule, int>();
    readonly Dictionary<string, int> random = new Dictionary<string, int>();
    public int Count => Faults.Sum(f => f.Examples.Count);

    /// <summary>saved: the state when the savegame was written, for the rules that need it. May be null. asBefore: like that is right as well. first: the same savegame as the first load of a game without the plugin, which is just as right. kept: which of ours come from the Quickload that keeps the world; most rules are only for those. more: other games without the plugin, whose exact values are chance too.</summary>
    public static Verdict Of(IList<Func<Snapshot>> engine, IEnumerable<Func<Snapshot>> ours, Func<Snapshot> saved = null, bool asBefore = false, Func<Snapshot> first = null, bool[] kept = null, IList<Func<Snapshot>> more = null)
    {
      var verdict = new Verdict();
      var basis = engine[0]();
      // A dump has 130 MB, so all of them at once would not fit.
      var changes = engine.Skip(1).Concat(ours).Append(saved ?? (() => basis)).AsParallel().AsOrdered().WithDegreeOfParallelism(2).Select(one => Snapshot.Compare(basis, one())).ToList();
      var chance = new HashSet<(string, string, string, string)>();
      var engines = changes.Take(engine.Count - 1).SelectMany(all => all).ToList();
      foreach (var c in engines) chance.Add((c.Section, c.Class, c.Field, c.Name));
      var bags = engines.Where(c => c.Field.StartsWith("inventory")).ToLookup(c => c.Name, c => c.Before + c.After);
      var kinds = chance.GroupBy(c => (c.Item1, c.Item2, Plain(c.Item3))).ToDictionary(g => g.Key, g => g.Count());
      var moving = new HashSet<string>(chance.Where(c => c.Item3 == "pos" || c.Item3 == "trafoObjToWorld").Select(c => c.Item4));
      var apart = new HashSet<string>(moving);
      var then = new Dictionary<(string, string, string, string), string>();
      foreach (var c in changes.Last()) then[(c.Section, c.Class, c.Field, c.Name)] = c.After;
      moving.UnionWith(changes.Last().Where(c => c.Field == "pos" || c.Field == "trafoObjToWorld").Select(c => c.Name));

      var waiting = changes.Last().Where(c => c.Field == "savedOtherVob" && c.Before == "-").ToLookup(c => c.After.TrimStart('@'));   // by who set the trigger off

      var fresh = new Dictionary<(string, string, string, string), string>();
      if (first != null) foreach (var c in Snapshot.Compare(basis, first())) fresh[(c.Section, c.Class, c.Field, c.Name)] = c.After;

      // Read only when something is left: what one more game without the plugin has exactly like this is chance as well.
      var elsewhere = new Lazy<HashSet<(string, string, string, string, string)>>(() => new HashSet<(string, string, string, string, string)>((more ?? new Func<Snapshot>[0])
        .SelectMany(one => Snapshot.Compare(basis, one())).Select(c => (c.Section, c.Class, c.Field, c.Name, c.After))));

      int number = 0;
      foreach (var one in changes.Take(changes.Count - 1).Skip(engine.Count - 1))
      {
        bool lives = kept != null && kept[number++];
        var alone = new HashSet<string>(one.Where(c => c.Field == "MISSING" || c.Field == "EXTRA").Select(c => c.Name));
        foreach (var c in one)
        {
          if (c.Section == "list" && c.Field == "members" && Rules.Listed(c.Before).Concat(Rules.Listed(c.After)).All(alone.Contains)) continue;   // each one is judged by itself
          kinds.TryGetValue((c.Section, c.Class, c.Plain), out int others);
          if (chance.Contains((c.Section, c.Class, c.Field, c.Name)) || others >= Many && !Single.Contains(c.Section)) { Add(verdict.random, $"{c.Section} {c.Class} {c.Plain}"); continue; }
          if (c.Field == "body.velocity" && apart.Contains(c.Name)) { Add(verdict.random, $"{c.Section} {c.Class} {c.Plain}"); continue; }   // runs, and is elsewhere in each game alone
          if (Drained(c, bags[c.Name])) { Add(verdict.random, $"{c.Section} {c.Class} {c.Plain}"); continue; }
          bool asSaved = then.TryGetValue((c.Section, c.Class, c.Field, c.Name), out string before) && (before == c.After || c.Field == "MISSING" || c.Field == "EXTRA");
          if (Rules.For(c, asSaved, moving.Contains(c.Name), asSaved && asBefore, lives) is Rule rule) { Add(verdict.excused, rule); continue; }
          if (lives && c.Field == "refs" && int.TryParse(c.Before, out int theirs) && int.TryParse(c.After, out int mine) && theirs > mine && theirs - mine == waiting[c.Name].Count()) { Add(verdict.excused, Rules.Waiting); continue; }
          if (fresh.TryGetValue((c.Section, c.Class, c.Field, c.Name), out string there) && there == c.After) { Add(verdict.excused, Rules.FirstLoad); continue; }
          if (elsewhere.Value.Contains((c.Section, c.Class, c.Field, c.Name, c.After))) { Add(verdict.random, $"{c.Section} {c.Class} {c.Plain}"); continue; }
          var fault = verdict.Faults.FirstOrDefault(f => (f.Section, f.Class, f.Field, f.AsSaved) == (c.Section, c.Class, c.Plain, asSaved));
          if (fault == null) verdict.Faults.Add(fault = new Fault { Section = c.Section, Class = c.Class, Field = c.Plain, AsSaved = asSaved, Elsewhere = lives ? null : Rules.For(c, asSaved, moving.Contains(c.Name), asSaved && asBefore, true) });
          if (!fault.Examples.Any(e => e.Name == c.Name && e.Field == c.Field)) fault.Examples.Add(c);
        }
      }
      verdict.Faults.Sort((a, b) => a.AsSaved != b.AsSaved ? a.AsSaved.CompareTo(b.AsSaved) : b.Examples.Count.CompareTo(a.Examples.Count));
      return verdict;
    }

    /// <summary>
    /// Every savegame takes one tool away from somebody who has gathered several at work, so three in a row hold 3, 2 and 1 of them. Only
    /// for things that the two savegames of the engine do not agree on either.
    /// </summary>
    internal static bool Drained(Change c, IEnumerable<string> engines)
    {
      if (c.Field != "inventoryPacked" && c.Field != "inventory2.packString" || !engines.Any()) return false;
      var counts = new Dictionary<string, int>();
      foreach (var (bag, sign) in new[] { (c.Before, 1), (c.After, -1) })
        foreach (string[] thing in bag.Split(',').Select(t => t.Split(':')))
        {
          if (thing.Length != 2 || !int.TryParse(thing[1], out int n)) return false;
          counts.TryGetValue(thing[0], out int before);
          counts[thing[0]] = before + sign * n;
        }
      return counts.All(t => t.Value == 0 || Math.Abs(t.Value) <= 2 && engines.Any(e => e.Contains(t.Key)));
    }

    static string Plain(string field) => new Change { Field = field }.Plain;
    static void Add<T>(Dictionary<T, int> to, T what) { to.TryGetValue(what, out int n); to[what] = n + 1; }

    public void Write(TextWriter to, string left = "engine", string right = "plugin")
    {
      to.WriteLine(Faults.Count == 0 ? "No difference that matters." : $"{Count} differences of {Faults.Count} kinds:");
      foreach (var f in Faults)
      {
        to.WriteLine($"  {f.Section} {f.Class} {f.Field}: {f.Examples.Count}{(f.AsSaved ? ", as when it was saved, but a normal load changes it" : "")}");
        if (f.Elsewhere != null) to.WriteLine("      a Quickload that keeps the world may do this: " + f.Elsewhere.Reason);
        foreach (var e in f.Examples.Take(6)) to.WriteLine($"      {Cut(e.Name, 110)}{(e.Field == f.Field ? "" : " " + e.Field)}: {left} {Cut(e.Before, 200)} | {right} {Cut(e.After, 200)}");
      }
      if (excused.Count > 0) to.WriteLine("Excused by a rule (Rules.cs):");
      foreach (var e in excused.OrderByDescending(e => e.Value)) to.WriteLine($"  {e.Value,6} {e.Key.Section} {e.Key.Class} {e.Key.Field}: {e.Key.Reason}");
      if (random.Count > 0) to.WriteLine("Chance, the engine alone gives two different values as well:");
      foreach (var e in random.OrderByDescending(e => e.Value)) to.WriteLine($"  {e.Value,6} {e.Key}");
    }

    internal static string Cut(string s, int n) => s.Length > n ? s.Substring(0, n) + "..." : s;
  }
}
