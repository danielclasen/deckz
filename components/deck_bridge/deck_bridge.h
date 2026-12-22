#pragma once
#include "esphome/core/component.h"
#include "diagnostics.h"
#include <string>

namespace esphome::deck_bridge {
class DeckBridge : public Component {
 public:
  void setup() override;
  void loop() override;
  // True means stored (including unchanged values). Validation of remote
  // endpoints and application of the settings happen on the network worker.
  bool set_key(unsigned key, const std::string& value);
  bool set_companion_host(const std::string& host);
  bool set_mqtt_host(const std::string& host);
  bool set_bitmap_format(const std::string& format);
  void set_cache_preview(bool enabled);
  void set_keep_online(bool enabled);
  bool set_notice_url(const std::string& url);
  // True means queued. The session, lock and physical keys still gate delivery.
  bool tap(unsigned k);
  bool navigate(bool forward);
  bool satellite() const;
  bool broker() const;
  bool online() const;
  const Diagnostics& diagnostics() const;
  int brightness() const;
  unsigned level_errors() const;
  unsigned drops() const;
  std::string image_format() const;
  std::string session() const;
  unsigned count() const;
  unsigned images() const;
  // Request an asynchronous USB reset. Pending requests coalesce. Check
  // the attachment count and connection status for completion.
  void reconnect();
};
}  // namespace esphome::deck_bridge
