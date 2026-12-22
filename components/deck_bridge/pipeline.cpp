#include "pipeline.h"
#include "esp_log.h"

namespace esphome::deck_bridge {
using namespace deckwire;

bool Pipeline::start() {
  auto* pool = static_cast<Frame*>(heap_caps_calloc(SLOT_COUNT, sizeof(Frame),
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!pool || !canvas_.init()) return false;
  frames_ = new Frames(pool);
  return xTaskCreate([](void* self) { static_cast<Pipeline*>(self)->render(); }, "deck_render",
                     16384, this, 2, &task_) == pdPASS;
}

void Pipeline::cancel(bool reset) {
  std::lock_guard<std::mutex> g(guard_);
  if (reset) {
    frames_->reset();
    failed_ = false;
  }
  else frames_->cancel();
}

bool Pipeline::schedule(int key, std::string_view data, std::string_view id, bool paint) {
  std::lock_guard<std::mutex> g(guard_);
  if (key < 0) {
    // Drop all old assignments. Schedule one black JPEG across the grid.
    frames_->cancel();
    for (unsigned i = 0; i < KEY_COUNT; ++i)
      if (frames_->schedule(i, {}) < 0) return false;
  } else if (frames_->schedule(key, data, id, paint) < 0) {
    ++stats.misses;
    return false;
  }
  stats.hits = frames_->hits;
  stats.reuse = frames_->reused;
  stats.replaced = frames_->replaced;
  if (paint) xTaskNotifyGive(task_);
  return true;
}

bool Pipeline::evict(std::string_view line) {
  std::lock_guard<std::mutex> g(guard_);
  if (!frames_->evict_list(field(line, "ALL") == "1", field(line, "BITMAP_IDS"))) return false;
  stats.evictions = frames_->evictions;
  return true;
}

void Pipeline::render() {
  for (;;) {
    int index;
    {
      std::lock_guard<std::mutex> g(guard_);
      index = frames_->next();
    }
    if (index < 0) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }
    // Both decoding and JPEG encoding can be expensive. The pinned slot's
    // input remains immutable while the network worker services new edges.
    auto& frame = (*frames_)[index];
    size_t size = frame.jpeg_size;
    if (!size) {
      auto start = esp_timer_get_time();
      size = canvas_.encode_bitmap({frame.data, frame.size});
      if (size) {
        memcpy(frame.jpeg, canvas_.image(), size);
        ++stats.decoded;
        stats.encode_us = esp_timer_get_time() - start;
        stats.encode_total_us += stats.encode_us.load();
      }
    }
    {
      std::lock_guard<std::mutex> g(guard_);
      if (!size && frame.valid) {
        ++stats.errors;
        failed_ = true;
      }
      uint16_t keys = frames_->finish(index, size);
      for (unsigned k = 0; k < KEY_COUNT; ++k)
        if (keys & (1u << k)) store_image(k, frame.jpeg, size);
      if (keys) stats.mark_page(esp_timer_get_time(), stats.page_render_us);
    }
    stats.render_stack = uxTaskGetStackHighWaterMark(nullptr);
  }
}
}  // namespace esphome::deck_bridge
