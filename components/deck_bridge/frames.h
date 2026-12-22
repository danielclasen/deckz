#pragma once
#include "image.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace deckwire {

// A slot holds both a wire image and the rotated JPEG. This allows exact
// local comparisons and makes the actual cache cost independent of artwork.
// Keep two complete 15-key pages plus some changing gauges after the
// server has charged the full slot cost. The tested boards have 8 MiB.
constexpr unsigned SLOT_COUNT = 88;
// Companion assumes 4 bytes/pixel until it receives BITMAP-COST. Leave
// room for 15 queued images, a render in progress and an incoming replacement.
constexpr unsigned CACHE_BUDGET = (SLOT_COUNT - KEY_COUNT - 2) * 72 * 72 * 4;

struct Frame {
  char data[MAX_BITMAP];
  uint8_t jpeg[MAX_JPEG];
  uint32_t used;
  uint16_t size, jpeg_size, pending;
  char id[33];
  bool valid, running;
};
static_assert(CACHE_BUDGET >= 30 * sizeof(Frame), "Two complete pages must fit");
static_assert(SLOT_COUNT * sizeof(Frame) < 4 * 1024 * 1024, "Reserve PSRAM for USB, codecs and transport");

// A page clear is frequently followed by a burst of replacements. Keep
// only omissions black. A lone clear must also complete on an idle socket.
struct PageClear {
  static constexpr uint32_t WINDOW_MS = 50;
  uint16_t waiting = 0;
  uint32_t started = 0;
  void begin(uint32_t now) {
    waiting = (1u << KEY_COUNT) - 1;
    started = now;
  }
  void replace(unsigned key) {
    if (key < KEY_COUNT) waiting &= ~(1u << key);
  }
  uint16_t due(uint32_t now) {
    if (!waiting || now - started < WINDOW_MS) return 0;
    uint16_t mask = waiting;
    waiting = 0;
    return mask;
  }
};

// Single owner for metadata. Render workers only read data and write jpeg
// while a job is pinned. Invalidation never recycles an in-flight buffer.
class Frames {
 public:
  static constexpr int MISS = -1;
  static constexpr int FULL = -2;
  explicit Frames(Frame* storage) : frames_(storage) { reset(); }
  Frame& operator[](int i) { return frames_[i]; }
  unsigned hits = 0, reused = 0, replaced = 0, evictions = 0;
  static bool valid_id(std::string_view id) {
    if (id.empty() || id.size() > 32) return false;
    return std::all_of(id.begin(), id.end(), [](char c) {
      return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
  }
  void cancel() {
    for (unsigned i = 0; i < SLOT_COUNT; ++i) frames_[i].pending = 0;
  }
  void reset() {
    cancel();
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
      frames_[i].valid = false;
      frames_[i].id[0] = 0;
    }
  }
  void evict(std::string_view id) {
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
      auto& f = frames_[i];
      if (f.valid && f.id[0] && (id.empty() || id == f.id)) {
        f.id[0] = 0;
        ++evictions;
      }
    }
  }
  bool evict_list(bool all, std::string_view list) {
    if (all) {
      evict({});
      return true;
    }
    for (;;) {
      auto comma = list.find(',');
      auto id = list.substr(0, comma);
      if (!valid_id(id)) return false;
      evict(id);
      if (comma == list.npos) return true;
      list.remove_prefix(comma + 1);
    }
  }
  // An ID without data is a reference. A message without either clears a key.
  int schedule(unsigned key, std::string_view data, std::string_view id = {}, bool paint = true) {
    if (key >= KEY_COUNT || data.size() > MAX_BITMAP || (!id.empty() && !valid_id(id))) return MISS;
    int slot = -1, local = -1, spare = -1;
    const bool reference = !id.empty() && data.empty();
    for (unsigned i = 0; i < SLOT_COUNT; ++i) {
      const Frame& f = frames_[i];
      if (f.valid && !id.empty() && id == f.id) {
        if (!reference && (f.size != data.size() || memcmp(f.data, data.data(), data.size()))) return MISS;
        slot = i;
        break;
      }
      if (!reference && f.valid && (id.empty() || !f.id[0]) && f.size == data.size() &&
          (data.empty() || !memcmp(f.data, data.data(), data.size()))) local = i;
      if (!f.running && !f.pending && !f.id[0] &&
          (spare < 0 || !f.valid || (frames_[spare].valid && f.used < frames_[spare].used))) spare = i;
    }
    if (reference) {
      if (slot < 0) return MISS;
      ++hits;
    } else if (slot < 0 && local >= 0) {
      slot = local;
      if (!data.empty()) ++reused;
    } else if (slot < 0) {
      if (spare < 0) return FULL;
      slot = spare;
      Frame& f = frames_[slot];
      f.valid = true;
      if (!data.empty()) memcpy(f.data, data.data(), data.size());
      f.size = data.size();
      f.jpeg_size = 0;
    }
    auto& frame = frames_[slot];
    if (!id.empty()) {
      memcpy(frame.id, id.data(), id.size());
      frame.id[id.size()] = 0;
    }
    frame.used = ++tick_;
    if (paint) {
      const auto bit = 1u << key;
      for (unsigned i = 0; i < SLOT_COUNT; ++i) {
        auto& f = frames_[i];
        if (f.pending & bit) {
          f.pending &= ~bit;
          ++replaced;
        }
      }
      frame.pending |= bit;
    }
    return slot;
  }
  // Drop outstanding assignments, then fan a single black JPEG out to
  // all keys. A later assignment can still replace any individual key.
  bool clear_grid() {
    cancel();
    int slot = schedule(0, {});
    if (slot < 0) return false;
    frames_[slot].pending = (1u << KEY_COUNT) - 1;
    return true;
  }
  int next() {
    for (unsigned n = 0; n < SLOT_COUNT; ++n) {
      auto i = (cursor_ + n) % SLOT_COUNT;
      Frame& f = frames_[i];
      if (f.valid && f.pending && !f.running) {
        cursor_ = (i + 1) % SLOT_COUNT;
        f.running = true;
        return i;
      }
    }
    return MISS;
  }
  // A queued key can be superseded, cleared, or locked during encoding.
  uint16_t finish(unsigned i, size_t size) {
    auto& f = frames_[i];
    f.running = false;
    if (!f.valid) return 0;
    uint16_t mask = f.pending;
    f.pending = 0;
    if (!size || size > MAX_JPEG) {
      f.valid = false;
      f.id[0] = 0;
      return 0;
    }
    f.jpeg_size = size;
    return mask;
  }

 private:
  Frame* frames_;  // zero-initialized by caller
  unsigned cursor_ = 0;
  uint32_t tick_ = 0;
};
}  // namespace deckwire
