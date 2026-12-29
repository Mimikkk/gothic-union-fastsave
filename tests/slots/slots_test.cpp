// Savegame folders under every possible interruption: the save stops, or a call of Windows fails, at every single step.
//   slots_test.exe <empty folder> [quick]     quick: without a second interruption during the repair
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fake {
struct Stop {};
int step, stopAt, failFrom, failTo;   // 0: never
bool power;                           // what was not flushed is lost too
std::map<HANDLE, std::string> open;
std::set<HANDLE> searches;
std::set<std::string> dirty;
std::string last;                     // the call that was hit
bool game, byGame;                    // the game writes, not we
bool held;                            // only calls failed that a file in use can make fail, and none of the game's

bool hit(const char* name, const std::string& what) {   // true: this call has to fail
    ++step;
    if (step == stopAt) {
        last = std::string(name) + " " + what;
        for (auto& [h, p] : open) CloseHandle(h);
        for (HANDLE h : searches) FindClose(h);
        open.clear(), searches.clear();
        if (power)
            for (auto& p : dirty)
                if (HANDLE h = CreateFileA(p.c_str(), GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, 0, nullptr); h != INVALID_HANDLE_VALUE) CloseHandle(h);
        dirty.clear();
        throw Stop();
    }
    if (step < failFrom || step > failTo || !failFrom) return false;
    last = std::string(name) + " " + what;
    if (step == failFrom) byGame = false, held = true;
    byGame = byGame || game;
    held = held && !game && (!std::strcmp(name, "CreateFile") || !std::strcmp(name, "Copy") || !std::strcmp(name, "Flush"));
    SetLastError(ERROR_ACCESS_DENIED);
    return true;
}
HANDLE createFile(const char* path, DWORD access, DWORD share, void*, DWORD how, DWORD flags, HANDLE) {
    if (hit("CreateFile", path)) return INVALID_HANDLE_VALUE;
    HANDLE h = CreateFileA(path, access, share, nullptr, how, flags, nullptr);
    if (h != INVALID_HANDLE_VALUE) open[h] = path;
    return h;
}
BOOL writeFile(HANDLE h, const void* data, DWORD size, DWORD* done, void*) {
    dirty.insert(open[h]);
    DWORD half = 0;
    WriteFile(h, data, size / 2, &half, nullptr);   // a stop leaves this much
    if (hit("WriteFile", open[h])) return FALSE;
    const BOOL ok = WriteFile(h, static_cast<const char*>(data) + half, size - half, done, nullptr);
    *done += half;
    return ok;
}
BOOL flush(HANDLE h) {
    if (hit("Flush", open[h])) return FALSE;
    dirty.erase(open[h]);
    return FlushFileBuffers(h);
}
BOOL closeHandle(HANDLE h) {
    open.erase(h);
    return CloseHandle(h);
}
BOOL moveFile(const char* from, const char* to) { return !hit("Move", from) && MoveFileA(from, to); }
BOOL deleteFile(const char* path) { return !hit("Delete", path) && DeleteFileA(path); }
BOOL createDirectory(const char* path, void*) { return !hit("CreateDirectory", path) && CreateDirectoryA(path, nullptr); }
BOOL removeDirectory(const char* path) { return !hit("RemoveDirectory", path) && RemoveDirectoryA(path); }
BOOL copyFile(const char* from, const char* to, BOOL keep) {
    if (GetFileAttributesA(to) != INVALID_FILE_ATTRIBUTES) return !hit("Copy", to) && CopyFileA(from, to, keep);
    dirty.insert(to);
    { std::ofstream(to, std::ios::binary) << "half"; }
    if (hit("Copy", to)) { DeleteFileA(to); return FALSE; }
    DeleteFileA(to);
    return CopyFileA(from, to, keep);
}
HANDLE findFirst(const char* pattern, WIN32_FIND_DATAA* f) {
    if (hit("FindFirst", pattern)) return INVALID_HANDLE_VALUE;
    HANDLE h = FindFirstFileA(pattern, f);
    if (h != INVALID_HANDLE_VALUE) searches.insert(h);
    return h;
}
BOOL findNext(HANDLE h, WIN32_FIND_DATAA* f) { return !hit("FindNext", "") && FindNextFileA(h, f); }
BOOL findClose(HANDLE h) {
    const DWORD error = GetLastError();
    searches.erase(h);
    FindClose(h);
    SetLastError(error);
    return TRUE;
}
DWORD attributes(const char* path) { return hit("Attributes", path) ? INVALID_FILE_ATTRIBUTES : GetFileAttributesA(path); }
void wait(DWORD) {}
}

