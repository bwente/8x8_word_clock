#pragma once
// Host adapter for the WLED 16 interfaces used by this usermod. Use the real
// ArduinoJson header from the release. No effect engine or network is emulated.
#include "ArduinoJson-v6.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

using byte = uint8_t;
#define PROGMEM
#define FPSTR(s) (s)
#define F(s) (s)
#define REGISTER_USERMOD(x) static Usermod& registeredClock = x
#define constrain(x, lo, hi) std::clamp((x), (lo), (hi))
constexpr uint8_t NUM_COLORS = 3, FX_MODE_STATIC = 0, DEFAULT_SPEED = 128, DEFAULT_INTENSITY = 128;
constexpr uint8_t DEFAULT_C1 = 128, DEFAULT_C2 = 128, DEFAULT_C3 = 16;
constexpr uint8_t CALL_MODE_NO_NOTIFY = 5, JSON_LOCK_PRESET_LOAD = 9, TOKI_TS_UDP = 5;
constexpr uint8_t JSON_LOCK_PRESET_SAVE = 10, FX_MODE_COMET = 41;
uint32_t RGBW32(byte r, byte g, byte b, byte w) {
  return (uint32_t(w) << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
}
bool colorFromHexString(byte* channels, const char* text) {
  if (!text || (strlen(text) != 6 && strlen(text) != 8)) return false;
  for (size_t i = 0; i < strlen(text) / 2; ++i) {
    if (sscanf(text + 2*i, "%2hhx", &channels[i]) != 1) return false;
  }
  return true;
}

struct Usermod {
  virtual void setup() = 0;
  virtual void handleOverlayDraw() = 0;
  virtual void loop() = 0;
  virtual void addToConfig(JsonObject&) = 0;
  virtual bool readFromConfig(JsonObject&) = 0;
  virtual void addToJsonInfo(JsonObject&) = 0;
  virtual uint16_t getId() = 0;
  virtual ~Usermod() = default;
};

struct Segment {
  uint16_t start, stop, offset = 0;
  byte grouping = 1, spacing = 0, opacity = 255, mode = 0, palette = 0, blendMode = 0;
  byte speed = 128, intensity = 128, custom1 = 128, custom2 = 128, custom3 = 16;
  bool selected = true, on = true, freeze = false, reverse = false, mirror = false;
  bool check1 = false, check2 = false, check3 = false;
  uint32_t colors[3] = {};
  Segment(int first, int end) : start(first), stop(end) {}
  bool isActive() const { return start < stop; }
  void refreshLightCapabilities() {}
  void setGeometry(int first, int end, byte group, byte space, int pos) {
    assert(first >= 0 && first < end && end <= 64);
    start = first;
    stop = end;
    grouping = group;
    spacing = space;
    offset = pos;
  }
  void deactivate() { stop = 0; }
  Segment& setMode(byte fx) { mode = fx; return *this; }
  Segment& setPalette(byte pal) { palette = pal; return *this; }
  void markForReset() {}
  void startTransition(int) {}
};

struct Strip {
  std::vector<Segment> segments = {Segment(0, 64)};
  unsigned main = 0, length = 64, updates = 0;
  uint32_t output = 0xFFA000;
  void fill(uint32_t color) { output = color; }
  bool isMatrix = false, busy = false;
  bool isUpdating() const { return busy; }
  bool isSuspended() const { return false; }
  bool isServicing() const { return false; }
  int getLength() const { return length; }
  int getMaxSegments() const { return 32; }
  size_t getSegmentsNum() const { return segments.size(); }
  unsigned getMainSegmentId() const { return main; }
  void setMainSegmentId(unsigned id) { main = id; }
  Segment& getSegment(size_t i) { return segments.at(i); }
  void appendSegment(int start, int end) { segments.emplace_back(start, end); }
  void trigger() { ++updates; }
} strip;

uint32_t ticks = 0;
int localTime = 0;
uint32_t millis() { return ticks; }
int hour(int t) { return t / 60; }
int minute(int t) { return t % 60; }
void updateLocalTime() {}
struct TimeSource {
  byte source = 150;
  byte getTimeSource() const { return source; }
  uint32_t second() const { return 123456; }
} toki;

byte bri = 128;
byte appliedBrightness = 128;
void applyFinalBri() { appliedBrightness = bri; }
bool stateChanged = false, realtimeMode = false;
void stateUpdated(byte mode) {
  assert(mode == CALL_MODE_NO_NOTIFY);
  stateChanged = false;
}

StaticJsonDocument<8192> sharedDoc;
JsonDocument* pDoc = &sharedDoc;
bool busyJson = false;
struct JSONBufferGuard {
  bool owns;
  explicit JSONBufferGuard(byte) : owns(!busyJson) { busyJson = true; }
  explicit operator bool() const { return owns; }
  ~JSONBufferGuard() { if (owns) busyJson = false; }
};
// WLED initializes the empty preset file before setup, even without cfg.json.
struct File {
  const std::string* data = nullptr;
  size_t pos = 0;
  explicit operator bool() const { return data != nullptr; }
  size_t size() const { return data->size(); }
  size_t readBytes(char* out, size_t len) {
    const size_t count = data->copy(out, len, pos);
    pos += count;
    return count;
  }
  int read() { return pos < size() ? (*data)[pos++] : -1; }
  void close() { data = nullptr; }
};
struct Storage {
  std::string settings = "/cfg.json";
  std::string contents = R"({"0":{}})";
  bool failWrite = false, truncate = false;
  int writes = 0;
  bool exists(const char* path) const { return settings == path; }
  File open(const char* path, const char* mode) const {
    assert(busyJson && !strcmp(path, "/presets.json") && !strcmp(mode, "r"));
    return contents.empty() ? File{} : File{&contents};
  }
} WLED_FS;
bool configBackupExists() { return WLED_FS.exists("/bkp.cfg.json"); }
bool configNeedsWrite = false;
unsigned long presetsModifiedTime = 0;
void updateFSInfo() {}
void closeFile() {}
bool writeObjectToFileUsingId(const char* path, int id, const JsonDocument* doc) {
  assert(busyJson && !strcmp(path, "/presets.json") && id == 1);
  ++WLED_FS.writes;
  if (WLED_FS.failWrite) return false;
  assert(WLED_FS.contents == R"({"0":{}})");
  WLED_FS.contents = R"({"0":{},"1":)";
  serializeJson(*doc, WLED_FS.contents);
  if (!WLED_FS.truncate) WLED_FS.contents += "}";
  return true;
}
const char* presets[251] = {};
const char* getPresetsFileName() { return "/presets.json"; }
int reads = 0;
bool readObjectFromFileUsingId(const char*, int id, JsonDocument* doc) {
  assert(busyJson && id > 0 && id <= 250);
  ++reads;
  if (presets[id]) return !deserializeJson(*doc, presets[id]);
  StaticJsonDocument<2048> file;
  if (deserializeJson(file, WLED_FS.contents)) return false;
  JsonObject obj = file[std::to_string(id)];
  return !obj.isNull() && doc->set(obj);
}
template<typename T> bool getJsonValue(JsonVariant value, T& out) {
  if (value.isNull()) return false;
  out = value.as<T>();
  return true;
}
