using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace QuickTest
{
  /// <summary>
  /// A program that starts with a library of ours, on a desktop that nobody sees, and ends with us. The library is in the program
  /// before its first line: a thread that has not run yet takes what is queued for it first.
  /// </summary>
  sealed class HiddenProcess : IDisposable
  {
    public readonly int Id;
    readonly IntPtr process, job, desktop;

    /// <summary>shared: on the player's desktop. Windows' own DirectDraw finds no graphics card on another one.</summary>
    public HiddenProcess(string exe, string arguments, string folder, string library, bool shared, ProcessPriorityClass priority)
    {
      var info = new StartupInfo { Size = Marshal.SizeOf(typeof(StartupInfo)), Flags = 1, Show = 4 };   // SW_SHOWNOACTIVATE
      if (!shared)
      {
        info.Desktop = "quicktest" + Process.GetCurrentProcess().Id;
        Check(desktop = CreateDesktop(info.Desktop, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero), "CreateDesktop");
      }
      Check(job = CreateJobObject(IntPtr.Zero, null), "CreateJobObject");
      var limits = new byte[IntPtr.Size == 4 ? 112 : 144];
      BitConverter.GetBytes(0x2000).CopyTo(limits, 16);   // JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
      Check(SetInformationJobObject(job, 9, limits, limits.Length), "SetInformationJobObject");
      Check(CreateProcess(exe, new StringBuilder($"\"{exe}\" {arguments}"), IntPtr.Zero, IntPtr.Zero, false, 4 | (int)priority, IntPtr.Zero, folder, ref info, out var made), "CreateProcess");
      (process, Id) = (made.Process, made.ProcessId);
      try
      {
        Check(AssignProcessToJobObject(job, process), "AssignProcessToJobObject");
        byte[] path = Encoding.Unicode.GetBytes(library + "\0");
        IntPtr there = VirtualAllocEx(process, IntPtr.Zero, (IntPtr)path.Length, 0x3000, 4);
        Check(WriteProcessMemory(process, there, path, (IntPtr)path.Length, IntPtr.Zero), "WriteProcessMemory");
        Check(QueueUserAPC(GetProcAddress(GetModuleHandle("kernel32.dll"), "LoadLibraryW"), made.Thread, there), "QueueUserAPC");
        Check(ResumeThread(made.Thread) >= 0, "ResumeThread");
      }
      catch { Kill(); throw; }
      finally { CloseHandle(made.Thread); }
    }

    /// <summary>null while it runs.</summary>
    public int? ExitCode => WaitForSingleObject(process, 0) != 0 ? (int?)null : GetExitCodeProcess(process, out int code) ? code : -1;
    public bool Wait(int ms) => WaitForSingleObject(process, ms) == 0;
    public void Kill() { TerminateProcess(process, 1); Wait(5000); }

    /// <summary>The text of a message box that waits for somebody to press a button, else null.</summary>
    public string MessageBox()
    {
      string text = null;
      var reader = new Thread(() =>
      {
        if (desktop != IntPtr.Zero) SetThreadDesktop(desktop);   // only a thread on the same desktop may ask its windows
        string Read(IntPtr window)
        {
          var line = new StringBuilder(1000);
          SendMessageTimeout(window, 0x0D, (IntPtr)line.Capacity, line, 2, 300, out _);   // WM_GETTEXT
          return line.ToString();
        }
        EnumDesktopWindows(desktop, (window, _) =>
        {
          var kind = new StringBuilder(20);
          GetClassName(window, kind, kind.Capacity);
          GetWindowThreadProcessId(window, out int owner);
          if (owner != Id || kind.ToString() != "#32770" || !IsWindowVisible(window) || FindWindowEx(window, IntPtr.Zero, "Button", null) == IntPtr.Zero) return true;
          text = Read(window);
          EnumChildWindows(window, (child, __) => { text += " | " + Read(child); return true; }, IntPtr.Zero);
          text = Regex.Replace(text, @"\s+", " ");
          return false;
        }, IntPtr.Zero);
      });
      reader.Start();
      reader.Join();
      return text;
    }

    /// <summary>Until the game and every process that it started have ended.</summary>
    public void WaitForAll(int ms)
    {
      var about = new byte[48];   // JOBOBJECT_BASIC_ACCOUNTING_INFORMATION, +40 ActiveProcesses
      for (; ms > 0 && QueryInformationJobObject(job, 1, about, about.Length, IntPtr.Zero) && BitConverter.ToInt32(about, 40) > 0; ms -= 100) Thread.Sleep(100);
    }

    /// <summary>In GB.</summary>
    public static double FreeMemory()
    {
      var status = new byte[64];
      BitConverter.GetBytes(status.Length).CopyTo(status, 0);
      return GlobalMemoryStatusEx(status) ? BitConverter.ToUInt64(status, 16) / (double)(1 << 30) : double.MaxValue;
    }

    /// <summary>For a game that stands still: where every thread is.</summary>
    public void Dump(string path) => Dump(process, Id, path);

    static void Dump(IntPtr process, int id, string path)
    {
      using (var file = File.Create(path)) MiniDumpWriteDump(process, id, file.SafeFileHandle.DangerousGetHandle(), 0x41, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
    }

    /// <summary>The clones that SaveWhilePlaying made of this game. False when there is none.</summary>
    public bool DumpClones(string path)
    {
      string mine;
      using (var game = Process.GetProcessById(Id)) mine = PathOf(game);
      bool any = false;
      foreach (var p in Process.GetProcessesByName("Gothic2"))
        using (p)
        {
          if (p.Id == Id || PathOf(p) != mine) continue;
          IntPtr clone = OpenProcess(0x1FFFFF, false, p.Id);
          if (clone == IntPtr.Zero) continue;
          Dump(clone, p.Id, path);
          CloseHandle(clone);
          any = true;
        }
      return any;
    }

    public void Dispose()
    {
      CloseHandle(job);
      Wait(60000);   // on a busy computer it takes a while to give back 1.5 GB
      CloseHandle(process);
      if (desktop != IntPtr.Zero) CloseDesktop(desktop);
    }

    public static string PathOf(Process p)
    {
      IntPtr handle = OpenProcess(0x1000, false, p.Id);
      var path = new StringBuilder(1000);
      int size = path.Capacity;
      bool known = handle != IntPtr.Zero && QueryFullProcessImageName(handle, 0, path, ref size);
      CloseHandle(handle);
      return known ? path.ToString() : null;
    }

    static void Check(bool good, string what) { if (!good) throw new Failure(what + ": " + new Win32Exception(Marshal.GetLastWin32Error()).Message); }
    static void Check(IntPtr handle, string what) => Check(handle != IntPtr.Zero, what);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo
    {
      public int Size;
      public string Reserved, Desktop, Title;
      public int X, Y, Width, Height, Columns, Rows, Fill, Flags;
      public short Show, Reserved2;
      public IntPtr Reserved3, In, Out, Error;
    }
    delegate bool EachWindow(IntPtr window, IntPtr data);
    struct ProcessInformation { public IntPtr Process, Thread; public int ProcessId, ThreadId; }

    [DllImport("user32.dll")] static extern bool SetThreadDesktop(IntPtr desktop);
    [DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desktop, EachWindow each, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr window, EachWindow each, IntPtr data);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern int GetWindowThreadProcessId(IntPtr window, out int process);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder name, int size);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr window, IntPtr after, string kind, string name);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr window, int message, IntPtr a, StringBuilder b, int flags, int ms, out IntPtr result);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcess(string exe, StringBuilder command, IntPtr a, IntPtr b, bool inherit, int flags, IntPtr environment, string folder, ref StartupInfo info, out ProcessInformation made);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateJobObject(IntPtr security, string name);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool SetInformationJobObject(IntPtr job, int kind, byte[] info, int size);
    [DllImport("kernel32.dll")] static extern bool QueryInformationJobObject(IntPtr job, int kind, byte[] info, int size, IntPtr written);
    [DllImport("kernel32.dll")] static extern bool GlobalMemoryStatusEx(byte[] status);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr VirtualAllocEx(IntPtr process, IntPtr at, IntPtr size, int kind, int protection);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool WriteProcessMemory(IntPtr process, IntPtr at, byte[] data, IntPtr size, IntPtr written);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr GetModuleHandle(string name);
    [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module, string name);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool QueueUserAPC(IntPtr function, IntPtr thread, IntPtr data);
    [DllImport("kernel32.dll", SetLastError = true)] static extern int ResumeThread(IntPtr thread);
    [DllImport("kernel32.dll")] static extern int WaitForSingleObject(IntPtr handle, int ms);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr process, out int code);
    [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr process, int code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(int access, bool inherit, int id);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageName(IntPtr process, int flags, StringBuilder path, ref int size);
    [DllImport("dbghelp.dll")] static extern bool MiniDumpWriteDump(IntPtr process, int id, IntPtr file, int kind, IntPtr a, IntPtr b, IntPtr c);
  }
}
