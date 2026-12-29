using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>One difference. Class is the kind of object, Field may have an index like "aivars[3]".</summary>
  sealed class Change
  {
    public string Section, Class, Field, Name, Before, After;
    public string Plain => Regex.Replace(Field, @"\[\d+\]", "[]");
  }

  /// <summary>
  /// Text with one object in a line: section, name, field=value... with tabs between them. The library in the game writes the state of
  /// the game like this (state.cpp), and Savegame.cs turns the files of a savegame into the same, so both are compared here.
  /// </summary>
  sealed unsafe class Snapshot
  {
    struct Piece { public ulong Hash; public int Start, Length; }

    static readonly Encoding Latin = Encoding.GetEncoding(28591);
    readonly byte[] text;
    readonly List<Piece> lines = new List<Piece>();

    public Snapshot(byte[] text, int length = -1)
    {
      this.text = text;
      Split(0, length < 0 ? text.Length : length, (byte)'\n', lines);
    }

    public static Snapshot Read(string path)
    {
      var all = new Snapshot(File.ReadAllBytes(path));
      if (all.lines.Count == 0) throw new Failure(Path.GetFileName(path) + " is empty");
      if (all.lines.Count < 3 && all.Text(all.lines[0]).StartsWith("CRASH")) throw new Failure("reading the state of the game crashed: " + all.Text(all.lines[0]));
      return all;
    }

    public IEnumerable<string> Lines(string section) =>
      lines.Where(l => l.Length > section.Length && text[l.Start + section.Length] == '\t' && Latin.GetString(text, l.Start, section.Length) == section).Select(Text);

    string Text(Piece p) => Latin.GetString(text, p.Start, p.Length);

    void Split(int from, int to, byte end, List<Piece> into)
    {
      fixed (byte* t = text)
        for (int at = from; at < to;)
        {
          int start = at;
          ulong hash = 14695981039346656037;
          for (; at < to && t[at] != end; at++) hash = (hash ^ t[at]) * 1099511628211;
          if (at > start) into.Add(new Piece { Hash = hash ^ hash >> 29, Start = start, Length = at - start });
          at++;
        }
    }

    /// <summary>The pieces that one side has more often than the other.</summary>
    static void Remove(List<Piece> a, List<Piece> b, out List<Piece> onlyA, out List<Piece> onlyB)
    {
      var count = new Dictionary<ulong, int>(a.Count);
      foreach (var p in a) { count.TryGetValue(p.Hash, out int n); count[p.Hash] = n + 1; }
      onlyB = new List<Piece>();
      foreach (var p in b)
        if (count.TryGetValue(p.Hash, out int n) && n > 0) count[p.Hash] = n - 1; else onlyB.Add(p);
      onlyA = new List<Piece>();
      foreach (var p in a)
        if (count[p.Hash] > 0) { count[p.Hash]--; onlyA.Add(p); }
    }

    sealed class Line
    {
      public Snapshot From;
      public string Section, Name;
      public List<Piece> Fields = new List<Piece>();
      HashSet<ulong> hashes;
      Dictionary<string, string> values;
      List<(ulong Hash, int Weight)> weights;
      HashSet<ulong> Hashes => hashes ??= new HashSet<ulong>(Fields.Select(f => f.Hash));

      /// <summary>How much two objects agree. What a rule may excuse counts little, or two sheep in one place change roles. The place decides between twins.</summary>
      public int Common(Line other)
      {
        weights ??= Fields.Select(f => (f.Hash, FieldOf(From.Text(f)) is var field && !Rules.Covered(Section, Class, field) ? 1000 : field is "trafoObjToWorld" or "pos" ? 300 : 1)).ToList();
        return weights.Sum(w => other.Hashes.Contains(w.Hash) ? w.Weight : 0);
      }

      public Line(Snapshot from, Piece p)
      {
        From = from;
        from.Split(p.Start, p.Start + p.Length, (byte)'\t', Fields);
        Section = from.Text(Fields[0]);
        Name = Fields.Count > 1 ? from.Text(Fields[1]) : "";
        Fields.RemoveRange(0, Math.Min(2, Fields.Count));
      }

      public string this[string field]
      {
        get
        {
          values ??= Fields.Select(From.Text).GroupBy(FieldOf).ToDictionary(g => g.Key, g => g.First().Substring(Math.Min(g.Key.Length + 1, g.First().Length)));
          return values.TryGetValue(field, out string value) ? value : null;
        }
      }

      /// <summary>Whoever is asleep is a class of its own: the engine sets most of it anew when it wakes up. So is a body that lies there.</summary>
      public string Class => IsObject ? this["class"] + (this["state"] is "asleep" or "dead" ? "/" + this["state"] : "") : Section == "game" ? Name : "";
      public bool IsObject => Section == "vob" || Section == "obj";
      public string Kind => Regex.Replace(Name, @"@-?\d+,-?\d+,-?\d+", "");
      public string Short { get { string all = string.Join(" ", Fields.Take(12).Select(From.Text)); return all.Length > 200 ? all.Substring(0, 200) : all; } }
    }

    public static List<Change> Compare(Snapshot a, Snapshot b)
    {
      var changes = new List<Change>();
      Remove(a.lines, b.lines, out var goneLines, out var newLines);
      List<Line> gone = goneLines.ConvertAll(p => new Line(a, p)), added = newLines.ConvertAll(p => new Line(b, p));
      Pair(ref gone, ref added, l => l.Section + "\t" + l.Name, changes);
      // The same thing in another place has another name.
      Pair(ref gone, ref added, l => l.IsObject ? l.Section + "\t" + l.Kind : null, changes);
      foreach (var l in gone) changes.Add(new Change { Section = l.Section, Class = l.Class, Field = "MISSING", Name = l.Name, Before = l.Short, After = "-" });
      foreach (var l in added) changes.Add(new Change { Section = l.Section, Class = l.Class, Field = "EXTRA", Name = l.Name, Before = "-", After = l.Short });
      return changes;
    }

    /// <summary>Compares lines with the same key and takes them out of the lists. Of several, those that agree the most belong together.</summary>
    static void Pair(ref List<Line> a, ref List<Line> b, Func<Line, string> key, List<Change> changes)
    {
      var others = b.Where(l => key(l) != null).GroupBy(key).ToDictionary(g => g.Key, g => g.ToList());
      var paired = new HashSet<Line>();
      foreach (var group in a.Where(l => key(l) != null).GroupBy(key))
      {
        if (!others.TryGetValue(group.Key, out var there)) continue;
        var here = group.ToList();
        var pairs = here.Count * there.Count == 1 ? new[] { (One: here[0], Other: there[0], Common: 0) }.ToList()
          : here.Take(300).SelectMany(x => there.Take(300).Select(y => (One: x, Other: y, Common: y.Common(x)))).OrderByDescending(p => p.Common).ToList();
        foreach (var (one, other, _) in pairs)
        {
          if (paired.Contains(one) || paired.Contains(other)) continue;
          paired.Add(one);
          paired.Add(other);
          Differences(one, other, changes);
        }
      }
      a = a.Where(l => !paired.Contains(l)).ToList();
      b = b.Where(l => !paired.Contains(l)).ToList();
    }

    static void Differences(Line a, Line b, List<Change> changes)
    {
      string type = a.Class;
      void Add(string field, string before, string after) =>
        changes.Add(new Change { Section = a.Section, Class = type, Field = field, Name = a.Name, Before = before, After = after });
      Remove(a.Fields, b.Fields, out var gone, out var added);
      if (a.Section == "list")
      {
        string[] x = string.Join("\t", a.Fields.Select(a.From.Text)).Split(';'), y = string.Join("\t", b.Fields.Select(b.From.Text)).Split(';');
        List<string> less = Without(x, y), more = Without(y, x);
        foreach (var names in new[] { less, more }) names.RemoveAll(n => n.StartsWith("nobody/"));   // judged as objects
        if (less.Count + more.Count > 0) Add("members", less.Count + " gone: " + string.Join("; ", less.Take(40)), more.Count + " new: " + string.Join("; ", more.Take(40)));
        else if (!x.SequenceEqual(y)) { int at = Enumerable.Range(0, x.Length).First(i => x[i] != y[i]); Add("order", "from place " + at + ": " + x[at], y[at]); }
        return;
      }
      var values = added.Select(b.From.Text).GroupBy(FieldOf).ToDictionary(g => g.Key, g => g.First());
      foreach (string field in gone.Select(a.From.Text).Concat(values.Values).Select(FieldOf).Distinct().ToList())
      {
        // The step of an AI state that is over says nothing.
        if (field.EndsWith("State.phase") && a[field.Replace(".phase", ".valid")] == null && b[field.Replace(".phase", ".valid")] == null) continue;
        if (a[field] == "@" + a.Name && b[field] == "@" + b.Name) continue;   // itself
        // Every load of the engine turns their order round. As a difference that would pass for chance, and hide one that is missing.
        if (field == "overlay" || field == "activeOverlays") { if (Rules.Reordered(a[field] ?? "", b[field] ?? "")) continue; }
        Add(field, a[field] ?? "-", b[field] ?? "-");
      }
    }

    static string FieldOf(string text) { int at = text.IndexOf('='); return at < 0 ? text : text.Substring(0, at); }

    internal static List<string> Without(IEnumerable<string> all, IEnumerable<string> these)
    {
      var count = these.GroupBy(s => s).ToDictionary(g => g.Key, g => g.Count());
      return all.Where(s => !count.TryGetValue(s, out int n) || (count[s] = n - 1) < 0).ToList();
    }
  }

  /// <summary>A test that cannot go on. The message is for people.</summary>
  class Failure : Exception
  {
    public Failure(string message) : base(message) { }
  }
}
