#include "../src/word-clock-matrix.cpp"
#include <bitset>

using Mask = std::bitset<64>;
Mask range(int first, int last) {
  Mask mask;
  for (int i = first; i <= last; ++i) mask.set(i);
  return mask;
}

// Independent, inclusive stencil positions and all 12 literal phrases.
Mask expected(int t) {
  const Mask hours[] = {
    range(56,59), range(27,28), range(35,36), range(29,31), range(32,34), range(37,39),
    range(43,44), range(40,42), range(45,47), range(48,49), range(54,55), range(50,53)
  };
  const Mask after = range(24,26), before = range(22,23), mins = range(18,21);
  const Mask phrases[] = {
    range(60,63), range(16,17)|mins|after, range(6,7)|mins|after, range(8,11)|after,
    range(12,15)|mins|after, range(12,17)|mins|after, range(2,5)|after,
    range(12,17)|mins|before, range(12,15)|mins|before, range(8,11)|before,
    range(6,7)|mins|before, range(16,17)|mins|before
  };
  return range(0,1) | hours[((t + 25) / 60) % 12] | phrases[(t % 60) / 5];
}

Mask words(uint32_t color = 0xFFB400) {
  Mask result;
  for (size_t i = 1; i < strip.getSegmentsNum(); ++i) {
    const Segment& seg = strip.getSegment(i);
    if (!seg.isActive()) continue;
    assert(seg.on && !seg.freeze && seg.opacity == 255 && seg.blendMode == 0);
    assert(seg.mode == FX_MODE_STATIC && !seg.palette && seg.colors[0] == color);
    assert(seg.grouping == 1 && !seg.spacing && !seg.offset && seg.selected == (i == 1));
    result |= range(seg.start, seg.stop - 1);
  }
  return result;
}

void configure(const char* json) {
  StaticJsonDocument<2048> doc;
  assert(!deserializeJson(doc, json));
  JsonObject root = doc.as<JsonObject>();
  registeredClock.readFromConfig(root);
}

void start(const char* config = nullptr) {
  wordClockMatrix = WordClockMatrix();
  strip = Strip();
  bri = 128;
  toki.source = 150;
  ticks = reads = 0;
  configNeedsWrite = false;
  if (config) configure(config);
  registeredClock.setup();
}

void step(int t, uint32_t elapsed = 1000) {
  localTime = t;
  ticks += elapsed;
  registeredClock.loop();
}

std::string savedConfig() {
  StaticJsonDocument<2048> doc;
  JsonObject root = doc.to<JsonObject>();
  registeredClock.addToConfig(root);
  std::string json;
  serializeJson(doc, json);
  return json;
}

void firstInstall() {
  WLED_FS.settings.clear();
  start();
  assert(configNeedsWrite && WLED_FS.writes == 1 && !busyJson);
  assert(presetsModifiedTime == toki.second());
  StaticJsonDocument<2048> doc;
  assert(!deserializeJson(doc, WLED_FS.contents));
  assert(doc.size() == 2 && doc["0"].is<JsonObject>() && doc["1"]["n"] == "Hourly Chime");
  assert(doc["1"]["seg"].size() == 1 && doc["1"]["seg"][0]["id"] == 0);
  const auto settings = savedConfig();
  assert(!deserializeJson(doc, settings));
  assert(doc["WordClockMatrix"]["chimePreset"] == 1 && doc["WordClockMatrix"]["chimeDuration"] == 60);
  step(0);
  assert(!strip.getSegment(0).on && reads == 0);

  WLED_FS.settings = "/cfg.json";
  start(settings.c_str());
  assert(!configNeedsWrite && WLED_FS.writes == 1);
  step(659);
  step(660);
  const auto& bg = strip.getSegment(0);
  assert(bg.on && bg.mode == 41 && bg.opacity == 165 && bg.speed == 76 && bg.intensity == 218);
  assert(!bg.palette && bg.colors[0] == 0xFF8A18 && !bg.colors[1] && !bg.colors[2]);
  assert(words() == expected(660) && bri == 180);
  step(660, 59750);
  assert(bg.on);
  step(661, 250); // One clock tick reaches exactly 60 seconds.
  assert(!bg.on && reads == 1 && words() == expected(661));

  // Deleting preset 1 or explicitly disabling the chime must survive reboot.
  WLED_FS = Storage{};
  start(settings.c_str());
  step(59);
  step(60);
  assert(!strip.getSegment(0).on && !configNeedsWrite && !WLED_FS.writes);
  for (const char* path : {"/cfg.json", "/bkp.cfg.json", "/rst.cfg.json", "/wsec.json"}) {
    WLED_FS.settings = path;
    start(R"({"WordClockMatrix":{"chimePreset":0}})");
    assert(!WLED_FS.writes && !configNeedsWrite);
  }
  WLED_FS.settings.clear();
  for (const char* content : {"", R"({"1":{}})", R"({"0":{},"1":{"n":"Art"}})", R"({"0":{},"4":{}})", R"({"0":{})"}) {
    WLED_FS.contents = content;
    start();
    assert(!WLED_FS.writes && WLED_FS.contents == content && !configNeedsWrite);
  }
  WLED_FS = Storage{};
  WLED_FS.settings.clear();
  busyJson = true;
  start();
  assert(!WLED_FS.writes && !configNeedsWrite);
  busyJson = false;
  WLED_FS.failWrite = true;
  start();
  assert(WLED_FS.writes == 1 && !busyJson && !configNeedsWrite);
  WLED_FS.failWrite = false;
  WLED_FS.truncate = true;
  start();
  step(59);
  step(60);
  assert(WLED_FS.writes == 2 && !configNeedsWrite && !reads && !busyJson);
  assert(!strip.getSegment(0).on && words() == expected(60));
  WLED_FS = Storage{};
  puts("PASS: fresh install, saved hourly animation, reboot, existing files, disabled chime, storage failures");
}

