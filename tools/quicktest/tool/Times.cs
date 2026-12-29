using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Management;
using System.Text.RegularExpressions;

namespace QuickTest
{
  /// <summary>quicktest time: how long the player waits, from the key to the first new picture, and how long the picture stands still.</summary>
  static class Times
  {
    public static int Measure(List<Copy> copies, string plugin, string wanted, int loads)
    {
      if (Process.GetProcessesByName("Gothic2").Any()) throw new Failure("Another Gothic runs, also a test copy counts here: these times would be too long");
      Game.Measuring = true;
      var rows = new List<string>();
      foreach (var copy in copies)
      {
        string renderer = wanted ?? copy.Renderers[0];
        using (var game = Game.Start(copy, plugin, renderer, copy.Starts.FirstOrDefault(s => s == "ARCHOLOS_MAINLAND" || s == "NEWWORLD") ?? copy.Starts.First(), copy.Own + @"\results\time"))
        {
          game.Beam(Scenario.Place(copy.IsArcholos, "market").Substring(5));
          foreach (int mode in new[] { 0, 1 })
          {
            var saves = new List<double>();
            var waits = new List<double>();
            game.Ask($"mode {mode} 0");
            game.Quicksave();   // the first one is slower for both
            for (int i = 0; i < loads; i++)
            {
              saves.Add(Pause(game, () => game.Quicksave()));
              game.Ask("mess 2");
              game.Run(4);
              game.Log();
              waits.Add(Pause(game, () => game.Quickload()));
              if (mode == 1 && !(Plugin.HasQuickload(plugin) ? new LoadLog(game.Log()).Fast : new LoadLog(game.Log()).Load?.On == true)) throw new Failure("a Quickload was not a fast one, so its time says nothing");
              game.Wait(2);
            }
            rows.Add($"| {(copy.IsArcholos ? "Archolos" : "Gothic II")}, {(renderer == "none" ? "no GD3D11" : renderer == "D3D12" ? "GD3D11 with DirectX 12" : "GD3D11")} | {(mode == 0 ? "the game alone" : "with zFastSaveLoad")} | {Seconds(saves)} | {Seconds(waits)} |");
            Console.WriteLine(rows.Last());
          }
          game.Quit();
          foreach (string note in game.Notes) Console.WriteLine("note: " + note);
        }
      }
      Console.WriteLine($"\nMedian of {loads}, fastest to slowest in brackets. The picture stands still for so long:\n\n| Game | | Quicksave | Quickload |\n|---|---|---|---|\n{string.Join("\n", rows)}\n\n{Hardware()}");
      return 0;
    }

    /// <summary>The longest pause between two frames around it.</summary>
    static double Pause(Game game, Action act)
    {
      act();
      game.Wait(3);
      return Game.Number(game.Ask("frames")["gap"]);
    }

    internal static string Seconds(List<double> ms)
    {
      var sorted = ms.OrderBy(v => v).ToList();
      double median = (sorted[(sorted.Count - 1) / 2] + sorted[sorted.Count / 2]) / 2;
      return FormattableString.Invariant($"{median / 1000:0.00} s ({sorted.First() / 1000:0.00} to {sorted.Last() / 1000:0.00})");
    }

    static string Hardware()
    {
      string Ask(string what, string from) => string.Join(", ", new ManagementObjectSearcher($"select {what} from {from}").Get().Cast<ManagementObject>().Select(o => Regex.Replace(o[what]?.ToString() ?? "", @"\s+", " ").Trim()).Distinct());
      long memory = new ManagementObjectSearcher("select Capacity from Win32_PhysicalMemory").Get().Cast<ManagementObject>().Sum(o => Convert.ToInt64(o["Capacity"]));
      return $"{Ask("Name", "Win32_Processor")}, {Ask("Name", "Win32_VideoController")}, {memory >> 30} GB RAM, {Ask("Caption", "Win32_OperatingSystem")}";
    }
  }
}
