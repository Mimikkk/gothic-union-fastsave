#include "variables.hpp"
#include <charconv>
#include <cstring>

namespace quickload::variables {
namespace {
struct Cursor {
  const char *p, *end;
  bool fine = true;
  bool fail() { return fine = false; }
};
// "symName12=string:NAME", every entry in a line of its own
struct Text : Cursor {
  std::string_view line(std::string_view name, int number, std::string_view behind, std::string_view type) {
    char digits[12];
    const auto last = std::to_chars(digits, digits + sizeof(digits), number).ptr;
    while (p < end && *p == '\t') ++p;
    for (std::string_view part : { name, std::string_view(digits, number < 0 ? 0 : last - digits), behind, type }) {
      if (size_t(end - p) < part.size() || std::memcmp(p, part.data(), part.size())) return fail(), std::string_view();
      p += part.size();
    }
    const char *const from = p, *const stop = static_cast<const char*>(std::memchr(p, '\n', end - p));
    if (!stop) return fail(), std::string_view();
    p = stop + 1;
    return { from, size_t(stop - from) };
  }
  int number(std::string_view digits) {
    int value = 0;
    const auto [last, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (error != std::errc() || last != digits.data() + digits.size()) fail();
    return value;
  }
  int total() { return number(line("numSymbols", -1, "", "=int:")); }
  std::string_view name(int i) { return line("symName", i, "", "=string:"); }
  int count(int i) { return number(line("symName", i, "cnt", "=int:")); }
  int value(int i, int k) {
    char behind[14] = "_";
    const auto last = std::to_chars(behind + 1, behind + sizeof(behind), k).ptr;
    return number(line("symValue", i, { behind, size_t(last - behind) }, "=int:"));
  }
};
// [12h][4 number of the name of the entry][type: 1 text, 2 number][2 length and the text, or 4]
struct Safe : Cursor {
  bool entry(char type) {
    if (end - p < 10 || p[0] != 0x12 || p[5] != type) return fail();
    p += 6;
    return true;
  }
  int number() {
    if (!entry(2)) return 0;
    int value;
    std::memcpy(&value, p, 4);
    p += 4;
    return value;
  }
  int total() { return number(); }
  std::string_view name(int) {
    if (!entry(1)) return {};
    unsigned short size;
    std::memcpy(&size, p, 2);
    if (end - p < 2 + size) return fail(), std::string_view();
    p += 2 + size;
    return { p - size, size };
  }
  int count(int) { return number(); }
  int value(int, int) { return number(); }
};
template <class In> bool read(In in, const char* file, List& out) {
  const int total = in.total();
  if (!in.fine || total < 1 || total > in.end - in.p) return false;
  out.names.reserve(total), out.counts.reserve(total), out.values.reserve(total * 2);
  for (int i = 0; i < total; ++i) {
    out.names.push_back(in.name(i));
    out.counts.push_back(in.fine ? in.count(i) : -1);
    if (!in.fine || out.counts.back() < 0 || out.counts.back() > in.end - in.p) return false;
    for (int k = 0; k < out.counts.back(); ++k) out.values.push_back(in.value(i, k));
    if (!in.fine) return false;
  }
  out.to = unsigned(in.p - file);
  return true;
}
}
bool read(const char* file, unsigned size, unsigned from, bool text, List& out) {
  out = {};
  if (from >= size) return false;
  const Cursor at{ file + from, file + size };
  return text ? read(Text{ at }, file, out) : read(Safe{ at }, file, out);
}
}
