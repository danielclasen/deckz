// A synchronous, hardware-free peer for the upstream interoperability test.
#include "satellite.h"
#include <iostream>
#include <vector>

using namespace deckwire;
int main() {
  Protocol peer("fixture");
  peer.preview = true;
  std::vector<Frame> pool(SLOT_COUNT);
  Frames cache(pool.data());
  std::string line;
  while (std::getline(std::cin, line)) {
    bool ok = peer.line(
        line, [](const auto& reply) { std::cout << reply; return true; },
        [&](int key, std::string_view data, std::string_view id, bool paint) {
          int slot = cache.schedule(key, data, id, paint);
          if (slot < 0 || !paint) return slot >= 0;
          // The codec test owns pixel equivalence. Here, require that a
          // reference finds the JPEG produced for the original full bitmap.
          if (data.empty() && !id.empty() && !pool[slot].jpeg_size) return false;
          return cache.next() == slot && cache.finish(slot, 200) == (1 << key);
        },
        [&](const Control& command) {
          using Kind = Control::Kind;
          if (command.kind == Kind::Clear) {
            if (!cache.clear_grid()) return false;
            int slot = cache.next();
            return slot >= 0 && cache.finish(slot, 200) == 0x7fff;
          }
          if (command.kind != Kind::Evict && command.kind != Kind::EvictAll) return false;
          return cache.evict_list(command.kind == Kind::EvictAll, command.data);
        });
    if (!ok) return 1;
    std::cout << ". " << cache.hits << ' ' << cache.evictions << std::endl;
  }
  return !peer.registered || !peer.cached || !cache.hits || !cache.evictions;
}