void fullDay() {
  start();
  assert(registeredClock.getId() == 1010);
  for (int t = 0; t < 1440; ++t) {
    step(t);
    assert(strip.getSegmentsNum() == 7 && strip.main == 1 && !strip.getSegment(0).on);
    assert(words() == expected(t));
    assert(bri == (t < 420 || t >= 1320 ? 32 : 180));
  }
  assert(strip.updates == 288 && reads == 0);
  step(0);
  assert(words() == expected(0));
  step(60);
  assert(words() == expected(60)); // hour correction with unchanged minutes
  bri = 0;
  step(420);
  assert(!bri);
  bri = 4;
  step(420);
  assert(bri == 180);
  puts("PASS: 1,440 minute masks, 288 display changes, day/night, midnight, time correction, power");
}

void recovery() {
  start();
  toki.source = 0;
  step(0);
  assert(strip.updates == 0 && strip.getSegmentsNum() == 1);
  registeredClock.handleOverlayDraw();
  assert(!strip.output);
  strip.output = 9;
  realtimeMode = true;
  registeredClock.handleOverlayDraw();
  assert(strip.output == 9);
  realtimeMode = false;
  toki.source = 150;
  strip.length = 63;
  step(65);
  registeredClock.handleOverlayDraw();
  assert(strip.output == 9);
  strip.length = 64;
  strip.isMatrix = true;
  step(65);
  assert(!strip.updates);
  strip.isMatrix = false;
  step(65);
  registeredClock.handleOverlayDraw();
  assert(strip.output == 9);
  strip.getSegment(1).colors[0] = 0xFFFFFFFF;
  strip.getSegment(1).on = false;
  strip.getSegment(2).freeze = true;
  strip.getSegment(3).setGeometry(10, 12, 2, 3, 1);
  strip.getSegment(4).blendMode = 1;
  strip.getSegment(6).opacity = 0;
  step(65);
  assert(words(0xFFFFFFFF) == expected(65));
  strip.segments.clear();
  strip.appendSegment(0, 64);
  step(65);
  assert(words(0xFFFFFFFF) == expected(65));
  toki.source = 0;
  step(65);
  assert(words().none() && !strip.getSegment(0).on && strip.main == 0);
  puts("PASS: clock sync and sync loss, invalid strip, frozen and missing segments, live RGBW");
}

void previewEffects() {
  const char* disable = R"({"WordClockMatrix":{"enabled":false}})";
  const char* enable = R"({"WordClockMatrix":{"enabled":true}})";
  start();
  step(720);
  strip.getSegment(1).colors[0] = 0x54009C;
  step(720);
  configure(disable);
  step(720);
  const auto& bg = strip.getSegment(0);
  assert(strip.main == 0 && bg.on && bg.selected && !bg.freeze && words().none());
  assert(bg.start == 0 && bg.stop == 64 && bg.opacity == 255 && bg.mode == FX_MODE_STATIC);
  assert(bg.colors[0] == 0x54009C && bri == 32 && appliedBrightness == 32);
  for (size_t i = 1; i < strip.getSegmentsNum(); ++i) assert(!strip.getSegment(i).selected);

  // WLED owns the segment until the clock is explicitly enabled again.
  strip.getSegment(0).setMode(17);
  bri = 19;
  step(721);
  assert(bg.mode == 17 && bri == 19);
  configure(enable);
  step(721);
  assert(!bg.on && strip.main == 1 && words(0x54009C) == expected(721) && bri == 180);

  // A black foreground needs a visible fallback. Never raise low brightness or turn on power.
  strip.getSegment(1).colors[0] = 0;
  step(721);
  bri = 9;
  configure(disable);
  step(721);
  assert(bg.on && bg.selected && bg.colors[0] == DEFAULT_WORD_COLOR && bri == 9);
  configure(enable);
  step(721);
  bri = 0;
  configure(disable);
  step(721);
  assert(!bri && !appliedBrightness && bg.on && bg.selected && words().none());
  puts("PASS: full-strip effects, live edits, re-enable, black fallback, low brightness and power off");
}

