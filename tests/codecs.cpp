#include "codecs.h"
#include "capabilities.h"
#include <webp/encode.h>
#include <cassert>
#include <cstring>
#include <iostream>
#include <vector>

using namespace deckwire;

int main() {
  uint8_t rgb[RAW], decoded[RAW];
  for (unsigned i = 0; i < RAW; ++i) rgb[i] = (i * 13 + i / 221) % 256;
  for (size_t n : {1u, 2u, 3u, 127u, 2048u, RAW - 1, RAW}) {
    std::string wire = base64({reinterpret_cast<char*>(rgb), n});
    assert(!unpack_image(wire, decoded, n - 1));
    assert(unpack_image(wire, decoded, n) == n);
    assert(!memcmp(rgb, decoded, n));
    wire[0] = '\xff';
    assert(!unpack_image(wire, decoded, n));
  }
  for (auto bad : {"", "AA", "A===", "ABC=", "AA=A", "AA==AAAA", "AAAA    ", "AA==\n", "----", "!AAA"})
    assert(!unpack_image(bad, decoded, RAW));
  for (int w : {72, 71}) {
    png_image img{};
    img.version = PNG_IMAGE_VERSION;
    img.width = w;
    img.height = 72;
    img.format = PNG_FORMAT_RGB;
    png_alloc_size_t length = 0;
    assert(png_image_write_to_memory(&img, nullptr, &length, 0, rgb, 216, nullptr));
    std::vector<uint8_t> png(length);
    assert(png_image_write_to_memory(&img, png.data(), &length, 0, rgb, 216, nullptr));
    assert(decode_compressed(Format::PNG, png.data(), length, decoded) == (w == 72));
    if (w == 72) assert(!memcmp(rgb, decoded, RAW));
    assert(!decode_compressed(Format::PNG, png.data(), length / 2, decoded));
    assert(!decode_compressed(Format::WEBP, png.data(), length, decoded));
    png_image_free(&img);

    uint8_t* webp = nullptr;
    memset(decoded, 0, sizeof decoded);
    auto n = WebPEncodeLosslessRGB(rgb, w, 72, 216, &webp);
    assert(n > 0);
    assert(decode_compressed(Format::WEBP, webp, n, decoded) == (w == 72));
    if (w == 72) assert(!memcmp(rgb, decoded, RAW));
    assert(!decode_compressed(Format::WEBP, webp, n / 2, decoded));
    assert(!decode_compressed(Format::PNG, webp, n, decoded));
    WebPFree(webp);
  }
  uint8_t* lossy = nullptr;
  auto n = WebPEncodeRGB(rgb, 72, 72, 216, 50, &lossy);
  assert(n && !decode_compressed(Format::WEBP, lossy, n, decoded));
  WebPFree(lossy);
  for (auto format : {Format::PNG, Format::WEBP}) {
    assert(!decode_compressed(format, nullptr, 3, decoded));
    assert(!decode_compressed(format, rgb, MAX_BITMAP, decoded));
    assert(!decode_compressed(format, rgb, 3, decoded));
  }
  std::cout << "PNG and lossless WebP round-trip and rejection tests passed\n";
}
