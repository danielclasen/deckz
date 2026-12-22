#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>

namespace deckwire {
struct IdleSettings {
  unsigned dim_after = 120, sleep_after = 300, fade_ms = 500;
  int dim_level = 15, sleep_level = 0;
  bool wake_only = true;
};

// Owned by the network task. Only physical USB snapshots count as activity.
// Use the monotonic 64-bit timer so a Deck left idle for weeks stays asleep.
class IdleDisplay {
 public:
  enum class Stage { Active, Dimmed, Sleeping };

  void restart(uint64_t now) {
    last_ = now;
    stage_ = Stage::Active;
    level_ = target_ = -1;
    black_ = false;
    // Keep tracking any held keys across a Satellite reconnect. In particular,
    // a swallowed wake press must never leak a release into another session.
  }

  uint16_t physical(uint16_t mask, uint64_t now, bool wake_only) {
    const uint16_t changed = mask ^ held_;
    if (!changed) return 0;
    last_ = now;
    if (!held_ && black_ && wake_only) waking_ = true;
    held_ = mask;
    black_ = false;
    if (!waking_) return changed;
    // Treat a chord as a single gesture, including overlapping releases.
    if (!held_) waking_ = false;
    return 0;
  }

  int tick(uint64_t now, int base, const IdleSettings& cfg) {
    const uint64_t seconds = held_ ? 0 : (now - last_) / 1000;
    const bool sleep = cfg.sleep_after && seconds >= cfg.sleep_after;
    const bool dim = cfg.dim_after && seconds >= cfg.dim_after &&
                     (!sleep || cfg.dim_after < cfg.sleep_after);
    const auto next = sleep ? Stage::Sleeping : dim ? Stage::Dimmed : Stage::Active;
    int goal = base;
    if (dim) goal = std::min(goal, cfg.dim_level);
    if (sleep) goal = std::min(goal, cfg.sleep_level);

    if (goal != target_ || next != stage_) {
      // Normal brightness commands and tighter limits still take effect
      // immediately. Reverse an interrupted idle fade from its current level.
      duration_ = level_ < 0 || (stage_ == Stage::Active && next == stage_) ? 0 : cfg.fade_ms;
      start_ = now;
      from_ = level_;
      target_ = goal;
      stage_ = next;
    }
    const auto elapsed = now - start_;
    if (!cfg.fade_ms || elapsed >= duration_) {
      duration_ = 0;
      level_ = target_;
    } else {
      level_ = from_ + (target_ - from_) * static_cast<int>(elapsed) / static_cast<int>(duration_);
      level_ = std::min(level_, base);
    }
    black_ = sleep && !cfg.sleep_level && !level_;
    return level_;
  }

  bool held(unsigned key) const {
    return key < std::numeric_limits<decltype(held_)>::digits && (held_ & (1u << key));
  }
  Stage stage() const { return stage_; }
  bool black() const { return black_; }

 private:
  uint64_t last_ = 0, start_ = 0;
  unsigned duration_ = 0;
  uint16_t held_ = 0;
  int level_ = -1, target_ = -1, from_ = -1;
  Stage stage_ = Stage::Active;
  bool waking_ = false, black_ = false;
};
}  // namespace deckwire
