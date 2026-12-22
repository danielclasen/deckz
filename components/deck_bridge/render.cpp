#include "render.h"
#include "pinpad.h"
#include "codecs.h"
#include "deck_bridge.h"
#include "esp_jpeg_enc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <algorithm>
namespace esphome::deck_bridge {
using namespace deckwire;
bool Canvas::init() {
  rgb = (uint8_t*)heap_caps_aligned_alloc(16, RAW, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  jpg = (uint8_t*)heap_caps_aligned_alloc(16, 16384, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  packed = (uint8_t*)heap_caps_malloc(MAX_BITMAP * 3 / 4, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!rgb || !jpg || !packed) return false;
  jpeg_enc_config_t cfg = DEFAULT_JPEG_ENC_CONFIG();
  cfg.width = 72;
  cfg.height = 72;
  cfg.src_type = JPEG_PIXEL_FORMAT_RGB888;
  cfg.subsampling = JPEG_SUBSAMPLE_420;
  cfg.quality = 87;
  return jpeg_enc_open(&cfg, &encoder) == JPEG_ERR_OK;
}
size_t Canvas::encode() {
  rotate(rgb);
  int n = 0;
  auto err = jpeg_enc_process(encoder, rgb, RAW, jpg, MAX_JPEG, &n);
  return err == JPEG_ERR_OK && n > 0 && n <= (int)MAX_JPEG ? n : 0;
}
bool Canvas::save(int key) {
  size_t n = encode();
  return n && store_image(key, jpg, n);
}
size_t Canvas::encode_bitmap(std::string_view encoded) {
  if (encoded.empty())
    memset(rgb, 0, RAW);
  else {
    Format type = Format::RGB;
    if (encoded.substr(0, 22) == "data:image/png;base64,") {
      type = Format::PNG;
      encoded.remove_prefix(22);
    } else if (encoded.substr(0, 23) == "data:image/webp;base64,") {
      type = Format::WEBP;
      encoded.remove_prefix(23);
    }
    auto* out = type == Format::RGB ? rgb : packed;
    size_t limit = type == Format::RGB ? RAW : MAX_BITMAP * 3 / 4;
    size_t n = unpack_image(encoded, out, limit);
    if (!n) return 0;
    if (type == Format::RGB ? n != RAW : !decode_compressed(type, packed, n, rgb)) return 0;
  }
  return encode();
}
bool Canvas::bitmap(int key, std::string_view encoded) {
  size_t n = encode_bitmap(encoded);
  return n && store_image(key, jpg, n);
}
void Canvas::offline() {
  // Overwrite every cached button so a USB reattach can't replay stale controls.
  auto n = encode_bitmap({});
  if (n) for (int i = 0; i < 15; ++i) store_image(i, jpg, n);
  tile(7, "OFFLINE", false);
}
void Canvas::pin_key(int key, const PinPad& pad) {
  draw_pin_key(rgb, pad, key);
  if (!save(key)) ESP_LOGE("deck.render", "Could not render PIN keypad");
}
// Five rows of three-bit strokes per glyph.
static constexpr const char* glyphs[] = {
    "75557", "26227", "71747", "71717", "55711", "74717", "74757", "71111", "75757", "75717",
    "25755", "65656", "34443", "65556", "74647", "74644", "34553", "55755", "72227", "11152",
    "55655", "44447", "57755", "57775", "75557", "75744", "75573", "65655", "34716", "72222",
    "55557", "55552", "55775", "55255", "55222", "71247", "00700", "00002", "02720", "00000"};
void Canvas::tile(int key, const std::string& config, bool down) {
  std::string label = config.substr(0, config.find('|'));
  if (label.empty()) label = std::to_string(key + 1);
  if (label.size() > 10) label.resize(10);
  auto pixel = [&](int x, int y, unsigned c) {
    auto p = rgb + (y * 72 + x) * 3;
    p[0] = c >> 16;
    p[1] = c >> 8;
    p[2] = c;
  };
  const unsigned colors[] = {0x146f85, 0x444cb0, 0x874990, 0x985026, 0x166451};
  for (int y = 0; y < 72; y++)
    for (int x = 0; x < 72; x++) {
      int edge = std::min({x, y, 71 - x, 71 - y});
      pixel(x, y, edge < 2 ? 0x06121b : down ? 0x009b70 : edge < 5 ? colors[key % 5] : 0x10213a);
    }
  int rows = label.size() > 5 ? 2 : 1;
  for (int row = 0; row < rows; row++) {
    int n = std::min(5, (int)label.size() - 5 * row);
    int scale = rows == 1 && n <= 3 ? 5 : 3;
    for (int i = 0; i < n; i++) {
      char c = label[row * 5 + i];
      if (c >= 'a' && c <= 'z') c -= 32;
      auto pos = strchr("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-.+", c);
      int idx = pos ? int(39 - strlen(pos)) : 39;
      for (int y = 0; y < 5 * scale; y++)
        for (int x = 0; x < 3 * scale; x++)
          if ((glyphs[idx][y / scale] - '0') & (4 >> (x / scale)))
            pixel((72 - (n * 4 - 1) * scale) / 2 + i * 4 * scale + x,
                  (72 - 5 * scale) / 2 + y + (rows == 1 ? 0 : row * 22 - 11), 0xffffff);
    }
  }
  if (!save(key)) ESP_LOGE("deck.render", "Could not render key %d", key + 1);
}
}  // namespace esphome::deck_bridge
