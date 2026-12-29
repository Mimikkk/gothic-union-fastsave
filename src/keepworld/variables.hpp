// The script variables in SAVEDAT.SAV. Nothing here knows the game: test/files runs it alone.
#pragma once
#include <string_view>
#include <vector>

namespace quickload::variables {
struct List {
  std::vector<std::string_view> names;   // in the file
  std::vector<int> counts, values;       // one count for each name, all their values in a row
  unsigned to = 0;                       // where the next entry begins
};
// from: the entry "numSymbols". text: ASCII as in Archolos, else BIN_SAFE as in Gothic II. False when anything is not as expected.
bool read(const char* file, unsigned size, unsigned from, bool text, List& out);
}
