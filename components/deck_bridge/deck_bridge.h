#pragma once
#include "esphome/core/component.h"
#include <atomic>
#include <string>
namespace esphome::deck_bridge {
void start_usb();
void request_reset();
bool store_image(unsigned key, const uint8_t* data, size_t n);
void set_blackout(bool enabled, const uint8_t* image, size_t size);
struct Snapshot {
  unsigned epoch;
  uint32_t queued;
  uint16_t mask;
};
extern std::atomic<unsigned> input_epoch;
void wake_network();
bool read_event(Snapshot& snapshot);
extern std::atomic<bool> connected;
extern std::atomic<unsigned> attachments, rendered;
extern std::atomic<int> applied_level;
extern std::atomic<unsigned> brightness_errors, snapshot_drops;
void set_brightness(int percent);
struct Diagnostics {
  std::atomic<unsigned> bytes{}, decoded{}, reuse{}, replaced{}, hits{}, evictions{}, errors{}, misses{},
      reconnects{}, dropped{}, encode_us{}, encode_total_us{}, key_wait_us{}, render_stack{}, net_stack{},
      free_internal{}, free_external{}, version{}, format{};
  std::atomic<bool> preview{}, lock{};
  std::atomic<const char*> display{"No USB"};
  // Time from the most recent Satellite clear, excluding later periodic
  // updates outside the five second page redraw window.
  std::atomic<uint32_t> clear_at{}, page_render_us{}, page_usb_us{};
  void mark_page(uint32_t now, std::atomic<uint32_t>& measurement) {
    uint32_t start = clear_at.load();
    if (start && now - start < 5000000) measurement = now - start;
  }
};
extern Diagnostics stats;
class DeckBridge : public Component {
 public:
  void setup() override;
  void loop() override;
  void configure(unsigned slot, const std::string& value);
  void tap(unsigned k);
  bool satellite() const;
  bool broker() const;
  bool online() const { return connected; }
  const Diagnostics& diagnostics() const { return stats; }
  int brightness() const { return applied_level; }
  unsigned level_errors() const { return brightness_errors; }
  unsigned drops() const { return snapshot_drops + stats.dropped; }
  std::string image_format() const;
  std::string session() const;
  void navigate(bool forward);
  unsigned count() const { return attachments; }
  unsigned images() const { return rendered; }
  void reconnect() { request_reset(); }
};
}  // namespace esphome::deck_bridge
