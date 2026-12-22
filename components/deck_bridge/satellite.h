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
         "BITMAP_FORMAT=rgb BRIGHTNESS=0 PINCODE_LOCK=FULL\n";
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
// Companion owns the PIN. Store only its display state and a bounded dot count.
struct PinPad {
  static constexpr int BLANK = -1, STATUS = -2;
  bool locked = false;
  unsigned dots = 0;
  int rotation = 0;

  // The input map and the artwork must always agree, including in portrait.
  int symbol(int key_index) const {
    if (key_index < 0 || key_index >= 15) return BLANK;
    constexpr int landscape[] = {BLANK, 7, 8, 9, BLANK, STATUS, 4, 5, 6, 0, BLANK, 1, 2, 3, BLANK};
    constexpr int portrait[] = {BLANK, STATUS, BLANK, 7, 8, 9, 4, 5, 6, 1, 2, 3, BLANK, 0, BLANK};
    const int x = key_index % 5, y = key_index / 5;
    switch (rotation) {
      case 90: return portrait[x * 3 + 2 - y];
      case -90: return portrait[(4 - x) * 3 + y];
      case 180: return landscape[14 - key_index];
      default: return landscape[key_index];
    }
  }

  bool update(std::string_view message) {
    auto flag = field(message, "LOCKED");
    if (flag != "1" && flag != "0") return false;
    auto angle = field(message, "ROTATION");
    int degrees = 0;
    if (angle == "90") degrees = 90;
    else if (angle == "-90") degrees = -90;
    else if (angle == "180") degrees = 180;
    else if (!angle.empty() && angle != "0") return false;
    auto count = field(message, "CHARACTER_COUNT");
    if (count.empty()) return false;
    unsigned n = 0;
    for (char c : count) {
      if (c < '0' || c > '9') return false;
      n = n * 10 + (c - '0');
      if (n > 8) n = 8;
    }
    locked = flag == "1";
    dots = locked ? n : 0;
    rotation = locked ? degrees : 0;
    return true;
  }
};

struct Protocol {
  std::string id;
  bool registered = false, requested = false;
  PinPad pad;
  uint16_t normal_down = 0;
  explicit Protocol(std::string name) : id(std::move(name)) {}
  void reset() {
    registered = requested = false;
    pad = {};
    normal_down = 0;
  }

  std::string input(int index, bool down, bool physical) {
    if (!registered || index < 0 || index >= 15) return {};
    if (pad.locked) {
      int digit = pad.symbol(index);
      if (!physical || !down || digit < 0) return {};
      return "PINCODE-KEY DEVICEID=" + id + " KEY=" + std::to_string(digit) + "\n";
    }
    // A final PIN digit may be released after the normal page is back.
    const uint16_t bit = 1u << index;
    if (down) normal_down |= bit;
    else if (normal_down & bit) normal_down &= ~bit;
    else return {};
    return press(id, index, down);
  }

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
    // The first drawing can be queued before ADD-DEVICE OK. Late page
    // bitmaps and clears must never overwrite a local PIN keypad.
    if (cmd == "LOCKED-STATE") {
      if (!pad.update(s)) return false;
      normal_down = 0;
      return true;
    }
    if (pad.locked) return true;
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
