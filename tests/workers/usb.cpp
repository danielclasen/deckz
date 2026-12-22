#include "platform.h"
#include "deck_bridge.h"
#include "workers.h"
#include "deck.h"
#include <algorithm>

// Minimal ESP-IDF surface for initialisation, power cycling and HID I/O.
#define CONFIG_USB_HOST_HW_BUFFER_BIAS_IN 1
constexpr int USB_TRANSFER_STATUS_COMPLETED = 0, ESP_INTR_FLAG_LEVEL1 = 1;
constexpr int USB_HOST_CLIENT_EVENT_NEW_DEV = 1, USB_HOST_CLIENT_EVENT_DEV_GONE = 2;
using usb_host_client_handle_t = void*;
using usb_device_handle_t = void*;
struct usb_host_config_t { int intr_flags; bool root_port_unpowered; };
struct usb_device_desc_t { int idVendor, idProduct; };
struct usb_config_desc_t {
  uint8_t length = 9, type = 2;
  uint16_t wTotalLength = 32;
  uint8_t data[28] = {1, 1, 0, 0x80, 50, 9, 4, 0, 0, 2, 3, 0, 0, 0,
                      7, 5, 0x81, 3, 0, 2, 1, 7, 5, 2, 3, 0, 4, 1};
};
struct usb_host_client_event_msg_t {
  int event;
  struct { uint8_t address; } new_dev;
  struct { void* dev_hdl; } dev_gone;
};
struct usb_host_client_config_t {
  int max_num_event_msg;
  struct { void (*client_event_callback)(const usb_host_client_event_msg_t*, void*); } async;
};
struct usb_transfer_t {
  uint8_t data_buffer[REPORT];
  int num_bytes, actual_num_bytes, bEndpointAddress, status;
  void* device_handle;
  void (*callback)(usb_transfer_t*);
};
static std::vector<bool> power;
static int usb_host_lib_set_root_port_power(bool on) {
  power.push_back(on);
  return host::fail == (on ? "on" : "off") ? -1 : ESP_OK;
}
struct Restart {};
[[noreturn]] static void esp_restart() { throw Restart{}; }
static int usb_host_transfer_submit_control(void*, usb_transfer_t*) {
  return host::fail == "control" ? -1 : ESP_OK;
}
static int usb_host_transfer_submit(usb_transfer_t*) { return host::fail == "submit" ? -1 : ESP_OK; }
static usb_device_desc_t device{0x0fd9, 0x00a5};
static usb_config_desc_t descriptor;
static usb_host_client_config_t callbacks;
static std::deque<usb_host_client_event_msg_t> usb_events;
static int usb_host_install(usb_host_config_t* cfg) {
  assert(cfg->root_port_unpowered);
  if (host::fail == "install") return -1;
  ++host::resources;
  return ESP_OK;
}
static int usb_host_uninstall() { --host::resources; return ESP_OK; }
static int usb_host_client_register(const usb_host_client_config_t* cfg, void** out) {
  if (host::fail == "register") return -1;
  callbacks = *cfg;
  ++host::resources;
  *out = &callbacks;
  return ESP_OK;
}
static int usb_host_client_deregister(void*) { --host::resources; return ESP_OK; }
static int usb_host_transfer_alloc(size_t size, int, usb_transfer_t** out) {
  if (host::fail == "transfer" + std::to_string(size)) return -1;
  ++host::resources;
  *out = new usb_transfer_t{};
  return ESP_OK;
}
static void usb_host_transfer_free(usb_transfer_t* t) {
  if (t) --host::resources;
  delete t;
}
static void usb_host_client_handle_events(void*, int) {
  if (usb_events.empty()) throw host::Idle{};
  callbacks.async.client_event_callback(&usb_events.front(), nullptr);
  usb_events.pop_front();
}
static void usb_host_lib_handle_events(unsigned timeout, uint32_t*) {
  if (timeout) throw host::Idle{};
}
static int usb_host_device_open(void*, int, void** handle) {
  if (host::fail == "open") return -1;
  *handle = &device;
  return ESP_OK;
}
static int usb_host_get_device_descriptor(void*, const usb_device_desc_t** d) {
  if (host::fail == "device") return -1;
  *d = &device;
  return ESP_OK;
}
static int usb_host_get_active_config_descriptor(void*, const usb_config_desc_t** cfg) {
  if (host::fail == "configuration") return -1;
  *cfg = &descriptor;
  return ESP_OK;
}
static int usb_host_interface_claim(void*, void*, int, int) {
  assert(descriptor.data[25] == 64 && descriptor.data[26] == 0);
  return host::fail == "claim" ? -1 : ESP_OK;
}
static int usb_host_interface_release(void*, void*, int) { return host::fail == "release" ? -1 : ESP_OK; }
static int usb_host_device_close(void*, void*) { return host::fail == "close" ? -1 : ESP_OK; }
static void usb_host_endpoint_halt(void*, int) {}
static void usb_host_endpoint_flush(void*, int) {}

#include "../../components/deck_bridge/deck_usb.cpp"
using namespace esphome::deck_bridge;

