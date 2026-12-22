#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

namespace deckwire {
constexpr unsigned KEY_COUNT = 15;
constexpr size_t MAX_BITMAP = 24576;
constexpr size_t MAX_JPEG = 16384;
constexpr unsigned PIXELS = 72 * 72;
constexpr unsigned RAW = PIXELS * 3;

enum class Format { AUTO, RGB, PNG, WEBP };
inline std::optional<Format> parse_format(std::string_view input) {
  if (input == "Auto") return Format::AUTO;
  if (input == "RGB") return Format::RGB;
  if (input == "PNG") return Format::PNG;
  if (input == "WebP") return Format::WEBP;
  return std::nullopt;
}

inline const char* format_name(Format f) {
  switch (f) {
    case Format::PNG: return "png";
    case Format::WEBP: return "webp";
    case Format::AUTO: return "auto";
    default: return "rgb";
  }
}

inline void rotate(uint8_t* rgb) {
  for (unsigned i = 0; i < PIXELS / 2; i++)
    for (unsigned c = 0; c < 3; c++) std::swap(rgb[i * 3 + c], rgb[(PIXELS - i - 1) * 3 + c]);
}
}  // namespace deckwire
