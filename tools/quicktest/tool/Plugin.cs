using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>What a file of the plugin can do, read from the file itself. A test for something that it does not have is left out.</summary>
  static class Plugin
  {
    /// <summary>The Quickload that keeps the living world. Its tests need the export "QuickloadMode" to leave single loads to the engine.</summary>
    public static bool HasQuickload(string plugin) => Has(plugin, "QuickloadMode\0") && !Off("FastKeepWorld");

    /// <summary>A sign in the corner instead of the loading screen.</summary>
    public static bool HasSign(string plugin) => Has(plugin, "LoadNotice\0") && !Off("LoadNotice");

    static bool Off(string option) => Copy.PluginSettings.Any(s => s.Replace(" ", "") == option + "=0");

    /// <summary>The older savegame stays on the disk until the new one is complete.</summary>
    public static bool KeepsPrevious(string plugin) => Has(plugin, "previous-");

    /// <summary>The option for a save that goes on while somebody plays. It was called BackgroundSave until 1.8.0, and was on by default.</summary>
    public static string WhilePlaying(string plugin) => Has(plugin, "SaveWhilePlaying\0") ? "SaveWhilePlaying" : "BackgroundSave";

    static bool Has(string plugin, string text) => plugin != null && Encoding.GetEncoding(28591).GetString(File.ReadAllBytes(plugin)).Contains(text);

    static readonly string[] Names = { "?g_optKeys@", "?g_optLetters@", "?g_optMode@", "?g_optOn@" };

    /// <summary>Where the switches of the options are, as numbers behind the start of the library: from the .map that every build puts next to it.</summary>
    public static string Switches(string plugin)
    {
      string map = Path.ChangeExtension(plugin, ".map");
      if (!File.Exists(map)) throw new Failure($"No {Path.GetFileName(map)} next to {plugin}. Every build makes one, and the test needs it to switch the options off for a moment");
      string[] lines = File.ReadAllLines(map);
      uint Number(string pattern) => lines.Select(l => Regex.Match(l, pattern)).FirstOrDefault(m => m.Success) is Match found ? uint.Parse(found.Groups[1].Value, NumberStyles.HexNumber) : throw new Failure($"{map} has no {pattern}");
      byte[] file = File.ReadAllBytes(plugin);
      if (BitConverter.ToUInt32(file, BitConverter.ToInt32(file, 0x3C) + 8) != Number(@"^\s*Timestamp is ([0-9a-f]+)")) throw new Failure($"{map} belongs to another build than {plugin}");
      uint start = Number(@"^\s*Preferred load address is ([0-9a-f]+)");
      return string.Join(",", Names.Select(n => (Number(@"^\s*[0-9a-f]{4}:[0-9a-f]{8}\s+" + Regex.Escape(n) + @"\S+\s+([0-9a-f]{8})\s") - start).ToString("x")));
    }
  }
}
