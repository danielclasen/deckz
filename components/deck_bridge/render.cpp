#include "render.h"
#include "pinpad.h"
#include "deck_bridge.h"
#include "esp_jpeg_enc.h"
#include "esp_heap_caps.h"
#include "mbedtls/base64.h"
#include "esp_log.h"
#include <algorithm>
namespace esphome::deck_bridge {
using namespace deckwire;
bool Canvas::init() {
  rgb = (uint8_t*)heap_caps_aligned_alloc(16, RAW, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  jpg = (uint8_t*)heap_caps_aligned_alloc(16, 16384, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return rgb && jpg;
}
bool Canvas::save(int key) {
  rotate(rgb);
  jpeg_enc_config_t cfg = DEFAULT_JPEG_ENC_CONFIG();
  cfg.width = 72;
  cfg.height = 72;
  cfg.src_type = JPEG_PIXEL_FORMAT_RGB888;
  cfg.subsampling = JPEG_SUBSAMPLE_420;
  cfg.quality = 87;
  jpeg_enc_handle_t enc = nullptr;
  if (jpeg_enc_open(&cfg, &enc) != JPEG_ERR_OK) return false;
  int n = 0;
  auto err = jpeg_enc_process(enc, rgb, RAW, jpg, 16384, &n);
  jpeg_enc_close(enc);
  return err == JPEG_ERR_OK && n > 0 && store_image(key, jpg, n);
}
bool Canvas::bitmap(int key, std::string_view encoded) {
  if (encoded.empty())
    memset(rgb, 0, RAW);
  else {
    size_t n = 0;
    if (mbedtls_base64_decode(rgb, RAW, &n, (const uint8_t*)encoded.data(), encoded.size()) || n != RAW)
      return false;
  }
  return save(key);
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
