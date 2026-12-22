#include "framing.h"
#include <cassert>
#include <iostream>
#include <vector>

using namespace deckwire;

namespace {
void check_preferences() {
  assert(choose_format("rgb,png,webp", Format::AUTO) == Format::WEBP);
  assert(choose_format("rgb,png", Format::AUTO) == Format::PNG);
  assert(choose_format("rgb,png", Format::WEBP) == Format::RGB);
  assert(choose_format("webp2,xpng", Format::AUTO) == Format::RGB);
  assert(choose_format("rgb,webp,png", Format::RGB) == Format::RGB);
  assert(decimal("0", 100) == 0 && decimal("100", 100) == 100);
  for (auto bad : {"", "-1", "101", "+9", "999999999", "5a"}) assert(decimal(bad, 100) < 0);
  assert(base64("hello") == "aGVsbG8=");
  assert(variable("deck", "images", "12") ==
         "SET-VARIABLE-VALUE DEVICEID=deck VARIABLE=images VALUE=MTI=\n");
  Preferences p;
  assert(p.level(false) == -1);
  p.brightness = 75;
  assert(p.level(true) == 75);
  p.dim = true;
  p.limit = 42;
  assert(p.level(true) == 25 && p.level(false) == 42);
  p.brightness = 0;
  assert(!p.level(true) && !p.level(false));
  assert(notice_url("") && notice_url("https://example.org/updates"));
  for (auto bad : {"http://example.org", "https://", "https://a@b", "https:///x",
                   "https://a/\nbad", "https://a/\"bad", "https://a/\\bad"})
    assert(!notice_url(bad));
  Endpoint e;
  assert(e.parse("deck.example.org") && e.hostname == "deck.example.org" && e.port == "16622" && !e.websocket);
  assert(e.parse("tcp://192.0.2.1:3210") && !e.websocket && e.port == "3210");
  assert(e.parse("ws://deck.example.org") && e.websocket && e.port == "16623" && e.path == "/");
  assert(e.parse("ws://deck.example.org:8080/path") && e.websocket && e.path == "/path");
  for (auto bad : {"", "x:0", "x:65536", "x:20:30", "ws://", "tcp://ws://demo", "ws://user@x",
                   "wss://x", "tcp://host/path", "example.org\nmessage", "host:", "h:s", "a b"})
    assert(!e.parse(bad));
}

void check_presence() {
  Presence p;
  assert(!p.wanted(false, false, false, 0));
  assert(p.wanted(false, true, false, 1));
  assert(p.wanted(true, false, false, 2));
  uint32_t t = UINT32_MAX - 100;
  assert(p.wanted(false, false, true, t));
  assert(p.wanted(false, false, true, t + 2999));
  assert(!p.wanted(false, false, true, t + 3000));
  assert(!p.wanted(false, false, false, t + 3001));
  assert(p.wanted(true, false, false, t + 3002));
  assert(p.wanted(false, false, true, t + 3003));
}

void check_framing() {
  char data[MAX_LINE];
  for (unsigned step : {1u, 3u, 41u, 1024u, 1536u, 32768u}) {
    Lines receiver{data};
    std::string full(MAX_LINE, 'x');
    std::string bytes = "BEGIN\r\n\n" + full + "\nend\n";
    std::vector<std::string> lines;
    auto collect = [&](std::string_view line) {
      lines.emplace_back(line);
      return true;
    };
    for (size_t i = 0; i < bytes.size(); i += step)
      assert(receiver.push(std::string_view(bytes).substr(i, step), collect));
    assert((lines == std::vector<std::string>{"BEGIN\r", full, "end"}));
    assert(receiver.push(full, collect));
    assert(!receiver.push("!\n", collect));
  }
  Lines lines{data};
  assert(!lines.push("a\nb\n", [](auto) { return false; }));
}

struct Fixture {
  Protocol p{"deck"};
  std::vector<std::string> out;
  std::vector<Frame> pool{SLOT_COUNT};
  Frames cache{pool.data()};
  std::string command;
  bool receive(std::string_view line) {
    return p.line(line,
        [&](const std::string& msg) { out.push_back(msg); return true; },
        [&](int key, std::string_view data, std::string_view id, bool paint) {
          if (key < 0) { cache.cancel(); return true; }
          return cache.schedule(key, data, id, paint) >= 0;
        },
        [&](auto cmd, auto s) {
          command = cmd;
          if (cmd == "BITMAP-EVICT")
            return cache.evict_list(field(s, "ALL") == "1", field(s, "BITMAP_IDS"));
          return true;
        });
  }
};

void check_handshake() {
  for (auto v : {"1.10.0", "1.11.0", "1.14.0", "1.16.0", "1.17.0"}) {
    Fixture f;
    assert(f.receive("BEGIN ApiVersion=\"" + std::string(v) + "\"") && f.out.empty());
    assert(f.receive("PING 45") && f.out.back() == "PONG 45\n");
    assert(f.receive("CAPS BITMAP_FORMATS=\"rgb,png,webp\" BITMAP_CACHE=1"));
    assert(f.out.size() == 2 && f.out.back().find("ADD-DEVICE ") == 0);
    assert(!f.p.cached && !f.p.cache_pending);
    assert(f.p.format == (supports_minor(v, 12) ? Format::WEBP : Format::RGB));
    assert(field(f.out.back(), "BRIGHTNESS") == "1");
    assert(field(f.out.back(), "CONFIG_FIELDS") == settings_fields());
    assert(field(f.out.back(), "VARIABLES") == variables());
    assert(f.p.navigate(true).empty());
    assert(f.receive("ADD-DEVICE OK DEVICEID=\"deck\" \r"));
    assert(f.p.navigate(true) == "CHANGE-PAGE DEVICEID=deck DIRECTION=1\n");
    assert(f.p.navigate(false) == "CHANGE-PAGE DEVICEID=deck DIRECTION=0\n");
    assert(f.receive("BRIGHTNESS DEVICEID=other VALUE=51") && f.command.empty());
    assert(f.receive("BRIGHTNESS DEVICEID=deck VALUE=0") && f.command == "BRIGHTNESS");
    assert(f.receive("DEVICE-CONFIG DEVICEID=deck CONFIG=e30=") && f.command == "DEVICE-CONFIG");
    assert(f.receive("VARIABLE-VALUE DEVICEID=deck VARIABLE=limit VALUE=NTA=") && f.command == "VARIABLE-VALUE");
  }
  for (auto v : {"1.9.9", "1.1", "garbage", "2.0.0", "1.17.", "1.17..1", "1.17.x"}) {
    Fixture f;
    assert(f.receive("BEGIN ApiVersion=" + std::string(v)) && f.out.back() == hello("deck"));
  }
  Fixture f;
  f.p.preview = true;
  assert(f.receive("BEGIN ApiVersion=1.14.0") && f.receive("CAPS BITMAP_CACHE=1"));
  assert(f.out.size() == 1 && f.p.format == Format::RGB);
  f.p.reset();
  assert(f.receive("BEGIN ApiVersion=1.17.0") && f.receive("CAPS BITMAP_FORMATS=rgb,png"));
  assert(f.out.size() == 2 && f.p.format == Format::PNG);
  f.p.reset();
  assert(f.receive("BEGIN ApiVersion=1.17.0") && f.receive("CAPS BITMAP_CACHE=1"));
  assert(f.receive("BITMAP-CACHE ERROR MESSAGE=\"Rejected\"") && !f.p.cached);
  assert(f.receive("ADD-DEVICE OK DEVICEID=deck"));
  assert(!f.receive("KEY-STATE DEVICEID=deck KEY=1 BITMAP_ID=x"));
  f.p.reset();
  assert(f.receive("BEGIN ApiVersion=1.17.0") && f.receive("CAPS BITMAP_CACHE=1"));
  assert(!f.receive("BITMAP-CACHE OK BYTES=4") && !f.p.preview);
  assert(!f.receive("PING " + std::string(512, 'a')));
}

void check_cache_protocol() {
  Fixture f;
  f.p.preview = true;
  assert(f.receive("BEGIN ApiVersion=1.16.0") && f.out.empty());
  assert(f.receive("CAPS BITMAP_CACHE=1 BITMAP_FORMATS=\"rgb,png\""));
  assert(f.out.size() == 2 && f.out.front() == "BITMAP-CACHE BYTES=" + std::to_string(CACHE_BUDGET) + "\n");
  assert(f.receive("BITMAP-CACHE OK BYTES=" + std::to_string(CACHE_BUDGET) + " ") && f.p.cached);
  const std::string prefix = "KEY-STATE DEVICEID=\"deck\" KEY=2 ";
  const std::string bitmap = "BITMAP=\"data:image/png;base64,ABCD\" ";
  const std::string id = "BITMAP_ID=\"abCde123_456-789\"";
  assert(f.receive(prefix + bitmap + id));  // early draw
  assert(f.out.back() == "BITMAP-COST BITMAP_ID=abCde123_456-789 BYTES=" + std::to_string(sizeof(Frame)) + "\n");
  int i = f.cache.next();
  assert(i >= 0 && f.cache.finish(i, 1000) == 4);
  assert(f.receive("ADD-DEVICE OK DEVICEID=deck"));
  assert(f.receive(prefix + id) && f.cache.hits == 1 && f.out.size() == 3);
  assert(f.cache.next() == i && f.pool[i].jpeg_size == 1000 && f.cache.finish(i, 1000) == 4);
  assert(f.receive("LOCKED-STATE DEVICEID=deck LOCKED=1 CHARACTER_COUNT=0"));
  assert(f.p.navigate(false).empty());
  assert(f.receive(prefix + bitmap + "BITMAP_ID=y") && f.cache.next() < 0);
  assert(f.receive(prefix + id) && f.cache.next() < 0);
  assert(f.receive("LOCKED-STATE DEVICEID=deck LOCKED=0 CHARACTER_COUNT=0"));
  assert(f.receive(prefix + "BITMAP_ID=y") && f.cache.next() >= 0);
  assert(f.receive("BITMAP-EVICT BITMAP_IDS=\"abCde123_456-789\""));
  assert(!f.receive(prefix + id));
  assert(f.receive("BITMAP-EVICT ALL=1") && !f.receive(prefix + "BITMAP_ID=y"));
  assert(!f.receive("BITMAP-EVICT BITMAP_IDS=\"ab,,cd\""));
  assert(!f.receive(prefix + bitmap + "BITMAP_ID=x!"));
  assert(!f.receive(prefix + "BITMAP=bad BITMAP_ID=q"));
  f.p.reset();
  assert(!f.p.cached && !f.p.registered && !f.p.modern);
}

void check_frames() {
  PageClear clear;
  auto start = UINT32_MAX - 25;
  assert(clear.due(start) == 0);
  clear.begin(start);
  clear.replace(0);
  clear.replace(14);
  assert(!clear.due(start + PageClear::WINDOW_MS - 1));
  assert(clear.due(start + PageClear::WINDOW_MS) == 0x3ffe);
  assert(!clear.due(start + 3000));
  clear.begin(0);
  for (unsigned k = 0; k < KEY_COUNT; ++k) clear.replace(k);
  assert(!clear.due(500));
  clear.begin(500);
  assert(clear.due(550) == 0x7fff);
  std::vector<Frame> storage(SLOT_COUNT);
  Frames pool(storage.data());
  int first = pool.schedule(2, "image");
  assert(first >= 0 && pool.next() == first);
  assert(pool.schedule(4, "image") == first && pool.reused == 1);
  assert(pool.schedule(2, "new") != first && pool.replaced == 1);
  assert(pool.finish(first, 77) == (1 << 4));
  int pending = pool.next();
  assert(pending >= 0);
  pool.cancel();
  assert(pool.finish(pending, 9) == 0);
  assert(pool.schedule(1, "image", "id") == first && storage[first].jpeg_size == 77);
  assert(pool.schedule(1, "different", "id") == Frames::MISS);
  assert(pool.next() == first);
  pool.reset();
  assert(pool.schedule(1, "fresh") != first && pool.finish(first, 10) == 0);
  assert(pool.schedule(1, {}, "id") == Frames::MISS);
  assert(pool.schedule(1, std::string(MAX_BITMAP + 1, 'a')) == Frames::MISS);
  pool.reset();
  for (unsigned i = 0; i < CACHE_BUDGET / (72 * 72 * 4); ++i)
    assert(pool.schedule(0, "data", std::to_string(i), false) >= 0);
  int running = pool.schedule(0, "running");
  assert(pool.next() == running);
  for (unsigned i = 0; i < KEY_COUNT; ++i) assert(pool.schedule(i, std::to_string(i)) >= 0);
  for (int i = 0; i < 500; ++i) assert(pool.schedule(i % KEY_COUNT, std::to_string(i + 100)) >= 0);
  assert(pool.finish(running, 12) == 0);
  assert(pool.schedule(0, {}, "0") >= 0);
  pool.evict({});
  assert(pool.schedule(0, {}, "0") == Frames::MISS);
  pool.cancel();  // the previous 15 pending images are otherwise still pinned
  for (int i = 0; i < int(SLOT_COUNT); ++i) assert(pool.schedule(0, "tag", "t" + std::to_string(i)) >= 0);
  assert(pool.schedule(0, "overflow", "extra") == Frames::FULL);
  assert(pool.evict_list(false, "t2,t4,t10"));
  assert(pool.schedule(0, {}, "t2") == Frames::MISS && pool.schedule(0, {}, "t3") >= 0);
  assert(pool.schedule(0, {}, "t4") == Frames::MISS && pool.schedule(0, {}, "t10") == Frames::MISS);
}
}  // namespace

int main() {
  check_preferences();
  check_presence();
  check_framing();
  check_handshake();
  check_cache_protocol();
  check_frames();
  std::cout << "Satellite negotiation, framing, presence and frame pool tests passed\n";
}
