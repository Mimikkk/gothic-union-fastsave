using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>A copy of the game made by "quicktest prepare". Nothing else is ever started or written to.</summary>
  sealed class Copy
  {
    const string Marker = ".quicktest-copy", Archolos = "TheChroniclesOfMyrtana.ini";
    const string Supported = "0655b4811e008a353ce372fde463ef00b6101f3e89be850e2f14980140447c7f";
    const long Large = 4 << 20;   // from here on a hard link instead of a copy
    // Accounts, other mods that change saves and loads, the plugin itself, and what a game leaves behind.
    static readonly Regex Unwanted = new Regex(@"^(steam_api\.dll|steam_appid\.txt|kmsteam\.dll|kmdiscord\.dll|zfastsaveload(_dev)?\.dll|zfastsaveload|log\.txt|.*\.(rpt|dmp|log)|screenshots|crashes|cache|\$templates\$)$", RegexOptions.IgnoreCase);
    static readonly Encoding Latin = Encoding.GetEncoding(28591);

    public readonly string Root;
    readonly Dictionary<string, string> about;

    public string Name => Path.GetFileName(Root);
    public string System => Root + @"\System";
    public string Saves => Root + "\\" + about["saves"];
    public string Arguments => about["arguments"];
    public bool IsArcholos => Arguments.Contains(Archolos);
    public string Own => Root + @"\.quicktest";
    public string Log => System + @"\zFastSaveLoad\zFastSaveLoad.log";
    public string[] CrashReports => Directory.Exists(System + @"\zFastSaveLoad\crash") ? Directory.GetFiles(System + @"\zFastSaveLoad\crash") : new string[0];
    /// <summary>KEY=VALUE for [ZFASTSAVELOAD] in Gothic.ini.</summary>
    public static readonly List<string> PluginSettings = new List<string>();
    public string Unsettled => Own + @"\unsettled";   // Union wants a first start, see Game.Settle
    public string Slot(int number) => Saves + (number == 0 ? @"\quicksave" : @"\savegame" + number);
    /// <summary>The savegames to start from, by the name of their map.</summary>
    public string Start(string world) => Own + @"\start\" + world;
    public string[] Starts => Directory.Exists(Own + @"\start") ? Directory.GetDirectories(Own + @"\start").Select(Path.GetFileName).ToArray() : new string[0];

    public Copy(string root)
    {
      Root = Path.GetFullPath(root).TrimEnd('\\');
      if (!File.Exists(Path.Combine(Root, Marker))) throw new Failure(Root + " was not made by \"quicktest prepare\", so it is left alone");
      about = File.ReadAllLines(Path.Combine(Root, Marker)).Select(l => l.Split(new[] { '=' }, 2)).Where(p => p.Length == 2).ToDictionary(p => p[0], p => p[1]);
    }

    public static bool IsCopy(string path)
    {
      for (string at = Path.GetDirectoryName(path); at != null; at = Path.GetDirectoryName(at))
        if (File.Exists(Path.Combine(at, Marker))) return true;
      return false;
    }

    /// <summary>savegames: folders of slots to start from. extra: folders with a System or Data folder that go on top, such as Union or GD3D11.</summary>
    public static Copy Prepare(string source, string target, List<string> savegames, List<string> extra)
    {
      (source, target) = (Path.GetFullPath(source).TrimEnd('\\'), Path.GetFullPath(target).TrimEnd('\\'));
      string exe = source + @"\System\Gothic2.exe";
      if (!File.Exists(exe)) throw new Failure("No System\\Gothic2.exe in " + source);
      using (var sha = SHA256.Create())
      using (var file = File.OpenRead(exe))
        if (!BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").Equals(Supported, StringComparison.OrdinalIgnoreCase)) throw new Failure("This Gothic2.exe is another version than the one the plugin is made for");
      if ((target + "\\").StartsWith(source + "\\", StringComparison.OrdinalIgnoreCase)) throw new Failure("The copy cannot be inside the game");
      if (Directory.Exists(target) && Directory.EnumerateFileSystemEntries(target).Any()) throw new Failure(target + " is not empty");

      bool archolos = File.Exists(source + @"\System\" + Archolos);
      string saves = archolos ? Directory.GetDirectories(source, "saves_thechroniclesofmyrtana*").Select(Path.GetFileName).FirstOrDefault() ?? "saves_thechroniclesofmyrtana_motd" : "Saves";
      Directory.CreateDirectory(target + @"\.quicktest\start");
      Directory.CreateDirectory(target + "\\" + saves + @"\current");
      File.WriteAllLines(Path.Combine(target, Marker), new[] { "saves=" + saves, "arguments=" + (archolos ? "-game:" + Archolos + " -znomusic" : "") });

      var linked = new List<string>();
      foreach (string part in new[] { "_work", "Data", "Miles", "System" }) Take(source + "\\" + part, target + "\\" + part, part != "System", linked);
      File.Copy(source + @"\vdfs.cfg", target + @"\vdfs.cfg");
      foreach (string one in extra)
        foreach (string part in new[] { "_work", "Data", "System" })
          if (Directory.Exists(one + "\\" + part)) Take(one + "\\" + part, target + "\\" + part, false, linked);
      File.WriteAllLines(target + @"\.quicktest\linked.txt", linked);

      var copy = new Copy(target);
      // One for every map, the newest one.
      if (savegames.Count == 0 && Directory.Exists(source + "\\" + saves))
        savegames = Directory.GetDirectories(source + "\\" + saves).Where(d => File.Exists(d + @"\SAVEHDR.SAV") && !d.EndsWith("\\current", StringComparison.OrdinalIgnoreCase))
          .OrderByDescending(d => File.GetLastWriteTimeUtc(d + @"\SAVEHDR.SAV")).GroupBy(Savegame.WorldOf).Select(g => g.First()).ToList();
      foreach (string slot in savegames) CopyFolder(slot, copy.Start(Savegame.WorldOf(slot)));

      // The sound is on, as in a real game, because it is part of what a load does. Nobody hears it, see mute() in quicklab.
      Edit(copy.System + @"\Gothic.ini", "SOUND", "soundEnabled=1", "soundVolume=0", "musicVolume=0", "musicEnabled=0");
      Edit(copy.System + @"\Gothic.ini", "GAME", "playLogoVideos=0");
      if (File.Exists(copy.System + @"\SystemPack.ini"))
      {
        Edit(copy.System + @"\SystemPack.ini", "DEBUG", "TerminateProcessHotkey=False");   // Alt+F4 belongs to the player
      }
      if (Directory.Exists(copy.System + @"\GD3D11"))
      {
        Edit(copy.Settings, "General", "EnableAutoupdates=0", "MetalReflections=1");   // without the last one D3D12 does not start
        Edit(copy.Settings, "Display", "VSync=0");
      }
      foreach (string ini in copy.Inis) { Directory.CreateDirectory(copy.Own + @"\ini"); File.Copy(ini, copy.Own + @"\ini\" + Path.GetFileName(ini)); }
      return copy;
    }

    string Settings => System + @"\GD3D11\UserSettings.ini";
    IEnumerable<string> Inis => new[] { System + @"\Gothic.ini", System + @"\SystemPack.ini", Settings }.Where(File.Exists);

    /// <summary>"none" for the game's own renderer. What GD3D11 supports depends on its version.</summary>
    public string[] Renderers => !File.Exists(Own + @"\ddraw.dll") && !File.Exists(System + @"\ddraw.dll") ? new[] { "none" }
      : File.Exists(System + @"\dxcompiler.dll") ? new[] { "D3D11", "D3D12", "none" } : new[] { "D3D11", "none" };

    /// <summary>The same settings for every start, whatever the game wrote last time.</summary>
    public void Configure(string renderer)
    {
      foreach (string ini in Directory.GetFiles(Own + @"\ini")) File.Copy(ini, Inis.First(i => Path.GetFileName(i) == Path.GetFileName(ini)), true);
      // A test needs no more frames than that, and the computer stays cool and quiet. Only a measurement gets all of them.
      string most = Game.Measuring ? "0" : "30";
      if (File.Exists(System + @"\SystemPack.ini")) Edit(System + @"\SystemPack.ini", "PARAMETERS", "FPS_Limit=" + most);
      if (File.Exists(Settings)) Edit(Settings, "General", "FpsLimit=" + most);
      Edit(System + @"\Gothic.ini", "ZUTILITIES", "PrintQuickSaveLoadInfo=0");
      // The plugin starts with its defaults, whatever the player has set, and with what "--set" says.
      Drop(System + @"\Gothic.ini", "ZFASTSAVELOAD");
      if (PluginSettings.Count > 0) Edit(System + @"\Gothic.ini", "ZFASTSAVELOAD", PluginSettings.ToArray());
      string on = System + @"\ddraw.dll", off = Own + @"\ddraw.dll";
      if (renderer == "none" && File.Exists(on)) File.Move(on, off);
      if (renderer != "none" && File.Exists(off)) File.Move(off, on);
      if (renderer != "none") Edit(Settings, "Display", "GraphicsAPI=" + renderer);
      if (renderer == "D3D12") Edit(Settings, "General", "AtmosphericScattering=0");   // the engine's whole sky, which was too much for a Quicksave
    }

    /// <summary>Puts the plugin where Union looks for it, or takes it away. Its log and its crash reports begin anew, the cache of the world stays.</summary>
    public void Install(string plugin)
    {
      string autorun = System + @"\Autorun", own = System + @"\zFastSaveLoad";
      Directory.CreateDirectory(autorun);
      foreach (string old in Directory.GetFiles(autorun, "zFastSaveLoad*.dll")) File.Delete(old);
      foreach (string old in new[] { Log, own + @"\state.bin", own + @"\metrics.csv" }.Where(File.Exists)) File.Delete(old);
      if (Directory.Exists(own + @"\crash")) Directory.Delete(own + @"\crash", true);
      if (plugin != null) File.Copy(plugin, autorun + @"\zFastSaveLoad.dll");
    }

    public bool HasWorldCache => Directory.Exists(System + @"\zFastSaveLoad\world") && Directory.GetFiles(System + @"\zFastSaveLoad\world", "*.bin").Length > 0;
    /// <summary>The first load of a map without it takes longer, and the plugin works everything out itself.</summary>
    public void ForgetWorldCache() { if (Directory.Exists(System + @"\zFastSaveLoad\world")) Directory.Delete(System + @"\zFastSaveLoad\world", true); }

    /// <summary>The files that the copy shares with the player's game have to stay as they were.</summary>
    public void CheckLinks()
    {
      foreach (string line in File.ReadAllLines(Own + @"\linked.txt"))
      {
        string[] p = line.Split('|');
        var file = new FileInfo(Root + "\\" + p[0]);
        if (!file.Exists || file.Length != long.Parse(p[1]) || file.LastWriteTimeUtc.Ticks != long.Parse(p[2])) throw new Failure(p[0] + " changed. The copy shares it with your game, so check your game's files and prepare a new copy");
      }
    }

    static void Take(string from, string to, bool link, List<string> linked)
    {
      Directory.CreateDirectory(to);
      foreach (string file in Directory.GetFiles(from))
      {
        string name = Path.GetFileName(file), target = to + "\\" + name;
        if (Unwanted.IsMatch(name)) continue;
        if (File.Exists(target)) File.Delete(target);
        var info = new FileInfo(file);
        if (link && info.Length >= Large && CreateHardLink(target, file, IntPtr.Zero)) linked.Add($"{RelativeTo(target)}|{info.Length}|{info.LastWriteTimeUtc.Ticks}");
        else { File.Copy(file, target); File.SetAttributes(target, FileAttributes.Normal); }
      }
      foreach (string folder in Directory.GetDirectories(from))
        if (!Unwanted.IsMatch(Path.GetFileName(folder))) Take(folder, to + "\\" + Path.GetFileName(folder), link, linked);
    }

    static string RelativeTo(string path)
    {
      for (string at = Path.GetDirectoryName(path); at != null; at = Path.GetDirectoryName(at))
        if (File.Exists(Path.Combine(at, Marker))) return path.Substring(at.Length + 1);
      throw new Failure(path + " is in no copy");
    }

    public static void CopyFolder(string from, string to)
    {
      if (Directory.Exists(to)) Directory.Delete(to, true);
      Directory.CreateDirectory(to);
      foreach (string file in Directory.GetFiles(from)) File.Copy(file, to + "\\" + Path.GetFileName(file));
    }

    /// <summary>Takes a section away.</summary>
    internal static void Drop(string path, string section)
    {
      bool inside = false;
      var rest = new List<string>();
      foreach (string line in File.ReadAllLines(path, Latin))
      {
        if (line.TrimStart().StartsWith("[")) inside = line.Trim().Equals("[" + section + "]", StringComparison.OrdinalIgnoreCase);
        if (!inside) rest.Add(line);
      }
      File.WriteAllLines(path, rest, Latin);
    }

    /// <summary>Sets keys of one section and leaves every other line as it is.</summary>
    internal static void Edit(string path, string section, params string[] pairs)
    {
      var lines = File.Exists(path) ? File.ReadAllLines(path, Latin).ToList() : new List<string>();
      int start = lines.FindIndex(l => l.Trim().Equals("[" + section + "]", StringComparison.OrdinalIgnoreCase));
      if (start < 0) { lines.Add("[" + section + "]"); start = lines.Count - 1; }
      foreach (string pair in pairs)
      {
        string key = pair.Split('=')[0];
        int end = lines.FindIndex(start + 1, l => l.TrimStart().StartsWith("["));
        int at = lines.FindIndex(start + 1, (end < 0 ? lines.Count : end) - start - 1, l => l.Split('=')[0].Trim().Equals(key, StringComparison.OrdinalIgnoreCase));
        if (at < 0) lines.Insert(start + 1, pair); else lines[at] = pair;
      }
      File.WriteAllLines(path, lines, Latin);
    }

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool CreateHardLink(string name, string existing, IntPtr security);
  }
}
