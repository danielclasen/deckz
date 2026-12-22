// Exercise the real network loop, render queue and settings decoder. Only
// RTOS scheduling, device drivers and external connections are simulated.
#include "platform.h"
#include "render.h"
#include "pipeline.h"
#include "deck_bridge.h"
#include "satellite.h"
#include "esp_websocket_client.h"

using esphome::deck_bridge::DeckBridge;
using host::run;

void check_startup();
void check_usb();
void plug_in();
void check_transport();
void check_broker();
void check_local_actions(int presses, int webhooks);
void physical(uint16_t mask);
unsigned cached_pixel(unsigned key);
int desired_brightness();
bool is_black();

static void check_preferences() {
  deckwire::Preferences p;
  p.brightness = 90;
  p.configure_device(deckwire::base64(R"({"lockDim":true,"lockLevel":19,"idleWakeOnly":false,"statsSeconds":45})"));
  assert(p.level(true) == 19 && p.level(false) == 90 && !p.idle.wake_only && p.interval == 45);
  for (auto value : {"!", "W10=", "eA=="}) p.configure_device(value);
  p.configure_device(std::string(2049, 'A'));
  assert(p.level(true) == 19 && p.interval == 45);
  p.configure_limit(deckwire::base64("17"));
  assert(p.level(true) == 17 && p.level(false) == 17);
  p.configure_limit("");
  assert(p.level(true) == 19 && p.level(false) == 90);
  p.configure_device(deckwire::base64(R"({"lockDim":"1","idleSleepAfter":86401,"idleFadeMs":-2})"));
  assert(!p.dim && p.idle.sleep_after == 300 && p.idle.fade_ms == 500);
}

static void check_image_allocations() {
  using namespace esphome::deck_bridge;
  host::fail = "jpeg";
  {
    Canvas canvas;
    assert(!canvas.init());
  }
  host::fail = "encode";
  {
    Canvas canvas;
    assert(canvas.init() && !canvas.encode_bitmap({}));
  }
  host::fail = "deck_render";
  {
    Startup startup;
    Pipeline pipeline;
    assert(!pipeline.prepare(startup));
  }
  host::fail.clear();
  assert(!host::resources && host::tasks.empty());
}

static void receive(const std::string& line) {
  host::feed(line + "\n");
  run("deck_net");
}
static void register_surface() {
  receive("BEGIN ApiVersion=1.17.0");
  receive("CAPS BITMAP_FORMATS=rgb");
  assert(host::sent.find("ADD-DEVICE DEVICEID=deckz-000000 ") != std::string::npos);
  receive("ADD-DEVICE OK DEVICEID=deckz-000000");
  run("deck_render");
  host::sent.clear();
}
static void tap(uint16_t mask) {
  physical(mask);
  physical(0);
  run("deck_net");
}

static void check_routing(DeckBridge& bridge) {
  assert(bridge.set_key(0, "TEST|http://button.example.test/action"));
  assert(bridge.set_key(0, "TEST|http://button.example.test/action"));
  assert(!bridge.set_key(0, std::string("broken\0key", 10)) && !bridge.set_key(15, "out of range"));
  const std::string oversized(256, 'x');
  assert(!bridge.set_key(0, oversized) && !bridge.set_mqtt_host(oversized));
  assert(!bridge.set_companion_host(oversized) && !bridge.set_bitmap_format(oversized));
  assert(!bridge.set_notice_url(oversized));
  bridge.set_mqtt_host("broker.example.test");
  run("deck_net");
  check_broker();
  physical(1);
  run("deck_net");
  bridge.tap(0);
  run("deck_net");
  physical(0);
  run("deck_net");
  check_local_actions(1, 1);

  // Switching modes releases a held local key. Neither the old queued
  // webhook nor a virtual tap may escape into the new session.
  physical(1);
  run("deck_net");
  bridge.tap(0);
  bridge.set_companion_host("bad host");
  run("deck_net");
  physical(0);
  run("deck_net");
  tap(1);
  check_local_actions(2, 1);
  bridge.set_companion_host("ws://bridge.example.test");
  run("deck_net");
  tap(1);
  check_local_actions(2, 1);
  register_surface();
  assert(bridge.satellite() && bridge.session() == "1.17" && bridge.image_format() == "rgb");
  assert(!bridge.set_bitmap_format("jpeg"));
  run("deck_net");
  assert(bridge.satellite() && host::sent.empty());
  physical(1);
  run("deck_net");
  bridge.tap(0);
  run("deck_net");
  assert(host::sent == deckwire::press("deckz-000000", 0, true));
  physical(0);
  run("deck_net");
  assert(host::sent == deckwire::press("deckz-000000", 0, true) + deckwire::press("deckz-000000", 0, false));
  host::sent.clear();
  bridge.navigate(false);
  bridge.navigate(true);
  run("deck_net");
  assert(host::sent == "CHANGE-PAGE DEVICEID=deckz-000000 DIRECTION=0\n"
                       "CHANGE-PAGE DEVICEID=deckz-000000 DIRECTION=1\n");

  physical(1);
  run("deck_net");
  host::event(host::client, nullptr, WEBSOCKET_EVENT_DISCONNECTED, nullptr);
  run("deck_net");
  assert(!host::client && !bridge.satellite() && bridge.session() == "offline");
  physical(3);
  physical(1);
  run("deck_net");
  check_local_actions(2, 1);
  assert(!host::client);
  host::now += (int64_t{1} << 31) * 1000 + 5000000;
  run("deck_net");
  assert(host::client);
  register_surface();
  assert(bridge.diagnostics().reconnects == 1);
  physical(0);
  run("deck_net");
  assert(host::sent.empty());
  bridge.set_companion_host("");
  run("deck_net");
  tap(1);
  check_local_actions(3, 2);
}

