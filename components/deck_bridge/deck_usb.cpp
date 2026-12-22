#include "deck_bridge.h"
#include "deck.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "usb/usb_host.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

#ifndef CONFIG_USB_HOST_HW_BUFFER_BIAS_IN
#error USB input buffer bias required
#endif
namespace esphome::deck_bridge {
std::atomic<bool> connected{}, reset_needed{};
std::atomic<unsigned> attachments{}, rendered{};
static const char* TAG = "deck.usb";
static usb_host_client_handle_t client;
static usb_transfer_t* control;
static std::atomic<int> desired_level{-1};
std::atomic<int> applied_level{-1};
std::atomic<unsigned> brightness_errors{}, snapshot_drops{};
static int submitted_level;
static bool adjusting;
static TickType_t retry_level;

void set_brightness(int percent) {
  if (percent >= 0 && percent <= 100) desired_level = percent;
}
static void brightness_done(usb_transfer_t* t) {
  adjusting = false;
  if (t->status == USB_TRANSFER_STATUS_COMPLETED) applied_level = submitted_level;
  else {
    ++brightness_errors;
    retry_level = xTaskGetTickCount() + pdMS_TO_TICKS(2000);
  }
}
static usb_device_handle_t dev;
static usb_transfer_t *rx, *tx;
static QueueHandle_t events;
static SemaphoreHandle_t lock;
static constexpr size_t MAX_JPG = 16384;
static uint8_t *cache, *frame;
// The last slot holds a black JPEG. Never replace live artwork to put the
// Deck to sleep. The network and render tasks keep updating the real slots.
static size_t sizes[KEYS + 1], length;
static bool blackout;
static uint16_t dirty, keys, page;
static int target;
static uint8_t pending;
static bool gone, failed, receiving, sending;
static TickType_t last_send;

void request_reset() { reset_needed = true; }
bool read_event(Snapshot& snapshot) { return events && xQueueReceive(events, &snapshot, 0) == pdTRUE; }
bool store_image(unsigned key, const uint8_t* data, size_t n) {
  if (!cache || key >= KEYS || !n || n > MAX_JPG) return false;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (sizes[key] != n || memcmp(cache + key * MAX_JPG, data, n)) {
    memcpy(cache + key * MAX_JPG, data, n);
    sizes[key] = n;
    if (!blackout) dirty |= 1u << key;
  }
  xSemaphoreGive(lock);
  return true;
}
void set_blackout(bool enabled, const uint8_t* image, size_t size) {
  if (!cache) return;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (enabled && image && size && size <= MAX_JPG) {
    memcpy(cache + KEYS * MAX_JPG, image, size);
    sizes[KEYS] = size;
  }
  if (enabled != blackout && (!enabled || sizes[KEYS])) {
    blackout = enabled;
    dirty = (1u << KEYS) - 1;
  }
  xSemaphoreGive(lock);
}
static void emit(uint16_t mask) {
  if (keys == mask) return;
  keys = mask;
  Snapshot snapshot{input_epoch.load(), static_cast<uint32_t>(esp_timer_get_time()), mask};
  if (!xQueueSend(events, &snapshot, 0)) {
    ++snapshot_drops;
    xQueueReset(events);
    xQueueSend(events, &snapshot, 0);
    ESP_LOGW(TAG, "Key queue overflow, resynchronized");
  }
  wake_network();
  // A raw key mask would also disclose physical PIN entry in ESPHome logs.
}
static void notify(const usb_host_client_event_msg_t* e, void*) {
  if (e->event == USB_HOST_CLIENT_EVENT_NEW_DEV) pending = e->new_dev.address;
  if (e->event == USB_HOST_CLIENT_EVENT_DEV_GONE && dev == e->dev_gone.dev_hdl) gone = true;
}
static void received(usb_transfer_t* t) {
  receiving = false;
  if (gone || failed) return;
  if (t->status != USB_TRANSFER_STATUS_COMPLETED) {
    failed = true;
    return;
  }
  if (t->actual_num_bytes <= 0) return;
  int mask = decode_keys(t->data_buffer, t->actual_num_bytes);
  if (mask >= 0) emit(mask);
}
static void sent(usb_transfer_t* t) {
  sending = false;
  if (gone || failed) return;
  if (t->status != USB_TRANSFER_STATUS_COMPLETED || t->actual_num_bytes != REPORT) {
    failed = true;
    return;
  }
  if (++page * PAYLOAD >= length) {
    length = 0;
    ++rendered;
    stats.mark_page(esp_timer_get_time(), stats.page_usb_us);
  }
}
static void service() {
  const int percent = desired_level.load();
  if (!adjusting && percent >= 0 && percent != applied_level &&
      (int32_t)(xTaskGetTickCount() - retry_level) >= 0) {
    submitted_level = percent;
    control->num_bytes = brightness_report(control->data_buffer, percent);
    adjusting = usb_host_transfer_submit_control(client, control) == ESP_OK;
    if (!adjusting) {
      ++brightness_errors;
      retry_level = xTaskGetTickCount() + pdMS_TO_TICKS(2000);
    }
  }
  if (!receiving) {
    receiving = usb_host_transfer_submit(rx) == ESP_OK;
    if (!receiving) {
      failed = true;
      return;
    }
  }
  if (sending) {
    if (xTaskGetTickCount() - last_send > pdMS_TO_TICKS(2000)) failed = true;
    return;
  }
  if (!length && xSemaphoreTake(lock, 0)) {
    for (int i = 0; i < KEYS; i++) {
      target = (target + 1) % KEYS;
      if (!(dirty & (1u << target))) continue;
      dirty &= ~(1u << target);
      int source = blackout ? KEYS : target;
      length = sizes[source];
      memcpy(frame, cache + source * MAX_JPG, length);
      page = 0;
      break;
    }
    xSemaphoreGive(lock);
  }
  if (!length) return;
  image_page(tx->data_buffer, frame, length, page);
  tx->data_buffer[2] = target;
  last_send = xTaskGetTickCount();
  sending = usb_host_transfer_submit(tx) == ESP_OK;
  if (!sending) failed = true;
}
static void attach(uint8_t addr) {
  const usb_device_desc_t* d = nullptr;
  const usb_config_desc_t* cfg = nullptr;
  int input = 0;
  if (usb_host_device_open(client, addr, &dev) != ESP_OK) return;
  if (usb_host_get_device_descriptor(dev, &d) == ESP_OK && d->idVendor == 0x0fd9 && d->idProduct == 0x00a5 &&
      usb_host_get_active_config_descriptor(dev, &cfg) == ESP_OK)
    input = prepare_pipes((uint8_t*)cfg, cfg->wTotalLength);
  if (input <= 0 || usb_host_interface_claim(client, dev, 0, 0) != ESP_OK) {
    ESP_LOGW(TAG, "Unmatched device or interface claim failed");
    usb_host_device_close(client, dev);
    dev = nullptr;
    return;
  }
  rx->device_handle = tx->device_handle = dev;
  control->device_handle = dev;
  control->bEndpointAddress = 0;
  control->callback = brightness_done;
  applied_level = -1;
  retry_level = xTaskGetTickCount();
  rx->bEndpointAddress = 0x81;
  rx->num_bytes = input;
  rx->callback = received;
  tx->bEndpointAddress = 2;
  tx->num_bytes = REPORT;
  tx->callback = sent;
  xSemaphoreTake(lock, portMAX_DELAY);
  for (int i = 0; i < KEYS; i++)
    if (sizes[i]) dirty |= 1u << i;
  xSemaphoreGive(lock);
  target = KEYS - 1;
  connected = true;
  ESP_LOGI(TAG, "Scissor attached #%u IN=%d OUT=64", ++attachments, input);
}
static void detach() {
  connected = false;
  applied_level = -1;
  emit(0);
  failed = true;
  for (int ep : {0x81, 2}) {
    usb_host_endpoint_halt(dev, ep);
    usb_host_endpoint_flush(dev, ep);
  }
  for (int n = 0; n < 40 && (receiving || sending || adjusting); n++)
    usb_host_client_handle_events(client, pdMS_TO_TICKS(25));
  if (receiving || sending || adjusting || usb_host_interface_release(client, dev, 0) != ESP_OK ||
      usb_host_device_close(client, dev) != ESP_OK) {
    ESP_LOGE(TAG, "USB teardown failed, restarting");
    esp_restart();
  }
  dev = nullptr;
  applied_level = -1;
  length = 0;
  failed = gone = false;
  ESP_LOGI(TAG, "Released USB interface");
}
static void daemon_task(void*) {
  for (;;) {
    uint32_t f;
    usb_host_lib_handle_events(portMAX_DELAY, &f);
  }
}
static void worker(void*) {
  usb_host_config_t h{};
  h.intr_flags = ESP_INTR_FLAG_LEVEL1;
  ESP_ERROR_CHECK(usb_host_install(&h));
  usb_host_client_config_t c{};
  c.max_num_event_msg = 8;
  c.async.client_event_callback = notify;
  ESP_ERROR_CHECK(usb_host_client_register(&c, &client));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(512, 0, &rx));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(REPORT, 0, &tx));
  ESP_ERROR_CHECK(usb_host_transfer_alloc(40, 0, &control));
  ESP_ERROR_CHECK(
      xTaskCreate(daemon_task, "deck_host", 4096, nullptr, 5, nullptr) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
  ESP_LOGI(TAG, "USB ready");
  for (;;) {
    usb_host_client_handle_events(client, pdMS_TO_TICKS(20));
    bool cycle = reset_needed.exchange(false) || (failed && !gone);
    if (dev && (gone || cycle)) detach();
    if (cycle) {
      pending = 0;
      usb_host_lib_set_root_port_power(false);
      vTaskDelay(pdMS_TO_TICKS(500));
      usb_host_lib_set_root_port_power(true);
      ESP_LOGI(TAG, "USB root port reset");
    }
    if (pending && !dev) {
      uint8_t addr = pending;
      pending = 0;
      attach(addr);
    }
    if (dev) service();
  }
}
void start_usb() {
  events = xQueueCreate(32, sizeof(Snapshot));
  lock = xSemaphoreCreateMutex();
  cache = (uint8_t*)heap_caps_malloc((KEYS + 2) * MAX_JPG, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!cache || !events || !lock) {
    cache = nullptr;
    ESP_LOGE(TAG, "USB allocation failed");
    return;
  }
  frame = cache + (KEYS + 1) * MAX_JPG;
  ESP_ERROR_CHECK(xTaskCreate(worker, "deck_usb", 6144, nullptr, 4, nullptr) == pdPASS ? ESP_OK
                                                                                       : ESP_ERR_NO_MEM);
}
}  // namespace esphome::deck_bridge
