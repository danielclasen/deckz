#pragma once
#include "satellite.h"

namespace deckwire {
// A transport read can end anywhere, including in the middle of a data URL.
// The caller supplies one MAX_LINE buffer in PSRAM for the whole session.
struct Lines {
  char* data = nullptr;
  size_t used = 0;
  template <class Receive>
  bool push(std::string_view input, Receive receive) {
    while (!input.empty()) {
      size_t end = input.find('\n');
      auto part = input.substr(0, end);
      if (part.size() > MAX_LINE - used) return false;
      memcpy(data + used, part.data(), part.size());
      used += part.size();
      if (end == input.npos) break;
      if (used && !receive(std::string_view(data, used))) return false;
      used = 0;
      input.remove_prefix(end + 1);
    }
    return true;
  }
};
}  // namespace deckwire
