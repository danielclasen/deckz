#include "idle.h"
#include "satellite.h"
#include <cassert>
#include <iostream>
#include <vector>

using namespace deckwire;
using Stage = IdleDisplay::Stage;

namespace {
struct Surface {
  Protocol link{"unit"};
  IdleDisplay display;
  IdleSettings cfg;
  std::vector<std::string> events;

  Surface() {
    link.registered = true;
    display.restart(0);
    assert(display.tick(0, 100, cfg) == 100);
  }
  void keys(uint64_t now, uint16_t mask) {
    auto changes = display.physical(mask, now, cfg.wake_only);
    for (unsigned i = 0; i < 15; ++i) {
      auto bit = 1u << i;
      if (!(changes & bit)) continue;
      auto message = link.input(i, mask & bit, true);
      if (!message.empty()) events.push_back(message);
    }
    display.tick(now, 100, cfg);
  }
};

void defaults() {
  Surface s;
  auto& d = s.display;
  assert(d.tick(119999, 100, s.cfg) == 100 && d.stage() == Stage::Active);
  assert(d.tick(120000, 100, s.cfg) == 100 && d.stage() == Stage::Dimmed);
  assert(d.tick(120250, 100, s.cfg) == 58);
  assert(d.tick(120500, 100, s.cfg) == 15);
  assert(d.tick(299999, 100, s.cfg) == 15);
  assert(d.tick(300000, 100, s.cfg) == 15 && d.stage() == Stage::Sleeping);
  assert(d.tick(300499, 100, s.cfg) > 0 && !d.black());
  assert(d.tick(300500, 100, s.cfg) == 0 && d.black());
  assert(d.tick(1ULL << 33, 70, s.cfg) == 0 && d.black());
}

void dim_press_runs_action() {
  Surface s;
  auto& d = s.display;
  d.tick(120000, 100, s.cfg);
  assert(d.tick(120500, 100, s.cfg) == 15);
  s.keys(121000, 1);
  assert(d.stage() == Stage::Active);
  assert(s.events.size() == 1 && s.events[0] == press("unit", 0, true));
  assert(d.tick(121500, 100, s.cfg) == 100);
  assert(d.tick(800000, 100, s.cfg) == 100);  // still held
  s.keys(810000, 0);
  assert(s.events.size() == 2 && s.events[1] == press("unit", 0, false));
  assert(d.tick(929999, 100, s.cfg) == 100 && d.stage() == Stage::Active);
  d.tick(930000, 100, s.cfg);
  assert(d.stage() == Stage::Dimmed);
}

void black_wake_is_local() {
  Surface s;
  s.cfg.fade_ms = 0;
  auto& d = s.display;
  assert(d.tick(300000, 100, s.cfg) == 0 && d.black());
  // A virtual tap still works, but it does not touch the physical idle clock.
  assert(s.link.input(6, true, false) == press("unit", 6, true));
  assert(s.link.input(6, false, false) == press("unit", 6, false));
  assert(d.tick(400000, 100, s.cfg) == 0 && d.black());
  s.keys(401000, 3);
  assert(!d.black() && d.stage() == Stage::Active);
  s.keys(401050, 7);
  s.keys(401100, 4);
  assert(d.tick(990000, 100, s.cfg) == 100);
  s.keys(990100, 0);
  assert(s.events.empty());
  s.keys(990110, 1);
  s.keys(990120, 0);
  assert(s.events.size() == 2 && s.events[0] == press("unit", 0, true));
  assert(s.events[1] == press("unit", 0, false));
  s.cfg.wake_only = false;
  assert(d.tick(1290120, 100, s.cfg) == 0);
  s.keys(1290130, 1);
  s.keys(1290140, 0);
  assert(s.events.size() == 4 && s.events[2] == press("unit", 0, true));
  assert(s.events[3] == press("unit", 0, false));
}

void pin_wake() {
  Surface s;
  s.cfg.fade_ms = 0;
  s.link.pad.locked = true;
  s.display.tick(300000, 25, s.cfg);
  s.keys(300010, 2);
  s.display.restart(300011);
  s.keys(300020, 0);
  assert(s.events.empty() && s.link.pad.locked);
  s.keys(300030, 2);
  s.keys(300040, 0);
  assert(s.events.size() == 1 && s.events[0] == "PINCODE-KEY DEVICEID=unit KEY=7\n");
}

void all_key_masks() {
  IdleSettings cfg;
  cfg.fade_ms = 0;
  for (uint16_t mask = 1; mask < (1u << 15); ++mask) {
    IdleDisplay d;
    d.restart(0);
    assert(d.tick(120000, 100, cfg) == 15);
    assert(d.physical(mask, 120001, true) == mask);
    for (unsigned k = 0; k < KEY_COUNT; ++k) assert(d.held(k) == bool(mask & (1u << k)));
    assert(d.physical(0, 120002, true) == mask);
    assert(d.tick(420002, 100, cfg) == 0);
    assert(d.physical(mask, 420003, true) == 0);
    assert(d.physical(0, 420004, true) == 0);
    // Both taps might arrive in one USB queue drain before the next tick.
    assert(d.physical(mask, 420005, true) == mask);
    assert(d.physical(0, 420006, true) == mask);
  }
}

void controls() {
  Surface s;
  auto& d = s.display;
  auto& cfg = s.cfg;
  cfg.fade_ms = 0;
  cfg.dim_after = cfg.sleep_after = 0;
  assert(d.tick(500000, 60, cfg) == 60 && d.stage() == Stage::Active);
  cfg.dim_after = 2;
  assert(d.tick(500001, 8, cfg) == 8);  // never brighten a lower base
  assert(d.tick(500002, 70, cfg) == 15);
  cfg.sleep_after = 3;
  cfg.sleep_level = 40;
  assert(d.tick(500003, 70, cfg) == 15 && d.stage() == Stage::Sleeping && !d.black());
  cfg.sleep_after = 1;  // skip a later dim stage
  assert(d.tick(500004, 70, cfg) == 40);
  s.keys(500005, 1);
  s.keys(500006, 0);
  assert(s.events.size() == 2);  // a visible sleep level also acts on first press
  cfg.dim_after = 0;
  cfg.sleep_level = 0;
  assert(d.tick(501005, 70, cfg) == 70);
  assert(d.tick(501006, 70, cfg) == 0 && d.black());
  cfg.sleep_after = 0;
  assert(d.tick(501007, 70, cfg) == 70 && !d.black());
}

void fading() {
  Surface s;
  auto& d = s.display;
  d.tick(120000, 100, s.cfg);
  assert(d.tick(120100, 100, s.cfg) == 83);
  s.keys(120100, 1);
  assert(d.tick(120100, 100, s.cfg) == 83);  // reverse without a jump
  assert(d.tick(120350, 100, s.cfg) > 83);
  assert(d.tick(120351, 12, s.cfg) == 12);
  s.keys(120360, 0);
  assert(d.tick(120861, 100, s.cfg) == 100);
  d.tick(420360, 100, s.cfg);
  assert(d.tick(420860, 100, s.cfg) == 0);
  assert(d.tick(420865, 45, s.cfg) == 0 && d.black());
  assert(!d.physical(1, 420870, true));
  assert(d.tick(420870, 45, s.cfg) == 0 && !d.black());
  assert(d.tick(421370, 45, s.cfg) == 45);
}
}  // namespace

int main() {
  defaults();
  dim_press_runs_action();
  black_wake_is_local();
  pin_wake();
  all_key_masks();
  controls();
  fading();
  std::cout << "PASS: display timing, fades and physical key routing\n";
}
