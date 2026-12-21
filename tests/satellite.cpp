#include "satellite.h"
#include <cassert>
#include <iostream>
using namespace deckwire;
int main() {
  Protocol p("test");
  std::string response;
  int target = -2;
  auto parse = [&](std::string s) {
    return p.line(
        s,
        [&](std::string msg) {
          response = msg;
          return true;
        },
        [&](int i, std::string_view b) {
          target = i;
          assert(b.empty() || b.size() == 20736);
        });
  };
  assert(parse("KEY-STATE DEVICEID=test KEY=1") && target == -2);
  assert(!parse("ADD-DEVICE OK DEVICEID=test") && !p.registered);
  // A new connection can receive keepalives while the old session expires.
  const uint32_t opened = UINT32_MAX - 1000;
  assert(!p.registration_expired(opened, opened + 5999));
  assert(p.registration_expired(opened, opened + 6000));
  assert(parse("BEGIN CompanionVersion=4.0\r") && response == hello("test"));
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
  assert(!parse(std::string(25000, 'x')));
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