void settings() {
  start(R"({"WordClockMatrix":{"enabled":false,"dayBright":99,"chimePreset":6}})");
  step(500);
  registeredClock.handleOverlayDraw();
  assert(strip.output == 0xFFA000);
  configure(R"({"WordClockMatrix":{"nightBright":3}})");
  step(500);
  assert(!strip.updates && strip.getSegmentsNum() == 1);
  StaticJsonDocument<2048> doc;
  JsonObject root = doc.to<JsonObject>();
  registeredClock.addToConfig(root);
  JsonObject cfg = root["WordClockMatrix"];
  assert(cfg.size() == 9 && cfg["enabled"] == false && cfg["dayBright"] == 99);
  assert(cfg["nightBright"] == 3 && cfg["chimePreset"] == 6);
  configure(R"({"WordClockMatrix":{"enabled":true,"dayBright":300,"nightStart":8,"nightEnd":10,"chimeDuration":-1,"backgroundPreset":-4}})");
  step(500);
  assert(bri == 3);
  step(600);
  assert(bri == 255);
  doc.clear();
  root = doc.to<JsonObject>();
  registeredClock.addToConfig(root);
  cfg = root["WordClockMatrix"];
  assert(cfg["chimeDuration"] == 1 && cfg["backgroundPreset"] == 0);
  configure(R"({"WordClockMatrix":{"nightStart":10,"nightEnd":10,"dayBright":35}})");
  step(600);
  assert(bri == 35);
  puts("PASS: disabled boot, partial config, bounds, daytime and equal-hour schedules");
}

void presetTests() {
  presets[1] = R"({"on":false,"bri":1,"seg":[{"id":0,"fx":11,"sx":39,"pal":3,"col":[[4,5,6]]},{"id":1,"col":[[0,0,1]]}]})";
  presets[2] = R"({"seg":[{"id":1,"col":[[7,8,9,10]],"start":3,"stop":10}]})";
  presets[3] = R"({"on":false,"bri":0,"seg":{"id":0,"fx":6,"col":["AA0022"]}})";
  const char* config = R"({"WordClockMatrix":{"backgroundPreset":1,"foregroundPreset":2,"chimePreset":3,"chimeDuration":2}})";
  start(config);
  busyJson = true;
  step(0);
  assert(!reads);
  busyJson = false;
  step(0);
  const auto& bg = strip.getSegment(0);
  assert(reads == 2 && bg.mode == 11 && bg.speed == 39 && bg.palette == 3 && bg.colors[0] == 0x040506);
  assert(bri == 32 && words(0x0A070809) == expected(0));
  strip.getSegment(1).colors[0] = 0xABCDEF;
  ticks = UINT32_MAX - 3000;
  step(1439);
  step(0);
  assert(bg.mode == 6 && bg.colors[0] == 0xAA0022 && bri == 32);
  assert(words(0xABCDEF) == expected(0));
  step(0, 1500);
  assert(bg.mode == 6);
  step(0, 500);
  assert(bg.mode == 11 && bg.colors[0] == 0x040506 && words(0xABCDEF) == expected(0));
  assert(reads == 3);
  step(59);
  bri = 0;
  step(60);
  assert(!bri && reads == 3);
  bri = 123;
  configure(R"({"WordClockMatrix":{"chimePreset":250,"foregroundPreset":248,"backgroundPreset":249}})");
  step(119);
  step(120);
  assert(!bg.on && words(0xABCDEF) == expected(120));
  configure(config);
  step(179);
  step(180);
  assert(bg.mode == 6);
  configure(R"({"WordClockMatrix":{"enabled":false}})");
  step(180);
  assert(bg.on && bg.selected && bg.mode == FX_MODE_STATIC && bg.colors[0] == 0x0A070809 && words().none());
  configure(R"({"WordClockMatrix":{"enabled":true}})");
  step(180);
  assert(bg.on && bg.mode == 11 && bg.colors[0] == 0x040506 && words(0x0A070809) == expected(180));
  puts("PASS: preset isolation, lock retry, chime, timer rollover, missing presets, disable during chime");
}

int main() {
  firstInstall();
  fullDay();
  recovery();
  previewEffects();
  settings();
  presetTests();
}
