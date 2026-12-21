#pragma once
#include "esphome/core/component.h"
#include <atomic>
#include <string>
namespace esphome::deck_bridge {
void start_usb();
void request_reset();
bool store_image(unsigned key, const uint8_t* data, size_t n);
bool read_event(uint16_t& mask);
extern std::atomic<bool> connected;
extern std::atomic<unsigned> attachments, rendered;
class DeckBridge : public Component {
 public:
  void setup() override;
  void loop() override;
  void configure(unsigned slot, const std::string& value);
  void tap(unsigned k);
  bool satellite() const;
  bool broker() const;
  bool online() const { return connected; }
  unsigned count() const { return attachments; }
  unsigned images() const { return rendered; }
  void reconnect() { request_reset(); }
  bool pressed(int k) const { return (mask_ >> k) & 1; }
  uint16_t mask_{};
};
}  // namespace esphome::deck_bridge
