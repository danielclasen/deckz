#pragma once
#include "image.h"
#include <cstring>
#include <string_view>
#include <array>
#include <png.h>
#include <webp/decode.h>

namespace deckwire {
// Decode the standard, padded Base64 used for public bitmap data. Bound
// the output before writing a single byte. Keep private configuration and
// credential handling on the platform libraries.
inline size_t unpack_image(std::string_view input, uint8_t* output, size_t capacity) {
  static constexpr auto table = [] {
    std::array<uint8_t, 256> values{};
    for (auto& index : values) index = 255;
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (unsigned i = 0; i < 64; ++i) values[static_cast<unsigned char>(alphabet[i])] = i;
    return values;
  }();
  if (!output || input.empty() || input.size() > MAX_BITMAP || input.size() % 4) return 0;
  const auto* src = reinterpret_cast<const unsigned char*>(input.data());
  const size_t last = input.size() - 4;
  unsigned pad = (src[last + 3] == '=') + (src[last + 2] == '=');
  size_t size = input.size() / 4 * 3 - pad;
  if (size > capacity) return 0;
  auto* dst = output;
  for (size_t i = 0; i < last; i += 4) {
    unsigned a = table[src[i]], b = table[src[i + 1]], c = table[src[i + 2]], d = table[src[i + 3]];
    if ((a | b | c | d) > 63) return 0;
    *dst++ = (a << 2) | (b >> 4);
    *dst++ = (b << 4) | (c >> 2);
    *dst++ = (c << 6) | d;
  }
  unsigned a = table[src[last]], b = table[src[last + 1]];
  unsigned c = pad == 2 ? 0 : table[src[last + 2]], d = pad ? 0 : table[src[last + 3]];
  if ((a | b | c | d) > 63 || (pad == 2 && (b & 15)) || (pad == 1 && (c & 3))) return 0;
  *dst++ = (a << 2) | (b >> 4);
  if (pad < 2) *dst++ = (b << 4) | (c >> 2);
  if (!pad) *dst = (c << 6) | d;
  return size;
}

// A data URL is never passed through to the USB endpoint. Check the image
// dimensions before allocating an output or invoking a full decode.
inline bool decode_compressed(Format format, const uint8_t* src, size_t size, uint8_t* rgb) {
  if (!src || !rgb || !size || size > MAX_BITMAP * 3 / 4) return false;
  if (format == Format::PNG) {
    png_image img{};
    img.version = PNG_IMAGE_VERSION;
    bool ok = png_image_begin_read_from_memory(&img, src, size) && img.width == 72 && img.height == 72;
    if (ok) {
      img.format = PNG_FORMAT_RGB;
      ok = png_image_finish_read(&img, nullptr, rgb, 0, nullptr);
    }
    png_image_free(&img);
    return ok;
  }
  if (format == Format::WEBP) {
    WebPBitstreamFeatures info{};
    return WebPGetFeatures(src, size, &info) == VP8_STATUS_OK && info.width == 72 && info.height == 72 &&
           !info.has_animation && info.format == 2 && WebPDecodeRGBInto(src, size, rgb, RAW, 72 * 3);
  }
  return false;
}
}  // namespace deckwire
