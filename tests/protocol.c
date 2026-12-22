#include <assert.h>
#include <stdio.h>
#include "deck.h"

int main(void) {
  uint8_t feature[40];
  for (int level = 0; level <= 100; ++level) {
    assert(brightness_report(feature, level) == 40);
    uint8_t expected[40] = {0x21, 9, 3, 3, 0, 0, 32, 0, 3, 8, (uint8_t)level};
    assert(!memcmp(expected, feature, sizeof expected));
  }
  assert(!brightness_report(feature, 101));
  uint8_t input[512] = {1, 0, 15, 0};
  for (int mask = 0; mask < (1 << KEYS); ++mask) {
    for (int i = 0; i < KEYS; ++i) input[i + 4] = (mask >> i) & 1;
    assert(decode_keys(input, sizeof input) == mask);
    assert(decode_keys(input, 19) == mask);
  }
  assert(decode_keys(input, 18) == -1);
  input[2] = 0;
  assert(decode_keys(input, 19) == (1 << KEYS) - 1);
  input[2] = KEYS - 1;
  assert(decode_keys(input, 19) == -1);
  input[2] = KEYS;
  input[1] = 1;
  assert(decode_keys(input, sizeof input) == -1);
  uint8_t cfg[] = {9, 4, 0, 0, 2, 3, 0, 0, 0, 7, 5, 0x81, 3, 0, 2, 1, 7, 5, 2, 3, 0, 4, 1};
  for (size_t n = 0; n < sizeof cfg; ++n) assert(prepare_pipes(cfg, n) < 0);
  assert(cfg[21] == 4);
  uint8_t malformed[sizeof cfg + 2] = {0};
  memcpy(malformed, cfg, sizeof cfg);
  assert(prepare_pipes(malformed, sizeof malformed) == -1);
  assert(malformed[21] == 4);
  malformed[sizeof cfg] = 3;
  assert(prepare_pipes(malformed, sizeof malformed) == -1);
  cfg[5] = 8;
  assert(prepare_pipes(cfg, sizeof cfg) < 0);
  cfg[5] = 3;
  assert(prepare_pipes(cfg, sizeof cfg) == 512);
  assert(cfg[20] == 64 && !cfg[21] && cfg[14] == 2);
  assert(prepare_pipes(cfg, sizeof cfg) == 512);
  uint8_t icon[PAYLOAD * 3 + 1];
  for (size_t j = 0; j < sizeof icon; ++j) icon[j] = (uint8_t)j;
  uint8_t output[REPORT];
  for (size_t len = 1; len <= sizeof icon; ++len) {
    size_t used = 0;
    uint16_t i = 0;
    while (used < len) {
      size_t n = image_page(output, icon, len, i);
      assert(n > 0 && n <= PAYLOAD);
      assert(output[0] == 2 && output[1] == 7 && output[2] == 0);
      assert(output[3] == (used + n == len));
      assert(output[4] + 256u * output[5] == n);
      assert(output[6] + 256u * output[7] == i);
      assert(memcmp(output + 8, icon + used, n) == 0);
      for (size_t j = 8 + n; j < REPORT; ++j) assert(!output[j]);
      used += n;
      ++i;
    }
    assert(!image_page(output, icon, len, i));
  }
  puts(
      "PASS: 32768 key masks, interrupt descriptor adjustment, malformed input, all JPEG splits and padding");
}
