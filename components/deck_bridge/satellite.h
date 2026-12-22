#pragma once
#include "capabilities.h"
#include "frames.h"
#include "pinpad.h"
#include <string>
#include <string_view>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace deckwire {
constexpr unsigned MAX_LINE = MAX_BITMAP + 1024;

// Legacy 5x3 grid as supported by Companion's Satellite TCP service.
inline std::string hello(const std::string& id, Format format = Format::RGB, bool modern = false) {
  std::string message = "ADD-DEVICE DEVICEID=" + id +
         " PRODUCT_NAME=\"Stream Deck MK.2 Scissor\" KEYS_TOTAL=15 KEYS_PER_ROW=5 BITMAPS=72 "
         "BRIGHTNESS=1 PINCODE_LOCK=FULL BITMAP_FORMAT=" + format_name(format);
  if (modern) {
    message += " CONFIG_FIELDS=" + settings_fields() + " VARIABLES=" + variables();
    message += " CAN_CHANGE_PAGE=\"Allow navigation from ESPHome\"";
  }
  return message + "\n";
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
inline bool update_pad(PinPad& pad, std::string_view message) {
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
  pad.locked = flag == "1";
  pad.dots = pad.locked ? n : 0;
  pad.rotation = pad.locked ? degrees : 0;
  return true;
}

// Arguments point into the current wire line and live only for the callback.
struct Control {
  enum class Kind { Brightness, DeviceConfig, Limit, Clear, Evict, EvictAll };
  explicit Control(Kind type, std::string_view value = {}, int brightness = -1)
      : kind(type), data(value), level(brightness) {}
  Kind kind;
  std::string_view data;
  int level;
};

struct Protocol {
  std::string id;
  bool registered = false, requested = false;
  bool modern = false, preview = false, negotiating = false, cache_pending = false, cached = false;
  Format preference = Format::AUTO, format = Format::RGB;
  std::string version;
  PinPad pad;
  uint16_t normal_down = 0;
  explicit Protocol(std::string name) : id(std::move(name)) {}
  void reset() {
    registered = requested = false;
    modern = negotiating = cache_pending = cached = false;
    version.clear();
    format = Format::RGB;
    pad = {};
    normal_down = 0;
  }
  std::string navigate(bool forward) const {
    if (!registered || !modern || pad.locked) return {};
    return "CHANGE-PAGE DEVICEID=" + id + " DIRECTION=" + (forward ? "1\n" : "0\n");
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

  template <class Send, class Bitmap, class OnControl>
  bool line(std::string_view s, Send send, Bitmap bitmap, OnControl control) {
    if (s.size() > MAX_LINE) return false;
    if (!s.empty() && s.back() == '\r') s.remove_suffix(1);
    auto cmd = s.substr(0, s.find(' '));
    if (cmd == "PING") return s.size() <= 512 && send("PONG" + std::string(s.substr(4)) + "\n");
    if (cmd == "BEGIN" && !requested && !negotiating) {
      version = field(s, "ApiVersion").substr(0, 32);
      modern = supports_minor(version, 10);
      if (modern) {
        negotiating = true;
        return true;
      }
      requested = true;
      return send(hello(id));
    }
    if (cmd == "CAPS" && negotiating) {
      negotiating = false;
      if (supports_minor(version, 12)) format = choose_format(field(s, "BITMAP_FORMATS"), preference);
      if (preview && supports_minor(version, 16) && field(s, "BITMAP_CACHE") == "1") {
        cache_pending = true;
        if (!send("BITMAP-CACHE BYTES=" + std::to_string(CACHE_BUDGET) + "\n")) return false;
      }
      requested = true;
      return send(hello(id, format, true));
    }
    // Cache operations belong to the socket, not to an individual device.
    if (cmd == "BITMAP-CACHE" && cache_pending) {
      cache_pending = false;
      const auto reply = s.size() > cmd.size() ? s.substr(cmd.size() + 1) : std::string_view{};
      const auto status = reply.substr(0, reply.find(' '));
      cached = status == "OK" &&
               decimal(field(s, "BYTES"), CACHE_BUDGET) == static_cast<int>(CACHE_BUDGET);
      if (!cached && status != "ERROR") {
        preview = false;
        return false;
      }
      return true;
    }
    using Kind = Control::Kind;
    if (cmd == "BITMAP-EVICT" && cached) {
      if (field(s, "ALL") == "1") return control(Control{Kind::EvictAll});
      return control(Control{Kind::Evict, field(s, "BITMAP_IDS")});
    }
    if (field(s, "DEVICEID") != id) return true;
    if (cmd == "ADD-DEVICE") {
      registered = requested && s.substr(0, 14) == "ADD-DEVICE OK ";
      return registered;
    }
    if (!requested) return true;
    // The first drawing can be queued before ADD-DEVICE OK. Late page
    // bitmaps and clears must never overwrite a local PIN keypad.
    if (cmd == "LOCKED-STATE") {
      bool was_locked = pad.locked;
      if (!update_pad(pad, s)) return false;
      if (was_locked != pad.locked) normal_down = 0;
      return true;
    }
    if (cmd == "BRIGHTNESS") {
      int level = decimal(field(s, "VALUE"), 100);
      return level < 0 || control(Control{Kind::Brightness, {}, level});
    }
    if (cmd == "VARIABLE-VALUE" && field(s, "VARIABLE") == "limit")
      return control(Control{Kind::Limit, field(s, "VALUE")});
    if (cmd == "DEVICE-CONFIG") return control(Control{Kind::DeviceConfig, field(s, "CONFIG")});
    if (cmd == "KEYS-CLEAR" && !pad.locked) return control(Control{Kind::Clear});
    if (cmd == "KEY-STATE") {
      int k = key(s);
      auto data = field(s, "BITMAP");
      auto tag = field(s, "BITMAP_ID");
      if (k < 0 || (pad.locked && tag.empty())) return true;
      if (!tag.empty() && (!cached || !Frames::valid_id(tag))) return false;
      if (data.size() > MAX_BITMAP) return false;
      if (!data.empty() && data.size() != RAW * 4 / 3 &&
          data.substr(0, 22) != "data:image/png;base64," &&
          data.substr(0, 23) != "data:image/webp;base64,") return tag.empty();
      if (!bitmap(k, data, tag, !pad.locked)) return false;
      if (!tag.empty() && !data.empty())
        return send("BITMAP-COST BITMAP_ID=" + std::string(tag) + " BYTES=" + std::to_string(sizeof(Frame)) + "\n");
    }
    return true;
  }
};
}  // namespace deckwire
