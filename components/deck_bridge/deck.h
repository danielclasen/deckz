#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

enum { KEYS = 15, REPORT = 1024, PAYLOAD = REPORT - 8 };

// Gen 2 HID SET_REPORT (Feature, report 3, 32 bytes) on interface zero.
static inline int brightness_report(uint8_t* dst, unsigned percent) {
  if (percent > 100) return 0;
  const uint8_t setup[] = {0x21, 0x09, 0x03, 0x03, 0, 0, 32, 0, 0x03, 0x08};
  memset(dst, 0, 40);
  memcpy(dst, setup, sizeof setup);
  dst[10] = (uint8_t)percent;
  return 40;
}

// MK.2 Scissor button snapshot. Ignore other HID reports.
static inline int decode_keys(const uint8_t* buf, size_t n) {
  if (n < 4 + KEYS || buf[0] != 1 || buf[1] != 0 || (buf[2] != KEYS && buf[2] != 0) || buf[3] != 0) return -1;
  int mask = 0;
  for (int i = 0; i < KEYS; ++i)
    if (buf[4 + i]) mask |= 1 << i;
  return mask;
}

// Host-side compatibility adjustment for 0fd9:00a5 only. Based on
// DeckKit v1.5.0 StreamDeck::shrinkOversizedOut (see README).
static inline int prepare_pipes(uint8_t* p, size_t left) {
  int hid = 0, input = 0;
  uint8_t* out = NULL;
  while (left) {
    if (left < 2 || p[0] < 2 || p[0] > left) return -1;
    if (p[1] == 4) hid = p[0] >= 9 && !p[2] && !p[3] && p[5] == 3;
    if (hid && p[1] == 5 && p[0] >= 7 && (p[3] & 3) == 3) {
      unsigned mps = p[4] | (p[5] << 8);
      if (p[2] == 0x81 && (mps == 512 || mps == 64)) input = mps;
      if (p[2] == 0x02 && (mps == REPORT || mps == 64)) out = p;
    }
    left -= p[0];
    p += p[0];
  }
  if (!input || !out) return -1;
  out[4] = 64;
  out[5] = 0;
  return input;
}

// The USB worker replaces byte 2 with the target key before submitting.
static inline size_t image_page(uint8_t* dst, const uint8_t* jpg, size_t len, uint16_t page) {
  size_t off = (size_t)page * PAYLOAD;
  if (off >= len) return 0;
  size_t n = len - off > PAYLOAD ? (size_t)PAYLOAD : len - off;
  uint8_t hdr[] = {
      2, 7, 0, off + n == len, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)page, (uint8_t)(page >> 8)};
  memcpy(dst, hdr, sizeof hdr);
  memcpy(dst + sizeof hdr, jpg + off, n);
  memset(dst + sizeof hdr + n, 0, PAYLOAD - n);
  return n;
}
