#pragma once
#include "satellite.h"
#include <string>
namespace esphome::deck_bridge {
class Canvas {
 public:
  bool init();
  bool bitmap(int key, std::string_view encoded);
  void pin_key(int key, const deckwire::PinPad& pad);
  void tile(int key, const std::string& config, bool down);

 private:
  uint8_t *rgb = nullptr, *jpg = nullptr;
  bool save(int key);
};
}  // namespace esphome::deck_bridge
