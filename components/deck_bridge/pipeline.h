#pragma once
#include "workers.h"
#include "frames.h"
#include "render.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <memory>
#include <mutex>
#include <optional>

namespace esphome::deck_bridge {
class Pipeline {
 public:
  bool prepare(Startup& startup);
  bool schedule(unsigned key, std::string_view data, std::string_view id, bool paint);
  bool clear_grid();
  bool evict(bool all, std::string_view ids);
  void cancel_pending();
  void reset_session();
  bool take_decode_failure() { return failed_.exchange(false); }

 private:
  Canvas canvas_;
  std::unique_ptr<deckwire::Frame[], decltype(&heap_caps_free)> pool_{nullptr, heap_caps_free};
  std::optional<deckwire::Frames> frames_;
  std::mutex guard_;
  TaskHandle_t task_ = nullptr;
  std::atomic<bool> failed_{false};
  static void run(void* context) { static_cast<Pipeline*>(context)->render(); }
  void render();
};
}  // namespace esphome::deck_bridge
