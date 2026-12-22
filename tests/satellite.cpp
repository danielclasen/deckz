#include "satellite.h"
#include "pinpad.h"
#include <cassert>
#include <iostream>
using namespace deckwire;

static void check_pin_images() {
  // Count feedback changes only the status key. Never highlight the last digit.
  PinPad pad{true, 0, 0};
  uint8_t before[RAW], after[RAW];
  for (int i = 0; i < 15; i++) {
    draw_pin_key(before, pad, i);
    draw_pin_key(after, PinPad{true, 3, 0}, i);
    assert((memcmp(before, after, RAW) != 0) == (i == 5));
  }
  // Compare every pixel of the key labelled 7 with its rotated forms.
  draw_pin_key(before, pad, 1);
  for (int angle : {90, -90, 180}) {
    pad.rotation = angle;
    int key_index = angle == 90 ? 11 : angle == -90 ? 3 : 13;
    assert(pad.symbol(key_index) == 7);
    draw_pin_key(after, pad, key_index);
    for (int y = 0; y < 72; y++)
      for (int x = 0; x < 72; x++) {
        int u = angle == 90 ? 71 - y : angle == -90 ? y : 71 - x;
        int v = angle == 90 ? x : angle == -90 ? 71 - x : 71 - y;
        assert(!memcmp(before + (72 * v + u) * 3, after + (72 * y + x) * 3, 3));
      }
  }
}

static void check_keypad() {
  Protocol p("pad");
  int draws = 0;
  auto receive = [&](std::string_view s) {
    return p.line(s, [](const std::string&) { return true; },
                  [&](int, std::string_view, std::string_view, bool) { ++draws; return true; },
                  [](Control) { return true; });
  };
  constexpr auto lock = "LOCKED-STATE DEVICEID=\"pad\" LOCKED=1 CHARACTER_COUNT=0 ROTATION=0 \r";
  assert(receive(lock) && !p.pad.locked);
  assert(receive("BEGIN ApiVersion=\"1.10.1\""));
  assert(!p.requested && receive("CAPS SUBSCRIPTIONS=0"));
  assert(receive(lock) && p.pad.locked);
  assert(p.input(1, true, true).empty());  // before registration
  assert(receive("ADD-DEVICE OK DEVICEID=\"pad\" "));
  assert(receive("LOCKED-STATE DEVICEID=other LOCKED=0 CHARACTER_COUNT=0") && p.pad.locked);
  assert(receive("KEYS-CLEAR DEVICEID=pad"));
  assert(receive("KEY-STATE DEVICEID=pad KEY=1") && draws == 0);
  assert(receive("PINCODE-KEY OK DEVICEID=pad") && p.pad.locked);
  assert(receive("PING") && p.pad.locked);
  constexpr int expected[] = {-1, 7, 8, 9, -1, -2, 4, 5, 6, 0, -1, 1, 2, 3, -1};
  for (int i = 0; i < 15; i++) {
    assert(p.pad.symbol(i) == expected[i]);
    std::string message = p.input(i, true, true);
    if (expected[i] >= 0)
      assert(message == "PINCODE-KEY DEVICEID=pad KEY=" + std::to_string(expected[i]) + "\n");
    else
      assert(message.empty());
    assert(p.input(i, false, true).empty());
    assert(p.input(i, true, false).empty() && p.input(i, false, false).empty());
  }
  assert(p.input(-1, true, true).empty() && p.input(15, true, true).empty());
  assert(receive("LOCKED-STATE DEVICEID=pad LOCKED=1 CHARACTER_COUNT=3") && p.pad.dots == 3);
  for (auto bad : {"LOCKED=0", "LOCKED=2 CHARACTER_COUNT=0", "LOCKED=0 CHARACTER_COUNT=-1",
                   "LOCKED=0 CHARACTER_COUNT=3a", "LOCKED=0 CHARACTER_COUNT=0 ROTATION=45"}) {
    assert(!receive(std::string("LOCKED-STATE DEVICEID=pad ") + bad));
    assert(p.pad.locked && p.pad.dots == 3);
  }
  assert(receive("LOCKED-STATE DEVICEID=pad LOCKED=1 CHARACTER_COUNT=99999999999999"));
  assert(p.pad.dots == 8);
  assert(receive(lock) && p.pad.dots == 0);  // Companion cleared an attempt
  for (int angle : {0, 90, -90, 180}) {
    assert(receive("LOCKED-STATE DEVICEID=pad LOCKED=1 CHARACTER_COUNT=2 ROTATION=" + std::to_string(angle)));
    assert(p.pad.rotation == angle && p.pad.dots == 2);
    int digits = 0, status = 0, blank = 0;
    for (int i = 0; i < 15; i++) {
      int symbol = p.pad.symbol(i);
      if (symbol >= 0) digits |= 1 << symbol;
      if (symbol == PinPad::STATUS) status++;
      if (symbol == PinPad::BLANK) blank++;
      uint8_t rgb[RAW];
      draw_pin_key(rgb, p.pad, i);
      bool visible = std::any_of(rgb, rgb + RAW, [](uint8_t v) { return v; });
      assert(visible == (symbol != PinPad::BLANK));
      auto command = p.input(i, true, true);
      if (symbol >= 0)
        assert(command == "PINCODE-KEY DEVICEID=pad KEY=" + std::to_string(symbol) + "\n");
      else
        assert(command.empty());
    }
    assert(digits == 1023 && status == 1 && blank == 4);
  }
  assert(receive(lock) && p.input(9, true, true) == "PINCODE-KEY DEVICEID=pad KEY=0\n");
  assert(receive("LOCKED-STATE DEVICEID=pad LOCKED=0 CHARACTER_COUNT=0 ROTATION=0 "));
  assert(!p.pad.locked && p.input(9, false, true).empty());
  assert(receive("KEY-STATE DEVICEID=pad KEY=9") && draws == 1);
  assert(p.input(9, true, true) == press("pad", 9, true));
  assert(p.input(9, false, true) == press("pad", 9, false));
  assert(p.input(2, true, false) == press("pad", 2, true));
  assert(p.input(2, false, false) == press("pad", 2, false));
  assert(receive(lock));
  p.reset();
  assert(!p.registered && !p.pad.locked && !p.pad.dots && p.input(4, true, true).empty());
  assert(receive("BEGIN") && receive("ADD-DEVICE OK DEVICEID=pad"));
  assert(p.input(5, true, true) == press("pad", 5, true));
}

