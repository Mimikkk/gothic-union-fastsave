using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>All files of a slot as they are on the disk, read without the game.</summary>
  sealed class Savegame
  {
    static readonly Encoding Latin = Encoding.GetEncoding(28591);
    public readonly string Folder, World;
    public readonly int Characters, Items, Variables, Dialogs, Quests;
    public readonly Snapshot Content;

    public string Summary => $"{Characters} characters, {Items} items, {Variables} script values, {Dialogs} dialogs, {Quests} quests";

    public Savegame(string folder, bool picture = true)
    {
      Folder = folder;
      World = WorldOf(folder);
      var memory = new MemoryStream();
      var to = new StreamWriter(memory, Latin, 1 << 16);
      foreach (string path in Directory.GetFiles(folder).OrderBy(p => p, StringComparer.OrdinalIgnoreCase))
      {
        string name = Path.GetFileName(path).ToUpperInvariant();
        if (name == "UNFINISHED.TMP" || name == "FINISHED.TMP") continue;   // marks of a save that is not complete, see Check.Busy
        byte[] bytes = File.ReadAllBytes(path);
        if (bytes.Length == 0) throw new Failure(name + " is empty");
        if (name == World + ".SAV")
        {
          var world = new World(bytes, name);
          (Characters, Items) = (world.Characters, world.Items);
          world.Write(to);
        }
        else if (name == "SAVEDAT.SAV") (Variables, Dialogs, Quests) = Scripts(bytes, to);
        else if (name == "THUMB.SAV") { if (picture) Picture(bytes, to); }
        else if (IsText(bytes))
        {
          string[] lines = Latin.GetString(bytes).Replace("\r", "").Split('\n');
          for (int i = 0; i < lines.Length; i++) to.Write($"file\t{name}:{i + 1}\ttext={lines[i].Trim().Replace('\t', ' ')}\n");
        }
        else   // another map, copied as it is
          using (var sha = SHA256.Create()) to.Write($"file\t{name}\tsize={bytes.Length}\tcontent={BitConverter.ToString(sha.ComputeHash(Undated(bytes)))}\n");
      }
      to.Flush();
      if (Characters == 0 || Dialogs == 0) throw new Failure($"{folder} is not complete: {Summary}");
      Content = new Snapshot(memory.GetBuffer(), (int)memory.Length);
    }

    /// <summary>The files of the maps where the hero is not. They only exist for maps that he has visited.</summary>
    public static string[] OtherMaps(string folder)
    {
      string here = WorldOf(folder) + ".SAV";
      return Directory.GetFiles(folder, "*.SAV").Where(f => Head(f).Contains("oCWorld:zCWorld")).Select(f => Path.GetFileName(f).ToUpperInvariant()).Where(f => f != here).OrderBy(f => f).ToArray();
    }

    static string Head(string file)
    {
      var bytes = new byte[400];
      using (var from = File.OpenRead(file)) return Latin.GetString(bytes, 0, from.Read(bytes, 0, bytes.Length));
    }

    /// <summary>What happened to the maps that the hero has visited before, or null: a save copies them as they are.</summary>
    public static string Lost(string folder, string good)
    {
      var gone = OtherMaps(good).Where(f => !File.Exists($@"{folder}\{f}") || !File.ReadAllBytes($@"{folder}\{f}").SequenceEqual(File.ReadAllBytes($@"{good}\{f}"))).ToArray();
      return gone.Length == 0 ? null : "what the hero did on other maps is lost: " + string.Join(", ", gone);
    }

    /// <summary>The map where the hero is. SAVEINFO.SAV only has the name that the player reads.</summary>
    public static string WorldOf(string folder)
    {
      string head = File.Exists(folder + @"\SAVEHDR.SAV") ? File.ReadAllText(folder + @"\SAVEHDR.SAV", Latin).Trim() : "";
      if (head == "") throw new Failure(folder + " is not a savegame: SAVEHDR.SAV names no map");
      return Path.GetFileNameWithoutExtension(head).ToUpperInvariant();
    }

    static bool IsText(byte[] bytes) => !Latin.GetString(bytes, 0, Math.Min(bytes.Length, 100)).Contains("\nBIN") && Array.IndexOf(bytes, (byte)0) < 0;

    /// <summary>Without the date in the head.</summary>
    static byte[] Undated(byte[] bytes)
    {
      var date = Regex.Match(Latin.GetString(bytes, 0, Math.Min(bytes.Length, 300)), @"\ndate [^\n]*\nuser [^\n]*");
      return bytes.Take(date.Index).Concat(bytes.Skip(date.Index + date.Length)).ToArray();
    }

    /// <summary>The picture in 8 x 8 cells: it is drawn again for every savegame, and moving leaves are no difference.</summary>
    static void Picture(byte[] bytes, TextWriter to)
    {
      const int head = 36, side = 256;
      var cells = new int[64];
      for (int i = 0; head + 2 * i + 1 < bytes.Length && i < side * side; i++)
      {
        int c = bytes[head + 2 * i] | bytes[head + 2 * i + 1] << 8;
        cells[i / side / 32 * 8 + i % side / 32] += ((c >> 11) * 2 + (c >> 5 & 63) + (c & 31) * 2) * 4 / 3;
      }
      to.Write($"picture\tTHUMB.SAV\tsize={bytes.Length}\tcells={string.Join(",", cells.Select(c => c / 1024))}\n");
    }

    /// <summary>SAVEDAT.SAV: dialogs, quests, script variables and the rest, each under its own name.</summary>
    internal static (int Variables, int Dialogs, int Quests) Scripts(byte[] bytes, TextWriter to)
    {
      int variables = 0, dialogs = 0, quests = 0, rest = 0;
      string told = null, pending = "";
      var lines = new StringBuilder();
      void Begin(string line) { if (pending != "") to.Write(pending + "\n"); pending = line; }
      foreach (var (name, value) in Entries(bytes))
      {
        if (name == "Told") told = value;
        else if (name == "InstName" && told != null) { Begin($"dialog\t{value}\ttold={told}\tnumber={++dialogs}"); told = null; }
        else if (name == "TOPICDESCRIPTION") { Begin($"quest\t{value}\tnumber={++quests}"); rest = 0; }
        else if (name.StartsWith("TOPIC") || name == "ENTRYDESCRIPTION") pending += $"\t{name.ToLowerInvariant()}{(name[0] == 'E' ? $"[{rest++}]" : "")}={value}";
        else if (Regex.IsMatch(name, @"^symName\d+$")) Begin("variable\t" + value);
        else if (Regex.IsMatch(name, @"^symName\d+cnt$")) pending += "\tcount=" + value;
        else if (Regex.Match(name, @"^symValue\d+_(\d+)$") is var m && m.Success) { variables++; pending += $"\tv[{m.Groups[1].Value}]={value}"; }
        else { Begin(""); to.Write($"data\t{name}\tv={value}\n"); }
      }
      Begin("");
      return (variables, dialogs, quests);
    }

    /// <summary>Archolos writes ASCII, plain Gothic II BIN_SAFE.</summary>
    internal static IEnumerable<(string Name, string Value)> Entries(byte[] b)
    {
      string head = Latin.GetString(b, 0, Math.Min(b.Length, 400));
      string Clean(string s) => s.Replace('\t', ' ').Replace('\n', ' ').Replace("\r", "");
      if (!head.Contains("BIN_SAFE"))
      {
        foreach (string line in Latin.GetString(b).Split('\n').SkipWhile(l => l.Trim() != "END").Skip(1))
          if (Regex.Match(line, @"^\s*([^=]+)=(\w+):(.*?)\r?$") is var m && m.Success) yield return (m.Groups[1].Value, Clean(m.Groups[3].Value));
        yield break;
      }
      int at = head.IndexOf("END\n") + 4;
      if (at < 4 || at + 12 > b.Length) throw new Failure("SAVEDAT.SAV is cut off");
      int table = BitConverter.ToInt32(b, at + 8);
      if (table < at || table + 4 > b.Length) throw new Failure("SAVEDAT.SAV is cut off");
      var names = new Dictionary<int, string>();
      for (int i = 0, p = table + 4, n = BitConverter.ToInt32(b, table); i < n; i++)
      {
        int size = BitConverter.ToUInt16(b, p);
        names[BitConverter.ToUInt16(b, p + 2)] = Latin.GetString(b, p + 8, size);
        p += 8 + size;
      }
      string name = "?";
      for (int p = at + 12; p < table;)
      {
        int kind = b[p++];
        string Floats(int n) => string.Join(",", Enumerable.Range(0, n).Select(i => BitConverter.ToSingle(b, p + 4 * i).ToString("R", CultureInfo.InvariantCulture)));
        switch (kind)
        {
          case 0x12: name = names[BitConverter.ToInt32(b, p)]; p += 4; break;
          case 1: case 9: case 0x10:
            int size = BitConverter.ToUInt16(b, p);
            yield return (name, kind == 1 ? Clean(Latin.GetString(b, p + 2, size)) : BitConverter.ToString(b, p + 2, size).Replace("-", ""));
            p += 2 + size;
            break;
          case 3: yield return (name, Floats(1)); p += 4; break;
          case 4: yield return (name, b[p].ToString()); p += 1; break;
          case 5: yield return (name, BitConverter.ToUInt16(b, p).ToString()); p += 2; break;
          case 7: yield return (name, Floats(3)); p += 12; break;
          case 2: case 6: case 8: case 0x11: yield return (name, BitConverter.ToInt32(b, p).ToString()); p += 4; break;
          default: throw new Failure($"SAVEDAT.SAV: unknown type {kind:X} at {p - 1:X}");
        }
      }
    }
  }
}
