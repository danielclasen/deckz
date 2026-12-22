#pragma once
#include "deck_bridge.h"
#include "render.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <mutex>

namespace esphome::deck_bridge {
class Pipeline {
 public:
  bool start();
  bool schedule(int key, std::string_view data, std::string_view id, bool paint);
  bool evict(std::string_view line);
  void cancel(bool reset);
  bool unhealthy() { return failed_.exchange(false); }

 private:
  Canvas canvas_;
  deckwire::Frames* frames_ = nullptr;
  std::mutex guard_;
  TaskHandle_t task_ = nullptr;
  std::atomic<bool> failed_{false};
  void render();
};
}  // namespace esphome::deck_bridge
