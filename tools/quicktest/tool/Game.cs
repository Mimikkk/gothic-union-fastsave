using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Text;
using System.Threading;

namespace QuickTest
{
  /// <summary>One run of a test copy. Every wait has a limit, and a game that crashed or stands still leaves a dump in the results.</summary>
  sealed class Game : IDisposable
  {
    public const int PowerOff = 99;   // see disk.cpp
    static readonly object Starting = new object();
    const string Quicksaving = "3f", Quickloading = "43";   // scan codes of F5 and F9

    /// <summary>Folders with test copies of other tools. Their games are nobody playing.</summary>
    public static readonly List<string> Ignored = new List<string>();
    /// <summary>For numbers: the priority that a real game has. Everything else leaves the computer to the player.</summary>
    public static bool Measuring;
    const int Most = 5;               // test games at once on one computer
    const double Memory = 4;          // GB that have to be free before another one starts

    readonly Copy copy;
    readonly string results;
    readonly bool withPlugin, quickload;
    readonly HiddenProcess process;
    readonly NamedPipeServerStream pipe;
    int linesRead;
    /// <summary>Every line of the log that was read so far.</summary>
    public readonly List<string> History = new List<string>();

    /// <summary>One letter for each option of the plugin that is on.</summary>
    public readonly string Settings = "";

    /// <summary>What a reader of the result has to know, such as a key that had to be pressed twice.</summary>
    public readonly List<string> Notes = new List<string>();
    public void Note(string text) { if (!Notes.Contains(text)) Notes.Add(text); }
    /// <summary>Heroes of the games before that were still in memory after the last load, so that each is reported once.</summary>
    public int OldHeroes;

