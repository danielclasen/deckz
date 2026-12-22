#pragma once
#include "idle.h"
#include <cstdint>
#include <string>
#include <string_view>

namespace deckwire {
enum class Format { AUTO, RGB, PNG, WEBP };
inline const char* format_name(Format f) {
  switch (f) {
    case Format::PNG: return "png";
    case Format::WEBP: return "webp";
    case Format::AUTO: return "auto";
    default: return "rgb";
  }
}

inline int decimal(std::string_view s, int maximum) {
  if (s.empty()) return -1;
  int value = 0;
  for (char c : s) {
    if (c < '0' || c > '9' || value > maximum / 10) return -1;
    value = value * 10 + c - '0';
    if (value > maximum) return -1;
  }
  return value;
}

inline int api_minor(std::string_view version) {
  if (version.substr(0, 2) != "1.") return -1;
  version.remove_prefix(2);
  auto dot = version.find('.');
  if (dot != version.npos && decimal(version.substr(dot + 1), 9999) < 0) return -1;
  return decimal(version.substr(0, dot), 999);
}
inline bool supports_minor(std::string_view version, int minor) {
  return api_minor(version) >= minor;
}

inline bool contains(std::string_view csv, std::string_view item) {
  while (!csv.empty()) {
    auto comma = csv.find(',');
    if (csv.substr(0, comma) == item) return true;
    if (comma == csv.npos) break;
    csv.remove_prefix(comma + 1);
  }
  return false;
}

inline Format choose_format(std::string_view offered, Format preference) {
  if ((preference == Format::AUTO || preference == Format::WEBP) && contains(offered, "webp"))
    return Format::WEBP;
  if ((preference == Format::AUTO || preference == Format::PNG) && contains(offered, "png"))
    return Format::PNG;
  return Format::RGB;
}

struct Endpoint {
  bool websocket = false;
  std::string hostname, port, path;
  bool parse(std::string_view text) {
    *this = {};
    if (text.empty() || text.size() > 180) return false;
    for (unsigned char c : text) if (c <= 32 || c >= 127 || c == '@' || c == '#' || c == '\\') return false;
    if (text.substr(0, 6) == "tcp://") text.remove_prefix(6);
    else if (text.substr(0, 5) == "ws://") {
      websocket = true;
      text.remove_prefix(5);
    }
    const size_t slash = text.find('/');
    if (slash != text.npos) {
      if (!websocket) return false;
      path = text.substr(slash);
      text = text.substr(0, slash);
    } else path = "/";
    const size_t colon = text.find(':');
    hostname = text.substr(0, colon);
    if (hostname.empty() || hostname.find_first_not_of(
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._") != hostname.npos) return false;
    port = colon == text.npos ? (websocket ? "16623" : "16622") : std::string(text.substr(colon + 1));
    return port.size() <= 5 && decimal(port, 65535) > 0;
  }
};

struct Preferences {
  IdleSettings idle;
  int brightness = -1, lock_level = 25, limit = 100;
  bool dim = false;
  unsigned interval = 30;
  int level(bool locked) const {
    if (brightness < 0) return -1;
    int ceiling = locked && dim && lock_level < limit ? lock_level : limit;
    return brightness < ceiling ? brightness : ceiling;
  }
};

inline bool notice_url(std::string_view url) {
  if (url.empty()) return true;  // clear the notification
  if (url.substr(0, 8) != "https://" || url.size() > 180) return false;
  url.remove_prefix(8);
  Endpoint origin;
  if (!origin.parse(url.substr(0, url.find_first_of("/?#"))) || origin.websocket) return false;
  for (unsigned char c : url)
    if (c <= 32 || c >= 127 || c == '@' || c == '"' || c == '\\' || c == '\'') return false;
  return true;
}

inline std::string base64(std::string_view input) {
  constexpr char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string result;
  result.reserve((input.size() + 2) / 3 * 4);
  unsigned acc = 0, bits = 0;
  for (unsigned char c : input) {
    acc = (acc << 8) | c;
    bits += 8;
    while (bits >= 6) {
      bits -= 6;
      result += table[(acc >> bits) & 63];
    }
  }
  if (bits) result += table[(acc << (6 - bits)) & 63];
  while (result.size() % 4) result += '=';
  return result;
}

inline std::string settings_fields() {
  return base64(
      R"json([{"id":"lockDim","label":"Dim while locked","type":"checkbox","default":false},)json"
      R"json({"id":"lockLevel","label":"Locked brightness limit (%)","type":"number","min":1,"max":100,"default":25},)json"
      R"json({"id":"idleDimAfter","label":"Dim after (seconds, 0 disables)","type":"number","min":0,"max":86400,"default":120},)json"
      R"json({"id":"idleDimLevel","label":"Dim brightness (%)","type":"number","min":1,"max":100,"default":15},)json"
      R"json({"id":"idleSleepAfter","label":"Sleep after (seconds, 0 disables)","type":"number","min":0,"max":86400,"default":300},)json"
      R"json({"id":"idleSleepLevel","label":"Sleep brightness (%)","type":"number","min":0,"max":100,"default":0},)json"
      R"json({"id":"idleWakeOnly","label":"First press only wakes a black sleeping display","type":"checkbox","default":true},)json"
      R"json({"id":"idleFadeMs","label":"Idle fade (ms)","type":"number","min":0,"max":10000,"default":500},)json"
      R"json({"id":"statsSeconds","label":"Diagnostics interval (seconds)","type":"number","min":5,"max":300,"default":30}])json");
}

inline std::string variables() {
  return base64(
      R"json([{"id":"usb","name":"USB attached","type":"input"},)json"
      R"json({"id":"uptime","name":"Bridge uptime in seconds","type":"input"},)json"
      R"json({"id":"images","name":"Images delivered","type":"input"},)json"
      R"json({"id":"format","name":"Image format","type":"input"},)json"
      R"json({"id":"hits","name":"Bitmap ID hits","type":"input"},)json"
      R"json({"id":"brightness","name":"Applied brightness","type":"input"},)json"
      R"json({"id":"limit","name":"Brightness limit (1 to 100, empty to clear)","type":"output"}])json");
}

inline std::string variable(const std::string& id, const char* name, const std::string& value) {
  return "SET-VARIABLE-VALUE DEVICEID=" + id + " VARIABLE=" + name + " VALUE=" + base64(value) + "\n";
}

// Preserve fast USB resets without leaving a phantom surface indefinitely.
struct Presence {
  bool detached = false;
  uint32_t since = 0;
  bool wanted(bool attached, bool keep_online, bool active, uint32_t now) {
    if (keep_online || attached) {
      detached = false;
      return true;
    }
    if (!active) return false;
    if (!detached) {
      detached = true;
      since = now;
    }
    return now - since < 3000;
  }
};
}  // namespace deckwire
