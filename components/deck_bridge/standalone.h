#pragma once
#include <string>

namespace esphome::deck_bridge {
struct KeySetting {
  std::string label, webhook;
};
KeySetting parse_key_setting(std::string text);
struct Label {
  int key;
  char text[11];
};
class Startup;
bool prepare_standalone(Startup& startup);
void discard_standalone();
void configure_mqtt(const std::string& hostname);
bool broker_online();
bool read_label(Label& label);
void standalone_key(int i, bool down, const std::string& webhook_url);
}  // namespace esphome::deck_bridge