    /// <summary>plugin: the file to test, null for a game without it. start: a map of Copy.Starts, null for a new game. dump: a file for the state right after its first load.</summary>
    Game(Copy copy, string plugin, string renderer, string start, string results, string dump)
    {
      (this.copy, this.results, withPlugin, quickload) = (copy, results, plugin != null, Plugin.HasQuickload(plugin));
      StopIfPlaying();
      Directory.CreateDirectory(results);
      try
      {
        copy.CheckLinks();
        copy.Configure(renderer);
        copy.Install(plugin);
        File.Delete(copy.System + @"\quicklab.log");
        File.Copy(AppDomain.CurrentDomain.BaseDirectory + "quicklab.dll", copy.System + @"\quicklab.dll", true);
        if (start != null)
        {
          Copy.CopyFolder(copy.Start(start), copy.Slot(1));
          Copy.CopyFolder(copy.Start(start), copy.Slot(0));   // Archolos without its menu reads the state of its scripts from there
        }
        string name = "quicktest-" + Guid.NewGuid().ToString("N");
        pipe = new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous);
        bool shared = renderer == "none";
        lock (Starting)   // the game inherits these, and another copy may start right now
        {
          foreach (var (key, value) in new[] { ("PIPE", @"\\.\pipe\" + name), ("RESULTS", results), ("SLOT", start == null ? "-1" : "1"), ("FIRST", dump), ("SHARED", shared ? "1" : null), ("OPTIONS", withPlugin ? Plugin.Switches(plugin) : null) })
            Environment.SetEnvironmentVariable("QUICKLAB_" + key, value);
          process = Alone(() => new HiddenProcess(copy.System + @"\Gothic2.exe", "-nomenu -zwindow " + copy.Arguments, copy.System, copy.System + @"\quicklab.dll", shared, Measuring ? ProcessPriorityClass.Normal : ProcessPriorityClass.BelowNormal));
        }
        WaitFor(pipe.WaitForConnectionAsync(), 60, "the test library did not start");
        var state = Ask("where", renderer == "D3D12" ? 1200 : 600);   // the first start with D3D12 builds its shaders, which takes minutes
        if (state["plugin"] != (withPlugin ? "1" : "0")) throw new Failure(withPlugin ? "zFastSaveLoad.dll is not in the game. Union loads it from System\\Autorun, so the copy needs Union, see \"--add\"" : "zFastSaveLoad.dll is in a game that has to run without it");
        if (renderer != "none" && state["gd3d11"] != "1") throw new Failure("GD3D11 is not in the game");
        if (renderer == "D3D12" && state["d3d12"] != "1") throw new Failure("GD3D11 did not start with D3D12");
        // The library alone proves nothing: it stays idle next to zFastSaveLoad_dev.dll or in another version of the game.
        if (withPlugin) Settings = Log(l => l.StartsWith("settings: "), 20, "the plugin is loaded, but it wrote no settings to zFastSaveLoad.log, so it does nothing").Last(l => l.StartsWith("settings: ")).Substring(10).Split(',')[0];
      }
      catch { Dispose(); throw; }
    }

    /// <summary>The game crashes now and then while it starts, without GD3D11 often. That says nothing about the plugin, so it starts again.</summary>
    public static Game Start(Copy copy, string plugin, string renderer, string start, string results, string dump = null)
    {
      for (int tries = 1; ; tries++)
        try
        {
          var game = new Game(copy, plugin, renderer, start, results, dump);
          if (tries > 1) game.Notes.Add($"the game started only at try {tries}");
          return game;
        }
        catch (Crash) when (tries < (renderer == "none" ? 6 : 3)) { Thread.Sleep(2000); }
    }

    /// <summary>The first start of a new copy: Union changes settings of Windows for it and wants another start. Without a savegame it is a new game that makes one.</summary>
    public static void Settle(Copy copy)
    {
      // Never on the player's desktop, also without GD3D11: the message box comes before the library that hides the windows.
      for (bool asked = true; asked;)
        using (var first = new HiddenProcess(copy.System + @"\Gothic2.exe", "-nomenu -zwindow " + copy.Arguments, copy.System, copy.System + @"\none.dll", false, ProcessPriorityClass.Normal))
        {
          asked = false;
          for (int i = 0; i < 20 && first.ExitCode == null && !asked; i++) { Thread.Sleep(1000); asked = first.MessageBox() is string text && text.Contains("restart"); }
        }
      string from = copy.Starts.FirstOrDefault();
      using (var game = Start(copy, null, copy.Renderers[0], from, copy.Own + @"\results\first"))
      {
        if (from == null)
        {
          if (copy.IsArcholos) throw new Failure("Archolos begins with a long prologue, so give prepare a savegame from the main map: --save <folder>");
          game.Beam(Scenario.Place(false, "market").Substring(5));   // away before the first talk begins
          int slot = game.Quicksave();
          Copy.CopyFolder(copy.Slot(slot), copy.Start(Savegame.WorldOf(copy.Slot(slot))));
        }
        game.Quit();
      }
    }

    /// <summary>Only the game, for a script that the plugin plays from the main menu on. Nobody sees or hears it.</summary>
    public static HiddenProcess Hidden(Copy copy, string plugin, string renderer, string script)
    {
      StopIfPlaying();
      copy.CheckLinks();
      copy.Configure(renderer);
      copy.Install(plugin);
      File.Copy(AppDomain.CurrentDomain.BaseDirectory + "quicklab.dll", copy.System + @"\quicklab.dll", true);
      lock (Starting)
      {
        var values = new[] { ("QUICKLAB_PIPE", null), ("QUICKLAB_QUIET", "1"), ("QUICKLAB_SHARED", renderer == "none" ? "1" : null), ("ZFSL_SELFTEST", script) };
        foreach (var (key, value) in values) Environment.SetEnvironmentVariable(key, value);
        try { return Alone(() => new HiddenProcess(copy.System + @"\Gothic2.exe", "-zwindow " + copy.Arguments, copy.System, copy.System + @"\quicklab.dll", renderer == "none", Measuring ? ProcessPriorityClass.Normal : ProcessPriorityClass.BelowNormal)); }
        finally { foreach (var (key, _) in values) Environment.SetEnvironmentVariable(key, null); }
      }
    }

    /// <summary>One test at a time in a copy, from its first game to its last.</summary>
    public static FileStream Turn(Copy copy)
    {
      try { return new FileStream(copy.Own + @"\turn", FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None); }
      catch (IOException) { throw new Failure("Another test runs in " + copy.Root); }
    }

    /// <summary>Somebody plays: no test may take the computer away, and none may run next to it.</summary>
    public static void StopIfPlaying()
    {
      foreach (var p in Process.GetProcessesByName("Gothic2"))
        using (p)
          if (HiddenProcess.PathOf(p) is string path && !Copy.IsCopy(path) && !Ignored.Any(i => path.StartsWith(i, StringComparison.OrdinalIgnoreCase)))
            throw new Playing($"Somebody plays Gothic: {path}");
    }

    /// <summary>One start at a time on the whole computer, or two tests that count the games in the same moment both start one.</summary>
    static HiddenProcess Alone(Func<HiddenProcess> start)
    {
      using (var gate = new Mutex(false, @"Global\quicktest-start"))
      {
        try { gate.WaitOne(); } catch (AbandonedMutexException) { }   // the other test was killed, and it is our turn
        try
        {
          StopIfPlaying();
          WaitForRoom();
          return start();
        }
        finally { gate.ReleaseMutex(); }
      }
    }

    /// <summary>A computer without free memory makes a game stand still for minutes, which looks like a fault.</summary>
    static void WaitForRoom()
    {
      for (bool told = false; ; Thread.Sleep(5000))
      {
        int games = Process.GetProcessesByName("Gothic2").Length;
        double free = HiddenProcess.FreeMemory();
        if (games < Most && free >= Memory) return;
        StopIfPlaying();
        if (!told) Console.Error.WriteLine($"... {DateTime.Now:HH:mm} {games} games run and {free:0.0} GB are free. The test waits until there is room");
        told = true;
      }
    }

    /// <summary>The computer belongs to whoever plays.</summary>
    public static void WaitWhilePlaying()
    {
      for (bool told = false; ; Thread.Sleep(20000))
        try { StopIfPlaying(); return; }
        catch (Playing e) { if (!told) Console.Error.WriteLine($"... {DateTime.Now:HH:mm} {e.Message}. The test waits until the game is closed"); told = true; }
    }

    // ---- Talking to the library

    /// <summary>One or more orders with ';' between them, all at the same moment of the game. The answers' key=value pairs.</summary>
    public Dictionary<string, string> Ask(string orders, int seconds = 120)
    {
      byte[] line = Encoding.ASCII.GetBytes(orders + "\n");
      WaitFor(pipe.WriteAsync(line, 0, line.Length), 10, "the game does not listen");
      var answer = new StringBuilder();
      var part = new byte[1000];
      do
      {
        var read = pipe.ReadAsync(part, 0, part.Length);
        WaitFor(read, seconds, "the game did not answer to \"" + orders + "\"");
        if (read.Result == 0) Fail();
        answer.Append(Encoding.GetEncoding(28591).GetString(part, 0, read.Result));
      } while (answer[answer.Length - 1] != '\n');
      string text = answer.ToString().Trim();
      if (text.Split('|').FirstOrDefault(a => !a.Trim().StartsWith("OK")) is string bad) throw new Failure($"{orders}: {bad.Trim()}");
      var values = new Dictionary<string, string>();
      foreach (string pair in text.Split(' ').Where(p => p.Contains('='))) values[pair.Split('=')[0]] = pair.Substring(pair.IndexOf('=') + 1);
      return values;
    }

    void WaitFor(System.Threading.Tasks.Task task, int seconds, string otherwise)
    {
      var clock = Stopwatch.StartNew();
      while (true)
      {
        try { if (task.Wait(1000)) return; }
        catch (AggregateException) { Fail(); }
        if (process.ExitCode != null) Fail();
        StopIfPlaying();
        if (process.MessageBox() is string text)
        {
          process.Kill();
          File.WriteAllText(results + @"\message.txt", text);
          throw new Crash(-1, $"the game opened a message box, see {results}\\message.txt: {Verdict.Cut(text, 200)}");
        }
        if (clock.Elapsed.TotalSeconds < seconds) continue;
        var notes = ReadShared(copy.System + @"\quicklab.log");
        if (notes.Any(n => n.StartsWith("exception "))) { process.Kill(); throw new Crash(-1, "the game crashed, and its process stayed" + string.Concat(notes.Select(n => "; " + n))); }
        process.Dump(results + @"\hang.dmp");
        process.Kill();
        throw new Failure($"{otherwise} for {seconds} s, see {results}\\hang.dmp");
      }
    }

    void Fail()
    {
      process.Wait(10000);
      var notes = ReadShared(copy.System + @"\quicklab.log");
      int code = process.ExitCode ?? -1;
      throw new Crash(code, $"the game ended with code {code}" + string.Concat(notes.Select(n => "; " + n)));
    }

    internal static List<string> ReadShared(string path)
    {
      if (!File.Exists(path)) return new List<string>();
      using (var file = new StreamReader(new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete), Encoding.GetEncoding(28591)))
      {
        string all = file.ReadToEnd();
        return all.Substring(0, all.LastIndexOf('\n') + 1).Split(new[] { "\r\n", "\n" }, StringSplitOptions.RemoveEmptyEntries).ToList();
      }
    }

    /// <summary>The new lines of the plugin's log, without the time in front of them.</summary>
    public List<string> Log()
    {
      var all = ReadShared(copy.Log);
      var fresh = all.Skip(linesRead).ToList();
      linesRead = all.Count;
      fresh = fresh.ConvertAll(LoadLog.Plain);
      History.AddRange(fresh);
      return fresh;
    }

    List<string> Log(Func<string, bool> until, int seconds, string otherwise)
    {
      var lines = new List<string>();
      for (var clock = Stopwatch.StartNew(); !lines.Any(until); Thread.Sleep(100))
      {
        if (clock.Elapsed.TotalSeconds > seconds) throw new Failure(otherwise);
        lines.AddRange(Log());
      }
      return lines;
    }

    // ---- Playing

    public static double Number(string text) => double.Parse(text, CultureInfo.InvariantCulture);
    public void Wait(double seconds) { for (; seconds > 0; seconds -= 1) { Thread.Sleep((int)(1000 * Math.Min(1, seconds))); if (process.ExitCode != null) Fail(); } }
    /// <summary>The plugin ends a clone that hangs after 30 s. Only a dump from before that tells where it stood.</summary>
    public bool DumpClones() => process.DumpClones(results + @"\hang-clone.dmp");
    public void Keys(string chords) => Ask("keys " + chords, 60);

    public void Beam(string point) { Ask("beam " + point); Wait(5); }
    public void Run(int seconds) { for (int i = 0; i * 4 < seconds; i++) Keys("11/2000 1e/500 11/1000 20/500"); }

    public void Level(string world, string point)
    {
      string name = Path.GetFileNameWithoutExtension(world);
      Ask($"level {world},{point}");
      for (int i = 0; Ask("where")["world"] != name; i++) { if (i == 60) throw new Failure("never reached " + name); Wait(1); }
      Wait(4);
    }

    /// <summary>The engine drops a key that comes in the middle of a very long frame, with the plugin and without.</summary>
    void WaitForSmoothFrames()
    {
      for (int i = 0; i < 40; i++)
      {
        Ask("frames");
        Thread.Sleep(500);
        var frames = Ask("frames");
        if (int.Parse(frames["n"]) > 4 && Number(frames["gap"]) < 200) return;
      }
      Notes.Add("the frames never got smooth");
    }

    /// <summary>Presses a key until the game does what it is for. Returns the slot.</summary>
    int Press(string key, string what, string counter, string slot)
    {
      for (int tries = 1; tries <= 3; tries++)
      {
        WaitForSmoothFrames();
        int before = int.Parse(Ask("where")[counter]);
        Ask("frames");
        Keys(key);
        for (int i = 0; i < 40; i++, Thread.Sleep(200))
        {
          var now = Ask("where");
          if (int.Parse(now[counter]) == before) continue;
          if (tries > 1) Notes.Add($"the game took the {what} key only at try {tries}");
          return int.Parse(now[slot]);
        }
      }
      var here = Ask("where");
      throw new KeyLost($"the game runs, but it did nothing after three presses of the {what} key" + (here["talk"] == "1" ? ": the hero is in a talk" : here["save"] == "0" ? ": the menu has no saving here either" : ""));
    }

    const int MenuSlot = 14;   // below the slots that zUtilities takes for Quicksaves
    int fromMenu = -1;

    public int Quicksave()
    {
      for (int i = 0; Ask("where")["save"] != "1"; i++)   // no saving in a fight, a fall or a talk
      {
        if (i == 40) throw new Failure("the game allows no saving here: " + string.Join(" ", Ask("where").Select(p => p.Key + "=" + p.Value)));
        Ask(i < 10 ? "endtalk" : "leave");
        Wait(.5);
      }
      fromMenu = -1;
      try { return Press(Quicksaving, "Quicksave", "saves", "saved"); }
      catch (KeyLost) when (copy.IsArcholos)   // zUtilities refuses while the hero swims, the menu does not
      {
        Notes.Add("the game took no Quicksave key here, so it was saved as from the menu");
        Ask("save " + MenuSlot);
        return fromMenu = MenuSlot;
      }
    }
    public int Quickload(string slot = null)
    {
      // In a talk of Archolos the key loads slot 0, where the scripts keep their state, or nothing at all, and that of Gothic II does nothing. So do what the menu does.
      if (slot == null) return Press(Quickloading, "Quickload", "loads", "loaded");
      if (Ask("where")["talk"] != "1" && slot != fromMenu.ToString() || quickload && !copy.IsArcholos)
        try { return Press(Quickloading, "Quickload", "loads", "loaded"); }
        catch (KeyLost) when (copy.IsArcholos) { Notes.Add("the game took no Quickload key here, so the savegame was loaded as from the menu"); }
      Ask("load " + slot);
      return int.Parse(slot);
    }

    /// <summary>Asks the game to leave, as the menu does. It has to end without a crash.</summary>
    public void Quit()
    {
      Ask("quit");
      if (!process.Wait(60000)) { process.Dump(results + @"\hang.dmp"); throw new Failure("the game did not end within 60 s, see hang.dmp"); }
      if (process.ExitCode != 0) Fail();
      process.WaitForAll(40000);   // the clone may still write a save
    }

    /// <summary>Waits for a game that is about to end by itself. The code it ends with.</summary>
    public int End(int seconds) => process.Wait(seconds * 1000) ? process.ExitCode.Value : throw new Failure("the game was expected to end");
    public void Send(string orders) { byte[] line = Encoding.ASCII.GetBytes(orders + "\n"); pipe.Write(line, 0, line.Length); }

    public void Dispose()
    {
      process?.Dispose();
      pipe?.Dispose();
      foreach (string log in new[] { copy.Log, copy.System + @"\quicklab.log" }.Concat(copy.CrashReports))
        if (File.Exists(log)) File.Copy(log, results + "\\" + Path.GetFileName(log), true);
    }
  }

  /// <summary>The game goes on and does not care about the key.</summary>
  sealed class KeyLost : Failure { public KeyLost(string message) : base(message) { } }

  /// <summary>The player started the real game.</summary>
  sealed class Playing : Failure { public Playing(string message) : base(message) { } }

  /// <summary>The game ended by itself.</summary>
  sealed class Crash : Failure
  {
    public readonly int Code;
    public Crash(int code, string message) : base(message) { Code = code; }
  }
}
