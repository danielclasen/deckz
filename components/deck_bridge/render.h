#pragma once
#include "satellite.h"
#include "esp_jpeg_enc.h"
#include <string>
namespace esphome::deck_bridge {
class Canvas {
 public:
  bool init();
  bool bitmap(int key, std::string_view encoded);
  size_t encode_bitmap(std::string_view encoded);
  const uint8_t* image() const { return jpg; }
  void offline();
  void pin_key(int key, const deckwire::PinPad& pad);
  void tile(int key, const std::string& config, bool down);

 private:
  uint8_t *rgb = nullptr, *jpg = nullptr, *packed = nullptr;
  jpeg_enc_handle_t encoder = nullptr;
  size_t encode();
  bool save(int key);
};
}  // namespace esphome::deck_bridge
