#pragma once
#include "image.h"
#include <atomic>
#include <string>

namespace esphome::deck_bridge {
struct Diagnostics {
  std::atomic<unsigned> bytes{}, decoded{}, reuse{}, replaced{}, hits{}, evictions{}, errors{}, misses{},
      reconnects{}, dropped{}, encode_us{}, encode_total_us{}, key_wait_us{}, render_stack{}, net_stack{},
      min_free_internal{}, min_free_external{};
  std::atomic<int> api_minor{-1};
  std::atomic<deckwire::Format> format{deckwire::Format::AUTO};
  std::atomic<bool> registered{}, preview{}, lock{};
  std::atomic<const char*> display{"No USB"};
  // Time from the most recent Satellite clear, excluding later periodic
  // updates outside the five second page redraw window.
  std::atomic<uint32_t> clear_at{}, page_render_us{}, page_usb_us{};
  void clear_session() {
    registered = preview = lock = false;
    api_minor = -1;
    clear_at = 0;
    format = deckwire::Format::AUTO;
  }
  void report_link(int minor, deckwire::Format chosen, bool cached) {
    api_minor = minor;
    format = chosen;
    preview = cached;
    registered = true;
  }
  std::string session() const {
    if (!registered) return "offline";
    const int minor = api_minor.load();
    return minor < 0 ? "legacy" : "1." + std::to_string(minor);
  }
  void record_delay(uint32_t now, uint32_t queued) {
    const uint32_t wait = now - queued;
    if (wait > key_wait_us) key_wait_us = wait;
  }
  void mark_page(uint32_t now, std::atomic<uint32_t>& measurement) {
    uint32_t start = clear_at.load();
    if (start && now - start < 5000000) measurement = now - start;
  }
};
}  // namespace esphome::deck_bridge
