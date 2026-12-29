#pragma once
#include <Windows.h>
#include <string>
#include <vector>

// The folders of the savegames. Nothing here knows the game: tests\slots includes Slots.cpp and stops it at every single step.
//
//   Protect    savegame18 becomes savegame18.old, with a marker in it, and a new and empty savegame18 takes its place
//   Complete   everything of the new one is there and on the disk
//   Retire     the new one counts, and savegame18.old becomes previous-savegame18
//   BringBack  the new one is given up, and savegame18.old is savegame18 again
//
// Only names change, nothing is copied. Wherever that stops, Repair finishes it or takes the older savegame back.
namespace Slots {
  struct Trouble { const char* step; DWORD error; };
  extern Trouble g_trouble;                          // the first thing that failed since somebody emptied it, for the log

  bool Protect(const std::string& folder);           // false = something holds the folder, nothing has changed
  bool Unfinished(const std::string& folder);        // the older one is aside and still counts
  void Renew(const std::string& folder);             // the same save begins once more, while the older one is aside
  bool Store(const std::string& path, const void* data, unsigned size);
  // all files of another folder that the new one does not have yet, but none of files: the save writes those itself
  bool CopyRest(const std::string& from, const std::string& folder, const std::vector<std::string>& files, unsigned& copies);
  // files: names that have to be there and must not be empty. All other files only have to be on the disk
  bool Complete(const std::string& folder, const std::vector<std::string>& files);
  bool Retire(const std::string& folder);            // after Protect and Complete. false = the older one still counts
  void BringBack(const std::string& folder);

  struct Left { std::string folder; bool unfinished; };   // unfinished = the older savegame is back
  std::vector<Left> Repair(const std::string& saves);     // what an earlier run of the game did not finish

  // Size and time of these files: the player may put another savegame into the slot while the game runs.
  std::vector<unsigned long long> Look(const std::string& folder, const std::vector<std::string>& files);
}
