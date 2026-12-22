#include "pipeline.h"
#include "esp_log.h"

namespace esphome::deck_bridge {
using namespace deckwire;

bool Pipeline::prepare(Startup& startup) {
  pool_.reset(static_cast<Frame*>(heap_caps_calloc(SLOT_COUNT, sizeof(Frame),
                                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
  if (!pool_ || !canvas_.init()) return false;
  frames_.emplace(pool_.get());
  task_ = startup.create_task<run>("deck_render", 16384, 2, this);
  return task_ != nullptr;
}

void Pipeline::cancel_pending() {
  std::lock_guard<std::mutex> g(guard_);
  frames_->cancel();
}

void Pipeline::reset_session() {
  std::lock_guard<std::mutex> g(guard_);
  frames_->reset();
  failed_ = false;
}

bool Pipeline::clear_grid() {
  std::lock_guard<std::mutex> g(guard_);
  if (!frames_->clear_grid()) return false;
  xTaskNotifyGive(task_);
  return true;
}

bool Pipeline::schedule(unsigned key, std::string_view data, std::string_view id, bool paint) {
  std::lock_guard<std::mutex> g(guard_);
  if (frames_->schedule(key, data, id, paint) < 0) {
    ++stats.misses;
    return false;
  }
  stats.hits = frames_->hits;
  stats.reuse = frames_->reused;
  stats.replaced = frames_->replaced;
  if (paint) xTaskNotifyGive(task_);
  return true;
}

bool Pipeline::evict(bool all, std::string_view ids) {
  std::lock_guard<std::mutex> g(guard_);
  if (!frames_->evict_list(all, ids)) return false;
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
      auto started = esp_timer_get_time();
      size = canvas_.encode_bitmap({frame.data, frame.size});
      if (size) {
        memcpy(frame.jpeg, canvas_.image(), size);
        ++stats.decoded;
        stats.encode_us = esp_timer_get_time() - started;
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
