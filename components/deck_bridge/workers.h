#pragma once
#include "diagnostics.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <array>

namespace esphome::deck_bridge {
// Hold every worker at its first notification until setup succeeds. On
// failure the tasks have acquired no locks and cannot touch shared state.
class Startup {
 public:
  Startup() = default;
  Startup(const Startup&) = delete;
  Startup& operator=(const Startup&) = delete;

  template <void (*Run)(void*)>
  TaskHandle_t create_task(const char* name, unsigned stack, int priority, void* context = nullptr) {
    if (count_ == pending_.size()) return nullptr;
    auto wait = [](void* arg) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      Run(arg);
    };
    auto& task = pending_[count_];
    if (xTaskCreate(wait, name, stack, context, priority, &task) != pdPASS) return nullptr;
    ++count_;
    return task;
  }
  void launch() {
    for (unsigned i = 0; i < count_; ++i) xTaskNotifyGive(pending_[i]);
    count_ = 0;
  }
  ~Startup() {
    while (count_) vTaskDelete(pending_[--count_]);
  }

 private:
  std::array<TaskHandle_t, 5> pending_{};
  unsigned count_ = 0;
};

extern Diagnostics stats;
bool prepare_usb(Startup& startup);
void request_reset();
bool store_image(unsigned key, const uint8_t* data, size_t n);
void set_blackout(bool enabled, const uint8_t* image, size_t size);
struct Snapshot {
  unsigned epoch;
  uint32_t queued;
  uint16_t mask;
};
unsigned current_input_epoch();
void wake_network();
bool network_available();
bool read_event(Snapshot& snapshot);
extern std::atomic<bool> connected;
extern std::atomic<unsigned> attachments, rendered;
extern std::atomic<int> applied_level;
extern std::atomic<unsigned> brightness_errors, snapshot_drops;
void set_brightness(int percent);
}  // namespace esphome::deck_bridge