void check_startup() {
  for (auto fault : {"mac", "queue", "heap", "jpeg", "pool", "deck_render", "deck_net",
                     "queue6", "queue24", "deck_http", "queue32", "mutex", "deck_usb", "deck_host",
                     "install", "transfer512", "transfer1024", "transfer40", "register", "on"}) {
    host::fail = fault;
    DeckBridge bridge;
    bridge.setup();
    assert(bridge.failed && host::tasks.empty() && host::resources == 0);
    assert(!events && !lock && !cache && !frame && !client && !rx && !tx && !control);
  }
  for (auto fault : {"off", "on", ""}) {
    host::fail = fault;
    power.clear();
    host::log.clear();
    reset_port();
    assert(!power.front() && std::all_of(power.begin() + 1, power.end(), [](bool on) { return on; }));
    assert(power.size() == (host::fail == "on" ? 4u : 2u));
    bool success = std::count(host::log.begin(), host::log.end(), "USB root port reset");
    assert(success == host::fail.empty());
  }
}

void physical(uint16_t mask) {
  rx->data_buffer[0] = 1;
  rx->data_buffer[2] = KEYS;
  for (int i = 0; i < KEYS; ++i) rx->data_buffer[i + 4] = (mask >> i) & 1;
  rx->actual_num_bytes = 4 + KEYS;
  rx->callback(rx);
}

void plug_in() {
  descriptor = {};
  usb_events.push_back({USB_HOST_CLIENT_EVENT_NEW_DEV, {1}, {}});
  host::run("deck_usb");
}

void check_usb() {
  device.idProduct = 1;
  plug_in();
  assert(!connected && !dev && descriptor.data[26] == 4);
  assert(host::log.back() == "Unsupported USB device");
  device.idProduct = 0x00a5;
  for (auto fault : {"open", "device", "configuration", "claim"}) {
    host::fail = fault;
    host::log.clear();
    plug_in();
    assert(!connected && !dev);
    assert(host::log.back() == "USB %s failed: %s");
  }
  host::fail.clear();
  plug_in();
  assert(connected && attachments == 1 && rx->num_bytes == 512 && tx->num_bytes == REPORT);
  host::fail = "control";
  set_brightness(38);
  service();
  assert(!adjusting && brightness_errors == 1);
  host::fail.clear();
  service();
  assert(!adjusting);
  host::now += 2000000;
  service();
  assert(adjusting && control->data_buffer[10] == 38);
  brightness_done(control);
  assert(applied_level == 38);
  for (int i = 0; i < 16; ++i) {
    physical(1);
    physical(0);
  }
  physical(1);  // One snapshot beyond the 32-entry queue.
  Snapshot snapshot;
  assert(snapshot_drops == 1 && read_event(snapshot) && snapshot.mask == 1 && !read_event(snapshot));
  physical(0);
  assert(read_event(snapshot) && snapshot.mask == 0);
  uint8_t black = 0, icon = 1;
  for (int k = 0; k < KEYS; ++k) assert(store_image(k, &icon, 1));
  set_blackout(true, &black, 1);
  icon = 2;
  assert(store_image(5, &icon, 1));
  // A busy renderer must not stall USB or lose a pending update.
  xSemaphoreTake(lock, portMAX_DELAY);
  const auto pending_keys = dirty;
  service();
  assert(!sending && dirty == pending_keys && pending_keys);
  xSemaphoreGive(lock);
  for (bool sleeping : {true, false}) {
    if (!sleeping) set_blackout(false, nullptr, 0);
    for (int k = 0; k < KEYS; ++k) {
      service();
      assert(sending && tx->data_buffer[8] == (sleeping ? 0 : target == 5 ? 2 : 1));
      tx->actual_num_bytes = REPORT;
      sent(tx);
    }
    assert(!dirty && !sending);
  }
  physical(1);
  usb_events.push_back({USB_HOST_CLIENT_EVENT_DEV_GONE, {}, {dev}});
  host::run("deck_usb");
  assert(!connected && !dev && read_event(snapshot) && snapshot.mask == 1);
  assert(read_event(snapshot) && !snapshot.mask);
  plug_in();
  assert(connected && attachments == 2 && sending && tx->data_buffer[2] == 0);
  for (int k = 0; k < KEYS; ++k) {
    assert(sending && tx->data_buffer[2] == k && tx->data_buffer[8] == (k == 5 ? 2 : 1));
    tx->callback(tx);
    service();
  }
  assert(!sending && !dirty);

  physical(0);
  if (adjusting) control->callback(control);
  for (auto fault : {"release", "close"}) {
    host::fail = fault;
    host::log.clear();
    try {
      detach();
      assert(false && "failed USB teardown must restart the bridge");
    } catch (const Restart&) {
      assert(!connected && host::log.back() == "USB teardown failed, restarting");
    }
  }
  host::fail.clear();
  detach();
  assert(!dev);
}
unsigned cached_pixel(unsigned key) { return cache[key * MAX_JPG]; }
bool is_black() { return blackout; }
int desired_brightness() { return desired_level; }
