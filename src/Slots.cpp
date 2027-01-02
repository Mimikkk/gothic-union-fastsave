// zFastSaveLoad - the folders of the savegames, see Slots.h.
#include "Slots.h"
#include <algorithm>
#include <cstring>

namespace Slots {

Trouble g_trouble;

namespace {
// In the .old folder. Without one of them the folder is a copy of the player, and nobody touches it.
constexpr const char* kUnfinished = "\\unfinished.tmp";  // the new savegame is not complete yet
constexpr const char* kFinished = "\\finished.tmp";      // it is, and the older one is on its way to previous-
bool IsMarker(const char* name) { return !strcmp(name, kUnfinished + 1) || !strcmp(name, kFinished + 1); }

// each: false stops. Returns whether the folder could be read
template <class F> bool Files(const std::string& folder, F&& each) {
  WIN32_FIND_DATAA f;
  HANDLE all = FindFirstFileA((folder + "\\*").c_str(), &f);
  if (all == INVALID_HANDLE_VALUE) return false;
  do {
    if (strcmp(f.cFileName, ".") && strcmp(f.cFileName, "..") && !each(f)) break;
  } while (FindNextFileA(all, &f));
  const bool whole = GetLastError() == ERROR_NO_MORE_FILES;
  FindClose(all);
  return whole;
}

bool Gone() { return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND; }
// Somebody uses the file. A full disk and the like stay, so no second try for those.
bool Held() { return GetLastError() == ERROR_SHARING_VIOLATION || GetLastError() == ERROR_LOCK_VIOLATION || GetLastError() == ERROR_ACCESS_DENIED; }

enum State { S_MISSING, S_THERE, S_UNKNOWN };
State StateOf(const std::string& path) {
  if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) return S_THERE;
  return Gone() ? S_MISSING : S_UNKNOWN;
}
bool Exists(const std::string& path) { return StateOf(path) != S_MISSING; }

// Virus scanners hold new files for a moment.
template <class F> bool Stubborn(F&& f, int times = 40) {
  for (int i = 0; i < times; i++, Sleep(25))
    if (f()) return true;
  return false;
}

bool Fail(const char* step) {
  if (!g_trouble.step) g_trouble = { step, GetLastError() };
  return false;
}

// From here on the new savegame counts.
bool Finish(const std::string& old) {
  return Stubborn([&] {
    return MoveFileA((old + kUnfinished).c_str(), (old + kFinished).c_str()) || Gone() ||
           (GetLastError() == ERROR_ALREADY_EXISTS && DeleteFileA((old + kUnfinished).c_str()));
  });
}

bool RemoveFolder(const std::string& folder) {
  // First what makes it a savegame in the menu: half of one must not look like a whole one.
  if (!Stubborn([&] { return DeleteFileA((folder + "\\SAVEINFO.SAV").c_str()) || Gone(); })) return false;
  Files(folder, [&](const WIN32_FIND_DATAA& f) {
    const std::string path = folder + '\\' + f.cFileName;
    Stubborn([&] { return DeleteFileA(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND; });
    return true;
  });
  return Stubborn([&] { return RemoveDirectoryA(folder.c_str()) || !Exists(folder); }, 3);
}

// The slot was free, so .old holds nothing but the marker. Anything else in it stays.
bool RemoveEmpty(const std::string& old) {
  bool nothing = true;
  if (!Files(old, [&](const WIN32_FIND_DATAA& f) { return nothing = IsMarker(f.cFileName); }) || !nothing) return false;
  DeleteFileA((old + kUnfinished).c_str());
  DeleteFileA((old + kFinished).c_str());
  RemoveDirectoryA(old.c_str());
  return true;
}

std::string PreviousOf(const std::string& folder) {
  const size_t name = folder.find_last_of("\\/") + 1;
  return folder.substr(0, name) + "previous-" + folder.substr(name);
}

unsigned long long TimeOf(const WIN32_FIND_DATAA& f) { return (unsigned long long)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime; }
bool InEverySave(const char* name) { return !_stricmp(name, "SAVEHDR.SAV") || !_stricmp(name, "SAVEINFO.SAV") || !_stricmp(name, "SAVEDAT.SAV"); }

// Whether somebody else filled the slot after a save that was cut short. The game without the plugin: clearly newer than the
// marker, ours never is. The player, with a copy: all of it is older than the marker, and ours never is.
State SavedSince(const std::string& folder) {
  constexpr unsigned long long kClearly = 2 * 60 * 10000000ull;
  unsigned long long begun = 0, newest = 0;
  unsigned before = 0;
  if (!Files(folder + ".old",
             [&](const WIN32_FIND_DATAA& f) {
               if (!strcmp(f.cFileName, kUnfinished + 1)) begun = TimeOf(f);
               return true;
             }) ||
      !begun)
    return S_UNKNOWN;
  if (!Files(folder,
             [&](const WIN32_FIND_DATAA& f) {
               if (!InEverySave(f.cFileName)) return true;  // a copy of another world may keep its time, and the clock may have been ahead then
               newest = (std::max)(newest, TimeOf(f));
               before += TimeOf(f) < begun;
               return true;
             }) &&
      Exists(folder))
    return S_UNKNOWN;
  return newest > begun + kClearly || before == 3 ? S_THERE : S_MISSING;
}

// What an earlier save left. true = the older savegame is back
bool Settle(const std::string& folder) {
  const std::string old = folder + ".old";
  const State marker = StateOf(old + kUnfinished), since = marker == S_THERE ? SavedSince(folder) : S_MISSING;
  if (since == S_THERE || (marker == S_MISSING && StateOf(old + kFinished) == S_THERE)) Retire(folder);
  else if (marker == S_MISSING) RemoveDirectoryA(old.c_str());  // only works when it is empty: the last step of RemoveEmpty
  if (marker != S_THERE || since != S_MISSING) return false;
  BringBack(folder);
  return true;
}
}

bool Protect(const std::string& folder) {
  const std::string old = folder + ".old";
  if (Exists(old)) Settle(folder);
  if (Exists(old)) {
    Finish(old);  // the game writes into the slot now, and that must not be taken back later
    return false;
  }
  if (!Exists(folder) && !CreateDirectoryA(folder.c_str(), nullptr)) return false;
  bool plain = true;
  Files(folder, [&](const WIN32_FIND_DATAA& f) { return plain = !(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY); });
  plain = plain && (DeleteFileA((folder + kFinished).c_str()) || Gone());
  HANDLE marker = plain ? CreateFileA((folder + kUnfinished).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr) : INVALID_HANDLE_VALUE;
  if (marker == INVALID_HANDLE_VALUE) return false;
  CloseHandle(marker);
  if (Stubborn([&] { return MoveFileA(folder.c_str(), old.c_str()); }, 20)) {
    if (Stubborn([&] { return CreateDirectoryA(folder.c_str(), nullptr); })) return true;
    if (!Stubborn([&] { return MoveFileA(old.c_str(), folder.c_str()); })) {
      Finish(old);
      return false;
    }
  }
  DeleteFileA((folder + kUnfinished).c_str());
  return false;
}

bool Unfinished(const std::string& folder) { return Exists(folder + ".old" + kUnfinished); }

void Renew(const std::string& folder) {
  Stubborn([&] {
    HANDLE marker = CreateFileA((folder + ".old" + kUnfinished).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (marker == INVALID_HANDLE_VALUE) return false;
    DWORD done = 0;
    WriteFile(marker, "2", 1, &done, nullptr);  // a new time, see SavedSince
    CloseHandle(marker);
    return true;
  });
}

bool Store(const std::string& path, const void* data, unsigned size) {
  HANDLE file = INVALID_HANDLE_VALUE;
  Stubborn(
      [&] {
        file = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        return file != INVALID_HANDLE_VALUE || !Held();
      },
      8);
  if (file == INVALID_HANDLE_VALUE) return Fail("a new file");
  DWORD done = 0;
  const bool ok = (WriteFile(file, data, size, &done, nullptr) && done == size) || Fail("writing");
  return CloseHandle(file) && ok;
}

bool CopyRest(const std::string& from, const std::string& folder, const std::vector<std::string>& files, unsigned& copies) {
  bool ok = true;
  const bool read = Files(from, [&](const WIN32_FIND_DATAA& f) {
    bool leave = (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || IsMarker(f.cFileName);
    for (const std::string& name : files) leave = leave || !_stricmp(f.cFileName, name.c_str());  // Complete has to miss them
    if (leave) return true;
    const std::string to = folder + '\\' + f.cFileName;
    bool copied = false;
    DWORD error = 0;
    Stubborn(
        [&] {
          copied = CopyFileA((from + '\\' + f.cFileName).c_str(), to.c_str(), TRUE) != 0;
          const bool again = !copied && Held();
          error = GetLastError();
          return !again || Exists(to);  // a second try must not take the half of a first one for a file of this save
        },
        8);
    if (copied) copies++;
    else if (error != ERROR_FILE_EXISTS) SetLastError(error), ok = Fail("a copy");
    return true;
  });
  return ok && (read || !Exists(from) || Fail("the folder of the game"));
}

bool Complete(const std::string& folder, const std::vector<std::string>& files) {
  return Stubborn(
      [&] {
        size_t count = 0;
        const char* bad = nullptr;
        DWORD error = 0;
        const bool read = Files(folder, [&](const WIN32_FIND_DATAA& f) {
          const std::string path = folder + '\\' + f.cFileName;
          HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
          if (file != INVALID_HANDLE_VALUE) {  // otherwise somebody reads it, so it is there
            if (!FlushFileBuffers(file)) bad = "flushing", error = GetLastError();
            CloseHandle(file);
          }
          WIN32_FILE_ATTRIBUTE_DATA now{};  // the size in the list of a folder may be an older one
          for (const std::string& name : files)
            if (!_stricmp(f.cFileName, name.c_str()) && GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &now) && now.nFileSizeLow) count++;
          return true;
        });
        if (read && !bad && count == files.size()) return true;
        SetLastError(bad ? error : (DWORD)count);
        return Fail(!read ? "the folder of the slot" : bad ? bad : "files of the game, there are");
      },
      8);
}

void BringBack(const std::string& folder) {
  const std::string old = folder + ".old";
  if (!Exists(old)) return;                               // it is the previous one already, so the new one counts
  if (!RemoveFolder(folder) || RemoveEmpty(old)) return;  // the marker is still there, so Repair tries again
  if (Stubborn([&] { return MoveFileA(old.c_str(), folder.c_str()); })) DeleteFileA((folder + kUnfinished).c_str());
}

bool Retire(const std::string& folder) {
  const std::string old = folder + ".old", previous = PreviousOf(folder);
  if (!Finish(old)) return false;
  if (RemoveEmpty(old)) return true;
  if (Exists(previous)) RemoveFolder(previous);
  if (Stubborn([&] { return MoveFileA(old.c_str(), previous.c_str()); })) DeleteFileA((previous + kFinished).c_str());
  return true;
}

std::vector<unsigned long long> Look(const std::string& folder, const std::vector<std::string>& files) {
  std::vector<unsigned long long> seen;
  for (const std::string& name : files) {
    WIN32_FIND_DATAA f{};
    HANDLE found = FindFirstFileA((folder + '\\' + name).c_str(), &f);
    if (found != INVALID_HANDLE_VALUE) FindClose(found);
    seen.push_back((unsigned long long)f.nFileSizeHigh << 32 | f.nFileSizeLow);
    seen.push_back(TimeOf(f));
  }
  return seen;
}

std::vector<Left> Repair(const std::string& saves) {
  std::vector<Left> left;
  Files(saves, [&](const WIN32_FIND_DATAA& f) {
    const std::string name = f.cFileName;
    if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY && name.size() > 4 && !_stricmp(name.c_str() + name.size() - 4, ".old"))
      left.push_back({ saves + '\\' + name.substr(0, name.size() - 4), false });
    return true;
  });
  for (auto& slot : left) slot.unfinished = Settle(slot.folder);
  return left;
}

}  // namespace Slots
