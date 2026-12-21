#pragma once
#include <string>
#include <string_view>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace deckwire {
constexpr unsigned PIXELS = 72 * 72;
constexpr unsigned RAW = PIXELS * 3;
constexpr unsigned MAX_LINE = 24576;

// Legacy 5x3 grid as supported by Companion's Satellite TCP service.
inline std::string hello(const std::string& id) {
  return "ADD-DEVICE DEVICEID=" + id +
         " PRODUCT_NAME=\"Stream Deck MK.2 Scissor\" KEYS_TOTAL=15 KEYS_PER_ROW=5 BITMAPS=72 "
         "BITMAP_FORMAT=rgb BRIGHTNESS=0\n";
}
inline std::string press(const std::string& id, int index, bool down) {
  return "KEY-PRESS DEVICEID=" + id + " KEY=" + std::to_string(index) + " PRESSED=" + (down ? "1\n" : "0\n");
}
inline std::string_view field(std::string_view line, std::string_view name) {
  while (!line.empty()) {
    while (!line.empty() && line.front() == ' ') line.remove_prefix(1);
    auto split = line.find_first_of("= ");
    if (split == line.npos) break;
    auto key = line.substr(0, split);
    char separator = line[split];
    line.remove_prefix(split + 1);
    if (separator != '=') continue;
    bool quoted = !line.empty() && line.front() == '"';
    if (quoted) line.remove_prefix(1);
    auto end = line.find(quoted ? '"' : ' ');
    if (quoted && end == line.npos) return {};
    if (key == name) return line.substr(0, end);
    if (end == line.npos) break;
    line.remove_prefix(end + 1);
  }
  return {};
}
inline int key(std::string_view line) {
  auto s = field(line, "KEY");
  if (s.empty() || s.size() > 2) return -1;
  int k = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return -1;
    k = k * 10 + c - '0';
  }
  return k < 15 ? k : -1;
}
inline void rotate(uint8_t* rgb) {
  for (unsigned i = 0; i < PIXELS / 2; i++)
    for (unsigned c = 0; c < 3; c++) std::swap(rgb[i * 3 + c], rgb[(PIXELS - i - 1) * 3 + c]);
}
struct Protocol {
  std::string id;
  bool registered = false, requested = false;
  explicit Protocol(std::string name) : id(std::move(name)) {}
  void reset() { registered = requested = false; }

  // Companion may send the duplicate-ID error to a previous connection.
  // PONG traffic on the new socket must not extend registration forever.
  bool registration_expired(uint32_t opened, uint32_t now) const {
    return !registered && now - opened >= 6000;
  }

  template <class Send, class Bitmap>
  bool line(std::string_view s, Send send, Bitmap bitmap) {
    if (s.size() > MAX_LINE) return false;
    if (!s.empty() && s.back() == '\r') s.remove_suffix(1);
    auto cmd = s.substr(0, s.find(' '));
    if (cmd == "PING") return send("PONG" + std::string(s.substr(4)) + "\n");
    if (cmd == "BEGIN" && !requested) {
      requested = true;
      return send(hello(id));
    }
    if (field(s, "DEVICEID") != id) return true;
    if (cmd == "ADD-DEVICE") {
      registered = requested && s.substr(0, 13) == "ADD-DEVICE OK";
      return registered;
    }
    if (!requested) return true;
    if (cmd == "KEYS-CLEAR") bitmap(-1, {});
    if (cmd == "KEY-STATE") {
      int k = key(s);
      auto data = field(s, "BITMAP");
      if (k >= 0 && (data.empty() || data.size() == RAW * 4 / 3)) bitmap(k, data);
    }
    return true;
  }
};
}  // namespace deckwire