#define CreateFileA fake::createFile
#define WriteFile fake::writeFile
#define FlushFileBuffers fake::flush
#define CloseHandle fake::closeHandle
#define MoveFileA fake::moveFile
#define DeleteFileA fake::deleteFile
#define CreateDirectoryA fake::createDirectory
#define RemoveDirectoryA fake::removeDirectory
#define CopyFileA fake::copyFile
#define FindFirstFileA fake::findFirst
#define FindNextFileA fake::findNext
#define FindClose fake::findClose
#define GetFileAttributesA fake::attributes
#define Sleep fake::wait
#include "../../src/Slots.cpp"
#undef CreateFileA
#undef WriteFile
#undef FlushFileBuffers
#undef CloseHandle
#undef MoveFileA
#undef DeleteFileA
#undef CreateDirectoryA
#undef RemoveDirectoryA
#undef CopyFileA
#undef FindFirstFileA
#undef FindNextFileA
#undef FindClose
#undef GetFileAttributesA
#undef Sleep

using Files = std::map<std::string, std::string>;
std::string root;
unsigned bad, runs;

std::string slot() { return root + "\\savegame18"; }
Files savegame(const std::string& what) {
    return {{"SAVEHDR.SAV", what + " header"}, {"SAVEINFO.SAV", what + " info"}, {"SAVEDAT.SAV", what + " scripts and variables"}, {"WORLD.SAV", what + " the whole world"}, {"OTHER.SAV", what + " world"}, {"THUMB.SAV", what + " picture"}};
}
void remove(const std::string& folder) {
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA((folder + "\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::string name = f.cFileName, path = folder + "\\" + name;
        if (name == "." || name == "..") continue;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) remove(path);
        else DeleteFileA(path.c_str());
    } while (FindNextFileA(h, &f));
    FindClose(h);
    RemoveDirectoryA(folder.c_str());
}
void put(const std::string& folder, const Files& files) {
    CreateDirectoryA(folder.c_str(), nullptr);
    for (auto& [name, text] : files) std::ofstream(folder + "\\" + name, std::ios::binary) << text;
}
Files get(const std::string& folder) {   // without the markers, which mean nothing outside .old
    Files out;
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA((folder + "\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || !std::strcmp(f.cFileName, "unfinished.tmp") || !std::strcmp(f.cFileName, "finished.tmp")) continue;
        std::ifstream in(folder + "\\" + f.cFileName, std::ios::binary);
        out[f.cFileName] = std::string(std::istreambuf_iterator<char>(in), {});
    } while (FindNextFileA(h, &f));
    FindClose(h);
    return out;
}
bool there(const std::string& folder) { return GetFileAttributesA(folder.c_str()) != INVALID_FILE_ATTRIBUTES; }

// The game empties the slot, copies the other worlds and writes the picture. The clone writes the rest and settles the slot. If that
// fails, the game writes everything once more. The same functions run in the same order as in PreviousSave.cpp.
enum Result { Written, Refused, Failed };
const std::vector<std::string> needed = { "SAVEHDR.SAV", "SAVEDAT.SAV", "WORLD.SAV", "SAVEINFO.SAV" };
bool writeAll(const Files& now) {
    const std::string folder = slot();
    bool seen = true;   // the plugin notices every write of the engine that fails
    const auto game = [&](const char* name) {
        fake::game = true;
        DWORD done = 0;   // the engine tries only once
        const HANDLE h = fake::createFile((folder + "\\" + name).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            if (!fake::writeFile(h, now.at(name).data(), DWORD(now.at(name).size()), &done, nullptr)) seen = false;
            fake::closeHandle(h);
        } else if (!std::strcmp(name, "OTHER.SAV")) seen = false;   // and every copy that is not there
        fake::game = false;
    };
    for (const char* name : {"OTHER.SAV", "SAVEHDR.SAV", "SAVEINFO.SAV", "THUMB.SAV", "WORLD.SAV", "SAVEDAT.SAV"}) game(name);
    return seen && Slots::Complete(folder, needed) && Slots::Retire(folder);
}
// FastKeepWorld: the game writes only its small files. Another thread writes the others and settles the slot, as in keepworld\writing.cpp.
bool keepsWorld;
Result saveKept(const Files& now) {
    const std::string folder = slot();
    if (!Slots::Protect(folder)) return Refused;
    const auto game = [&](const char* name) {   // nobody looks at the result
        fake::game = true;
        DWORD done = 0;
        const HANDLE h = fake::createFile((folder + "\\" + name).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) fake::writeFile(h, now.at(name).data(), DWORD(now.at(name).size()), &done, nullptr), fake::closeHandle(h);
        fake::game = false;
    };
    const auto ours = [&](const char* name) { return Slots::Store(folder + "\\" + name, now.at(name).data(), unsigned(now.at(name).size())); };
    game("SAVEHDR.SAV");
    bool ok = ours("WORLD.SAV");
    game("SAVEINFO.SAV");
    game("THUMB.SAV");
    ok = ours("SAVEDAT.SAV") && ok;
    unsigned copies = 0;
    ok = Slots::CopyRest(root + "\\current", folder, needed, copies) && ok;
    ok = ok && Slots::Complete(folder, needed) && Slots::Retire(folder);
    if (!ok) Slots::BringBack(folder);
    return ok ? Written : Failed;
}
Result save(const Files& now) {
    if (keepsWorld) return saveKept(now);
    if (!Slots::Protect(slot())) return Refused;
    if (writeAll(now) || !Slots::Unfinished(slot())) return Written;
    Slots::Renew(slot());
    if (writeAll(now)) return Written;
    Slots::BringBack(slot());
    return Failed;
}

const Files older = savegame("older"), old = savegame("old"), engines = savegame("without the mod"), fresh = savegame("new"), copied = savegame("copied by the player");
// left: 1 the .old of a finished save, 2 of a cut one, 3 of a cut one after which the engine or the player filled the slot, 4 forgotten markers in the slot,
// 5 a copy that the player called .old, 6 of a cut one with both markers, 7 of a cut one with a world from before the clock went back
struct Start {
    const char* name;
    bool slot, previous;
    int left, seconds;   // seconds: how much older than the slot the marker is, negative for a copy of the player
    const Files& had() const { return left == 3 ? engines : old; }
};
const Start starts[] = {{"slot and previous", true, true, 0, 0}, {"slot", true, false, 0, 0}, {"free slot", false, false, 0, 0}, {"finished .old", true, true, 1, 0}, {"cut .old", true, true, 2, 0},
    {"cut .old, slow", true, true, 2, 110}, {"cut .old, saved without the mod", true, true, 3, 130}, {"cut .old, saved without the mod, no previous", true, false, 3, 100000},
    {"cut .old, copy of the player in the slot", true, true, 3, -50}, {"cut .old, old copy of the player in the slot", true, false, 3, -100000},
    {"cut .old, both markers", true, true, 6, 0}, {"cut .old, the clock went back", true, true, 7, 0}, {"forgotten markers", true, true, 4, 100000}, {"the player's own .old", true, true, 5, 0}, {"the player's own .old, free slot", false, false, 5, 0}};
void mark(const std::string& folder, int seconds, const char* name = "unfinished.tmp") {
    HANDLE h = CreateFileA((folder + "\\" + name).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    ULARGE_INTEGER n{{t.dwLowDateTime, t.dwHighDateTime}};
    n.QuadPart -= seconds * 10'000'000ull;
    t = {n.LowPart, n.HighPart};
    SetFileTime(h, nullptr, nullptr, &t);
    CloseHandle(h);
}
void prepare(const Start& s) {
    remove(root);
    CreateDirectoryA(root.c_str(), nullptr);
    put(root + "\\current", {{"OTHER.SAV", fresh.at("OTHER.SAV")}, {"SAVEHDR.SAV", "stale"}, {"SAVEINFO.SAV", "stale"}, {"SAVEDAT.SAV", "stale"}});
    const bool cut = s.left == 2 || s.left == 6 || s.left == 7;
    if (s.slot) put(slot(), cut ? Files{{"SAVEHDR.SAV", "torn"}} : s.had());
    if (s.previous) put(root + "\\previous-savegame18", older);
    if (s.left == 1) put(slot() + ".old", older), mark(slot() + ".old", 0, "finished.tmp");
    if (cut || s.left == 3) put(slot() + ".old", old), mark(slot() + ".old", (std::max)(s.seconds, 0));
    if (s.left == 6) mark(slot() + ".old", 0, "finished.tmp");
    if (s.left == 7) mark(slot(), -3600, "OTHER.SAV");
    if (s.left == 3 && s.seconds < 0)
        for (auto& [name, text] : engines) mark(slot(), -s.seconds, name.c_str());
    if (s.left == 4) mark(slot(), s.seconds), mark(slot(), s.seconds, "finished.tmp");
    if (s.left == 5) put(slot() + ".old", copied);
}
void wrong(const Start& s, const std::string& how, const char* what) {
    if (++bad <= 20) std::printf("WRONG %s, %s: %s\n", s.name, how.c_str(), what);
}
// At any moment: what the player had is somewhere, complete, and nothing incomplete looks like a previous savegame.
void alive(const Start& s, const std::string& how) {
    if (s.left == 5 && get(slot() + ".old") != copied) wrong(s, how, "the copy of the player has changed");
    if (const Files p = get(root + "\\previous-savegame18"); p.count("SAVEINFO.SAV") && p != older && p != old && p != engines) wrong(s, how, "half a savegame looks like the previous one");
    if (!s.slot) return;
    const Files a = get(slot()), b = get(slot() + ".old"), c = get(root + "\\previous-savegame18");
    if (a != s.had() && b != s.had() && c != s.had()) wrong(s, how, "the older savegame is gone");
}
void settled(const Start& s, const std::string& how, int told) {   // told: Written, Failed or -1
    const Files now = get(slot()), previous = get(root + "\\previous-savegame18");
    if (s.left == 5) {
        if (get(slot() + ".old") != copied) wrong(s, how, "the copy of the player has changed");
    } else if (there(slot() + ".old")) wrong(s, how, "a .old folder is left");
    if (now == fresh) {
        if (s.slot && previous != s.had()) wrong(s, how, "the older one is not the previous one");
        if (told == Failed) wrong(s, how, "called failed, but the new one is there");
    } else {
        if (s.slot ? now != s.had() : !now.empty()) wrong(s, how, "the slot holds neither the old nor the new savegame");
        if (s.previous && previous != older && previous != old) wrong(s, how, "the previous one is broken");
        if (s.left == 3 && previous != old) wrong(s, how, "the one from before the cut save is gone");
        if (told == Written) wrong(s, how, "called written, but it is not there");
    }
}
void reset(int stopAt = 0, bool power = false, int failFrom = 0, int failTo = 0) {
    fake::step = 0, fake::stopAt = stopAt, fake::power = power, fake::failFrom = failFrom, fake::failTo = failTo, fake::game = fake::byGame = fake::held = false;
    fake::dirty.clear();
}

// Another savegame in the slot looks different, the same one does not.
void looks(const std::string& folder) {
    const Start s{"looks"};
    const std::vector<std::string> known = { "SAVEHDR.SAV", "SAVEDAT.SAV", "WORLD.SAV" };
    put(folder, {{"WORLD.SAV", "one"}, {"SAVEDAT.SAV", "two"}, {"SAVEHDR.SAV", "three"}, {"THUMB.SAV", "four"}});
    for (const std::string& name : known) mark(folder, 100, name.c_str());
    const auto first = Slots::Look(folder, known);
    mark(folder, 50, "THUMB.SAV");   // plugins write the picture and the name later
    if (Slots::Look(folder, known) != first) wrong(s, "nothing happens", "it looks different");
    for (const std::string& name : known) {
        const auto before = Slots::Look(folder, known);
        mark(folder, 40, name.c_str());
        if (Slots::Look(folder, known) == before) wrong(s, name, "written again, but it looks the same");
    }
    remove(folder);
}

int main(int count, char** args) {
    if (count < 2) return 2;
    const bool quick = count > 2;   // without a second interruption
    root = std::string(args[1]) + "\\slots";
    CreateDirectoryA(args[1], nullptr);
    looks(std::string(args[1]) + "\\looks");
    for (int k = 0; k < 2 * int(std::size(starts)); ++k) {
        const Start& s = starts[k / 2];
        keepsWorld = k % 2;
        prepare(s);
        reset();
        const Result plain = save(fresh);
        const int steps = fake::step;
        if (s.left == 5) {
            if (plain != Refused) wrong(s, "nothing happens", "the engine should write into this slot");
        } else {
            settled(s, "nothing happens", plain);
            if (get(slot()) != fresh) wrong(s, "nothing happens", "the new savegame is not there");
        }
        std::printf("%s%s: %d calls\n", s.name, keepsWorld ? ", the world is kept" : "", steps);

        // The next start of the game alone, stopped or with a call that fails.
        for (int kind = 0; s.left && kind < 4; ++kind)   // closed, power off, one call fails, all fail
            for (int k = 1;; ++k) {
                prepare(s);
                reset(kind < 2 ? k : 0, kind == 1, kind < 2 ? 0 : k, kind == 2 ? k : 1000000);
                const std::string how = std::string("only the repair, kind ") + std::to_string(kind) + " at " + std::to_string(k);
                bool cut = false;
                try { Slots::Repair(root); } catch (const fake::Stop&) { cut = true; }
                const bool last = kind < 2 ? !cut : fake::step < k;
                alive(s, how + " " + fake::last);
                reset();
                Slots::Repair(root);
                settled(s, how + " " + fake::last, -1);
                if (s.slot && get(slot()) != s.had()) wrong(s, how, "the slot does not hold what it should");
                ++runs;
                if (last) break;
            }

        // The game or the power goes at every call, then again in every call of the repair.
        for (int power = 0; power < 2; ++power)
            for (int k = 1; k <= steps; ++k)
                for (int again = 0;; ++again) {
                    prepare(s);
                    reset(k, power != 0);
                    try { save(fresh); } catch (const fake::Stop&) {}
                    std::string how = std::string(power ? "power off" : "closed") + " at call " + std::to_string(k) + " " + fake::last;
                    alive(s, how);
                    bool cut = false;
                    if (again) {
                        reset(again, power != 0);
                        try { Slots::Repair(root); } catch (const fake::Stop&) { cut = true; }
                        how += ", then in the repair at " + std::to_string(again) + " " + fake::last;
                        alive(s, how);
                    }
                    reset();
                    Slots::Repair(root);
                    settled(s, how, -1);
                    ++runs;
                    if ((again && !cut) || quick) break;
                }

        // One call fails, or everything from there on for a while.
        for (int length : {1, 3, 50, 1000000})
            for (int k = 1; k <= steps; ++k) {
                prepare(s);
                reset(0, false, k, length > 100000 ? length : k + length - 1);
                const Result told = save(fresh);
                const bool byGame = fake::byGame, held = fake::held, unseen = length <= 3 && told == Written && byGame;   // a write of the engine failed, which nobody can know
                const std::string how = std::to_string(length) + " calls fail from " + std::to_string(k) + " " + fake::last;
                const bool still = fake::step < fake::failTo;
                alive(s, how);
                reset();
                if (unseen) continue;
                if (told == Failed && length <= 3 && held) wrong(s, how, "somebody held a file for a moment, and the savegame is given up");
                if (told == Refused && still) {   // the engine cannot write either
                    Slots::Repair(root);
                    if (s.slot && get(slot()) != s.had()) wrong(s, how, "refused, and the older savegame is not back");
                } else if (told == Refused) {   // now the engine writes over the slot
                    if (s.slot && s.left != 2 && s.left < 6 && get(slot()) != s.had()) wrong(s, how, "refused, but the slot has changed");
                    put(slot(), fresh);
                    Slots::Repair(root);
                    if (get(slot()) != fresh) wrong(s, how, "the savegame of the engine is gone");
                } else {
                    Slots::Repair(root);
                    settled(s, how, told);
                }
                ++runs;
            }
    }
    remove(root);
    std::printf("%u runs, %u wrong\n", runs, bad);
    return bad != 0;
}