static void check_paint(DeckBridge& bridge) {
  bridge.set_companion_host("ws://bridge.example.test");
  run("deck_net");
  register_surface();
  const std::string key = "KEY-STATE DEVICEID=deckz-000000 KEY=3 BITMAP=";
  const auto solid = [](char color) { return deckwire::base64(std::string(deckwire::RAW, color)); };
  // The encoder sees the lower-right red channel after the 180° rotation.
  std::string corners(deckwire::RAW, 0);
  corners.front() = 9;
  corners[deckwire::RAW - 3] = 42;
  receive(key + deckwire::base64(corners));
  run("deck_render");
  assert(cached_pixel(3) == 42);
  receive("KEYS-CLEAR DEVICEID=deckz-000000");
  host::now += 49000;
  run("deck_net");
  run("deck_render");
  assert(cached_pixel(3) == 42);
  receive("KEY-STATE DEVICEID=deckz-000000 KEY=4 BITMAP=" + solid(7));
  host::now += 1000;
  run("deck_net");
  run("deck_render");
  for (int i = 0; i < 15; ++i) assert(cached_pixel(i) == (i == 4 ? 7u : 0u));

  // Locking during JPEG work must cancel the old page, including its
  // in-flight encode. A remote tap must never enter a PIN digit.
  receive(key + solid(43));
  host::encoding = [] {
    host::encoding = nullptr;
    receive("LOCKED-STATE DEVICEID=deckz-000000 LOCKED=1 CHARACTER_COUNT=0");
  };
  run("deck_render");
  assert(bridge.diagnostics().lock && cached_pixel(3) != 43);
  host::sent.clear();
  bridge.tap(3);
  run("deck_net");
  assert(host::sent.empty());
  receive("LOCKED-STATE DEVICEID=deckz-000000 LOCKED=0 CHARACTER_COUNT=0");
  run("deck_render");
  for (int i = 0; i < 15; ++i) assert(cached_pixel(i) == 0);

  receive("BRIGHTNESS DEVICEID=deckz-000000 VALUE=80");
  receive("DEVICE-CONFIG DEVICEID=deckz-000000 CONFIG=" +
          deckwire::base64(R"({"idleDimAfter":1,"idleSleepAfter":2,"idleFadeMs":0})"));
  tap(1);
  host::sent.clear();
  host::now += 1000000;
  run("deck_net");
  assert(desired_brightness() == 15 && !is_black());
  tap(1);
  assert(host::sent.find("KEY-PRESS") != std::string::npos && desired_brightness() == 80);
  host::now += 2000000;
  run("deck_net");
  assert(is_black() && !desired_brightness());
  host::sent.clear();
  tap(1);
  assert(host::sent.empty() && !is_black() && desired_brightness() == 80);

  receive(key + std::string(deckwire::RAW * 4 / 3, '!'));
  run("deck_render");
  run("deck_net");
  assert(!bridge.satellite() && bridge.diagnostics().errors == 1);
}

int main(int argc, char** argv) try {
  assert(argc == 2);
  const std::string_view suite(argv[1]);
  DeckBridge bridge;
  if (suite == "routing" || suite == "display") {
    bridge.setup();
    assert(!bridge.failed);
    bridge.loop();
    plug_in();
    if (suite == "routing") check_routing(bridge);
    else check_paint(bridge);
    return 0;
  }
  assert(suite == "drivers");
  check_image_allocations();
  check_preferences();
  check_startup();
  check_transport();
  assert(!bridge.tap(0) && !bridge.navigate(true));
  bridge.setup();
  assert(!bridge.failed);
  assert(!bridge.tap(15));
  for (unsigned i = 0; i < 64; ++i) assert(bridge.tap(i % 15));
  assert(!bridge.navigate(false) && !bridge.tap(1) && bridge.drops() == 2);
  bridge.loop();
  check_usb();
} catch (const host::Idle&) {
  fputs("Unexpected blocking call outside the worker scheduler\n", stderr);
  return 1;
}