int main() {
  check_pin_images();
  check_keypad();
  Protocol p("test");
  std::string response;
  int target = -2;
  auto parse = [&](std::string_view s) {
    return p.line(
        s,
        [&](const std::string& msg) {
          response = msg;
          return true;
        },
        [&](int i, std::string_view b, std::string_view, bool paint) {
          target = i;
          assert(b.empty() || b.size() == 20736);
          return paint;
        }, [&](const Control& command) {
          if (command.kind == Control::Kind::Clear) target = -1;
          return true;
        });
  };
  assert(parse("KEY-STATE DEVICEID=test KEY=1") && target == -2);
  assert(!parse("ADD-DEVICE OK DEVICEID=test") && !p.registered);
  // A new connection can receive keepalives while the old session expires.
  const uint32_t opened = UINT32_MAX - 1000;
  assert(!p.registration_expired(opened, opened + 5999));
  assert(p.registration_expired(opened, opened + 6000));
  assert(parse("BEGIN CompanionVersion=4.0\r") && response == hello("test"));
  assert(response.find(" PINCODE_LOCK=FULL") != std::string::npos);
  assert(parse("PONG deck") && p.requested && !p.registered);
  assert(parse("ADD-DEVICE OK DEVICEID=other") && !p.registered);
  assert(p.registration_expired(opened, opened + 6100));
  p.reset();
  assert(!p.registered && !p.requested);
  response.clear();
  assert(parse("BEGIN") && response == hello("test"));
  assert(parse("ADD-DEVICE OK DEVICEID=\"test\"") && p.registered);
  assert(!p.registration_expired(0, 90000));
  assert(parse("PING 420") && response == "PONG 420\n");
  assert(parse("KEY-STATE DEVICEID=test KEY=14 BITMAP=\"" + std::string(20736, 'A') + "\"") && target == 14);
  assert(parse("KEY-STATE DEVICEID=test KEY=15") && target == 14);
  assert(parse("KEY-STATE DEVICEID=alien KEY=0") && target == 14);
  assert(parse("KEY-STATE DEVICEID=test KEY=2 BITMAP=AA") && target == 14);
  for (auto k : {"-1", "1a", "001", "x", ""})
    assert(parse(std::string("KEY-STATE DEVICEID=test KEY=") + k) && target == 14);
  assert(parse("KEYS-CLEAR DEVICEID=test") && target == -1);
  assert(!parse(std::string(MAX_LINE + 200, 'x')));
  assert(press("test", 0, true) == "KEY-PRESS DEVICEID=test KEY=0 PRESSED=1\n");
  assert(press("test", 14, false) == "KEY-PRESS DEVICEID=test KEY=14 PRESSED=0\n");
  assert(parse(std::string(MAX_LINE, 'x')));
  assert(!parse(std::string(MAX_LINE + 1, 'x')));
  assert(!parse("ADD-DEVICE ERROR DEVICEID=test") && !p.registered);
  uint8_t rgb[RAW] = {1, 2, 3};
  rotate(rgb);
  assert(rgb[RAW - 3] == 1 && rgb[RAW - 1] == 3);
  rotate(rgb);
  assert(rgb[0] == 1 && rgb[1] == 2 && rgb[2] == 3);
  std::cout << "Satellite protocol tests passed\n";
}
