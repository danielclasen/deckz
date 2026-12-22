#pragma once
#include "image.h"
#include <cstdlib>
#include <cstring>
#include <algorithm>

namespace deckwire {
// Companion owns the PIN. Store only its display state and a bounded dot count.
struct PinPad {
  static constexpr int BLANK = -1, STATUS = -2;
  bool locked = false;
  unsigned dots = 0;
  int rotation = 0;

  // The input map and the artwork must always agree, including in portrait.
  int symbol(int key_index) const {
    if (key_index < 0 || key_index >= 15) return BLANK;
    constexpr int landscape[] = {BLANK, 7, 8, 9, BLANK, STATUS, 4, 5, 6, 0, BLANK, 1, 2, 3, BLANK};
    constexpr int portrait[] = {BLANK, STATUS, BLANK, 7, 8, 9, 4, 5, 6, 1, 2, 3, BLANK, 0, BLANK};
    const int x = key_index % 5, y = key_index / 5;
    switch (rotation) {
      case 90: return portrait[x * 3 + 2 - y];
      case -90: return portrait[(4 - x) * 3 + y];
      case 180: return landscape[14 - key_index];
      default: return landscape[key_index];
    }
  }
};

// Draw into the same RGB buffer as Satellite bitmaps. Canvas applies the
// Deck's fixed mounting correction after this optional surface rotation.
inline void draw_pin_key(uint8_t* rgb, const PinPad& pad, int index) {
  const int symbol = pad.symbol(index);
  if (symbol == PinPad::BLANK) {
    memset(rgb, 0, RAW);
    return;
  }
  auto pixel = [&](int x, int y, unsigned color) {
    int pos = 72 * y + x;
    if (pad.rotation == 90) pos = 72 * (71 - x) + y;
    if (pad.rotation == -90) pos = 72 * x + 71 - y;
    if (pad.rotation == 180) pos = 72 * 72 - 1 - pos;
    rgb[pos * 3] = color >> 16;
    rgb[pos * 3 + 1] = color >> 8;
    rgb[pos * 3 + 2] = color;
  };
  const bool status = symbol == PinPad::STATUS;
  const unsigned accent = status ? 0xffb54b : 0x58dce6;
  for (int y = 0; y < 72; y++) {
    for (int x = 0; x < 72; x++) {
      int dx = std::max({12 - x, x - 59, 0}), dy = std::max({12 - y, y - 59, 0});
      int corner = dx * dx + dy * dy;
      unsigned fill = status ? 0x381c21 + (71 - y) / 3 * 0x020100
                             : 0x101931 + (71 - y) / 3 * 0x000202;
      pixel(x, y, corner > 121 ? 0 : corner > 81 ? accent : fill);
    }
  }

  auto dot = [&](int x, int y, int radius, unsigned color) {
    for (int j = -radius; j <= radius; j++)
      for (int i = -radius; i <= radius; i++)
        if (i * i + j * j <= radius * radius + 1) pixel(x + i, y + j, color);
  };
  // Rounded strokes in a 72 x 72 tile. No fonts or scaled image assets.
  struct Point { int8_t x, y; };
  auto stroke = [&](std::initializer_list<Point> path, unsigned color) {
    Point a = *path.begin();
    for (Point b : path) {
      int dx = b.x - a.x, dy = b.y - a.y;
      int n = std::max(std::abs(dx), std::abs(dy));
      for (int s = 1; s <= n; s++) dot(a.x + dx * s / n, a.y + dy * s / n, 3, color);
      a = b;
    }
  };
  if (status) {
    stroke({{26,31},{26,24},{28,18},{33,15},{39,15},{44,18},{46,24},{46,31}}, accent);
    for (int y = 28; y <= 46; y++)
      for (int x = 20; x <= 52; x++) pixel(x, y, accent);
    dot(36, 35, 3, 0x381c21);
    for (int y = 36; y <= 41; y++)
      for (int x = 35; x <= 37; x++) pixel(x, y, 0x381c21);
    for (int i = 0, n = std::min(pad.dots, 8u); i < n; i++)
      dot(36 + (2 * i + 1 - n) * 4, 56, 2, 0xfff5dc);
    return;
  }
  constexpr unsigned ink = 0xf0ffff;
  switch (symbol) {
    case 0:
      stroke({{32,16},{40,16},{46,20},{48,26},{48,46},{46,52},{40,56},{32,56},
              {26,52},{24,46},{24,26},{26,20},{32,16}}, ink);
      break;
    case 1:
      stroke({{26,24},{37,16},{37,56}}, ink);
      stroke({{26,56},{48,56}}, ink);
      break;
    case 2:
      stroke({{24,24},{27,19},{32,16},{40,16},{46,19},{48,24},{48,29},{45,34},
              {24,54},{24,56},{49,56}}, ink);
      break;
    case 3:
      stroke({{25,16},{47,16},{33,33},{40,33},{46,36},{49,41},{49,47},{46,53},
              {40,56},{31,56},{24,52}}, ink);
      break;
    case 4:
      stroke({{43,56},{43,16},{40,16},{22,43},{51,43}}, ink);
      break;
    case 5:
      stroke({{47,16},{26,16},{25,34},{32,31},{40,31},{46,34},{49,40},{49,47},
              {46,53},{40,56},{31,56},{24,52}}, ink);
      break;
    case 6:
      stroke({{45,17},{39,16},{33,17},{27,22},{24,30},{24,45},{27,52},{33,56},
              {40,56},{46,53},{49,47},{49,42},{46,36},{40,33},{33,33},{24,39}}, ink);
      break;
    case 7:
      stroke({{23,16},{49,16},{30,56}}, ink);
      break;
    case 8:
      stroke({{32,35},{26,30},{25,24},{28,19},{33,16},{39,16},{44,19},{47,24},
              {46,30},{40,35},{32,35},{25,40},{23,46},{26,52},{32,56},{40,56},
              {46,52},{49,46},{47,40},{40,35}}, ink);
      break;
    case 9:
      stroke({{27,55},{33,56},{39,55},{45,50},{48,42},{48,27},{45,20},{39,16},
              {32,16},{26,19},{23,25},{23,30},{26,36},{32,39},{39,39},{48,33}}, ink);
      break;
  }
}
}  // namespace deckwire
