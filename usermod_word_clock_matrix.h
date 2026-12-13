#pragma once
#include "wled.h"

#define USERMOD_ID_WORD_CLOCK_MATRIX 1010

/*
 * Word Clock Matrix Usermod
 * By @bwente - https://github.com/bwente/8x8_word_clock
 *
 * Displays time as words on an 8x8 LED matrix with word stencil overlay.
 * Compatibility header for WLED 0.14.1. The WLED 16 port lives in src/.
 * The earlier overlay-based implementation is preserved under legacy/.
 *
 * Hardware: 64 LEDs in a 1D strip (non-serpentine), arranged as 8x8 grid
 * Configure WLED as: 64 LEDs, 1D strip (NOT 2D matrix, NOT serpentine)
 *
 * LED Layout (64 LEDs, 1D strip config):
 * Row 0: IT IS (0-1), HALF (2-5), TEN (6-7)
 * Row 1: QUARTER (8-11), TWENTY (12-15)
 * Row 2: FIVE (16-17), MINUTES (18-21), TO (22-23)
 * Row 3: PAST (24-26), ONE (27-28), THREE (29-31)
 * Row 4: FOUR (32-34), TWO (35-36), FIVE (37-39)
 * Row 5: SEVEN (40-42), SIX (43-44), EIGHT (45-47)
 * Row 6: NINE (48-49), ELEVEN (50-53), TEN (54-55)
 * Row 7: TWELVE (56-59), O'CLOCK (60-63)
 */

class WordClockMatrix : public Usermod {
private:
  // State
  bool     enabled      = true;
  bool     initDone     = false;
  unsigned long lastTick = 0;
  uint8_t  lastMinute   = 99;
  uint8_t  lastHour     = 99;
  uint32_t lastCol      = 0xFFFFFFFF;

  // Configuration
  uint8_t  dayBrightness   = 180;
  uint8_t  nightBrightness = 32;
  uint8_t  nightStartHour  = 22;
  uint8_t  nightEndHour    = 7;

  // Preset IDs
  int16_t  backgroundPresetId = 0;    // Segment 0 state (0 = off/black)
  int16_t  foregroundPresetId = 0;    // Time word colors (0 = keep current)
  int16_t  chimePresetId      = 0;    // Hourly chime effect (0 = disabled)
  uint32_t chimeDuration      = 60000; // ms
  bool     chimeActive        = false;
  uint32_t chimeStartedAt     = 0;
  uint32_t wordColorBeforeChime = 0;
  uint32_t normalWordColorFallback = RGBW32(255, 180, 0, 0);

  enum PresetPhase : uint8_t {
    PRESET_IDLE,
    PRESET_WAIT_CHIME,
    PRESET_WAIT_NORMAL_BACKGROUND,
    PRESET_WAIT_NORMAL_FOREGROUND
  };
  PresetPhase presetPhase = PRESET_IDLE;
  bool presetStepComplete = false;
  bool presetStepSucceeded = false;
  bool foregroundPresetApplied = false;

  // PROGMEM strings
  static const char _name[];
  static const char _enabled[];

  void clearSegment(uint8_t segId) {
    // WLED 0.14.1 skips inactive segments without advancing its render index.
    // Keep every slot present and freeze unused words so they draw no pixels.
    strip.setSegment(segId, 0, 1);
    Segment& s = strip.getSegment(segId);
    s.setOption(SEG_OPTION_ON, false);
    s.setOption(SEG_OPTION_SELECTED, false);
    s.setOption(SEG_OPTION_FREEZE, true);
  }

  void ensureWordSegments() {
    if (strip.getSegmentsNum() >= 7) return;

    // Ensure segment 1 exists and is static
    strip.setSegment(1, 0, 2);
    {
      Segment& s1 = strip.getSegment(1);
      s1.setOption(SEG_OPTION_ON, true);
      s1.setOption(SEG_OPTION_SELECTED, true);
      s1.setMode(FX_MODE_STATIC);
      s1.setPalette(0);
    }

    // Ensure segments 2-6 exist (reserve IDs)
    for (uint8_t i = 2; i <= 6; i++) {
      strip.setSegment(i, 0, 1); // non-empty so segment is created
      Segment& s = strip.getSegment(i);
      s.setOption(SEG_OPTION_ON, false);
      s.setOption(SEG_OPTION_SELECTED, false);
      s.setMode(FX_MODE_STATIC);
      s.setPalette(0);
    }
  }

  void lockStatic(uint8_t segId) {
    Segment& s = strip.getSegment(segId);
    s.setMode(FX_MODE_STATIC);
    s.setPalette(0);
  }

  void setWordSegment(uint8_t segId, uint16_t first, uint16_t lastInclusive) {
    strip.setSegment(segId, first, lastInclusive + 1);
    lockStatic(segId);
    Segment& seg = strip.getSegment(segId);
    seg.colors[0] = strip.getSegment(1).colors[0];
    seg.setOption(SEG_OPTION_FREEZE, false);
    seg.setOption(SEG_OPTION_ON, true);
    seg.setOption(SEG_OPTION_SELECTED, false);
  }

  void enforceWordAppearance() {
    lastCol = 0xFFFFFFFF;
    syncWordColorsIfNeeded();
  }

  void syncWordColorsIfNeeded() {
    if (strip.getSegmentsNum() < 7) {
      uint32_t fallbackColor = lastCol == 0xFFFFFFFF
        ? RGBW32(255, 180, 0, 0)
        : lastCol;
      uint32_t wordColor = strip.getSegmentsNum() > 1
        ? strip.getSegment(1).colors[0]
        : fallbackColor;
      restoreWordSegments(wordColor, false);
      return;
    }

    uint32_t c = strip.getSegment(1).colors[0];
    if (c == lastCol) return;
    lastCol = c;
    for (uint8_t i = 2; i <= 6; i++) {
      strip.getSegment(i).colors[0] = c;
      lockStatic(i);
    }
    stateUpdated(CALL_MODE_DIRECT_CHANGE);
  }

  void mapHourToSeg2(uint8_t h) {
    switch (h) {
      case 1:  setWordSegment(2, 27, 28); break;  // ONE
      case 2:  setWordSegment(2, 35, 36); break;  // TWO
      case 3:  setWordSegment(2, 29, 31); break;  // THREE
      case 4:  setWordSegment(2, 32, 34); break;  // FOUR
      case 5:  setWordSegment(2, 37, 39); break;  // FIVE
      case 6:  setWordSegment(2, 43, 44); break;  // SIX
      case 7:  setWordSegment(2, 40, 42); break;  // SEVEN
      case 8:  setWordSegment(2, 45, 47); break;  // EIGHT
      case 9:  setWordSegment(2, 48, 49); break;  // NINE
      case 10: setWordSegment(2, 54, 55); break;  // TEN
      case 11: setWordSegment(2, 50, 53); break;  // ELEVEN
      case 12: setWordSegment(2, 56, 59); break;  // TWELVE
    }
  }

  bool isNightTime(uint8_t hourNow) {
    if (nightStartHour > nightEndHour) {
      return (hourNow >= nightStartHour || hourNow < nightEndHour);
    } else {
      return (hourNow >= nightStartHour && hourNow < nightEndHour);
    }
  }

  void applyTimeBasedBrightness(uint8_t hourNow) {
    // bri is WLED's authoritative brightness value. Writing only to
    // strip.setBrightness() is temporary because WLED state updates reapply bri.
    bri = isNightTime(hourNow) ? nightBrightness : dayBrightness;
  }

  void setBackgroundOff() {
    Segment& bg = strip.getSegment(0);
    bg.setOption(SEG_OPTION_ON, false);
    bg.setOption(SEG_OPTION_SELECTED, false);
    bg.setMode(FX_MODE_STATIC);
    bg.setPalette(0);
    bg.colors[0] = RGBW32(0,0,0,0);
  }

  void queuePreset(uint8_t presetId, PresetPhase phase) {
    presetPhase = phase;
    presetStepComplete = false;
    presetStepSucceeded = false;
    // Presets are applied later by handlePresets(). CALL_MODE_NO_NOTIFY gives
    // onStateChange() a reliable completion signal without network chatter.
    applyPreset(presetId, CALL_MODE_NO_NOTIFY);
  }

  void selectWordControlSegment() {
    ensureWordSegments();
    for (uint8_t i = 0; i < strip.getSegmentsNum(); i++) {
      strip.getSegment(i).setOption(SEG_OPTION_SELECTED, false);
    }
    strip.getSegment(1).setOption(SEG_OPTION_SELECTED, true);
  }

  void restoreWordSegments(uint32_t fallbackColor, bool useForegroundPresetColor) {
    uint32_t wordColor = fallbackColor;
    if (useForegroundPresetColor && strip.getSegmentsNum() > 1) {
      wordColor = strip.getSegment(1).colors[0];
    }

    ensureWordSegments();
    selectWordControlSegment();
    strip.setSegment(1, 0, 2);
    Segment& words = strip.getSegment(1);
    words.setOption(SEG_OPTION_ON, true);
    words.setOption(SEG_OPTION_SELECTED, true);
    words.setMode(FX_MODE_STATIC);
    words.setPalette(0);
    words.colors[0] = wordColor;

    updateLocalTime();
    applyTimeBasedBrightness(hour(localTime));
    displayTime(hour(localTime), minute(localTime));
    lastHour = hour(localTime);
    lastMinute = minute(localTime);
    enforceWordAppearance();
    stateUpdated(CALL_MODE_DIRECT_CHANGE);
  }

  void finishNormalMode() {
    presetPhase = PRESET_IDLE;
    presetStepComplete = false;
    presetStepSucceeded = false;
    restoreWordSegments(normalWordColorFallback, foregroundPresetApplied);
  }

  void applyNormalMode(bool preserveFallbackColor = false) {
    foregroundPresetApplied = false;
    if (!preserveFallbackColor) {
      normalWordColorFallback = strip.getSegmentsNum() > 1
        ? strip.getSegment(1).colors[0]
        : RGBW32(255, 180, 0, 0);
    }

    if (backgroundPresetId > 0 && backgroundPresetId <= 250) {
      queuePreset((uint8_t)backgroundPresetId, PRESET_WAIT_NORMAL_BACKGROUND);
      return;
    }

    setBackgroundOff();
    if (foregroundPresetId > 0 && foregroundPresetId <= 250) {
      selectWordControlSegment();
      queuePreset((uint8_t)foregroundPresetId, PRESET_WAIT_NORMAL_FOREGROUND);
      return;
    }

    finishNormalMode();
  }

  void startChime(uint8_t hourNow) {
    if (chimeActive || presetPhase != PRESET_IDLE || chimePresetId <= 0 || chimePresetId > 250) return;

    // Capture current word color so we can restore after chime
    wordColorBeforeChime = strip.getSegment(1).colors[0];
    chimeActive = true;
    applyTimeBasedBrightness(hourNow);
    queuePreset((uint8_t)chimePresetId, PRESET_WAIT_CHIME);
  }

  void stopChime() {
    if (!chimeActive) return;
    chimeActive = false;
    normalWordColorFallback = wordColorBeforeChime;
    applyNormalMode(true);
  }

  void processPresetSequence() {
    if (presetPhase == PRESET_IDLE || !presetStepComplete) return;

    presetStepComplete = false;
    switch (presetPhase) {
      case PRESET_WAIT_CHIME:
        if (!presetStepSucceeded) {
          presetPhase = PRESET_IDLE;
          chimeActive = false;
          normalWordColorFallback = wordColorBeforeChime;
          applyNormalMode(true);
          break;
        }
        presetPhase = PRESET_IDLE;
        restoreWordSegments(wordColorBeforeChime, false);
        chimeStartedAt = millis();
        break;
      case PRESET_WAIT_NORMAL_BACKGROUND:
        if (!presetStepSucceeded) setBackgroundOff();
        if (foregroundPresetId > 0 && foregroundPresetId <= 250) {
          selectWordControlSegment();
          queuePreset((uint8_t)foregroundPresetId, PRESET_WAIT_NORMAL_FOREGROUND);
        } else {
          finishNormalMode();
        }
        break;
      case PRESET_WAIT_NORMAL_FOREGROUND:
        foregroundPresetApplied = presetStepSucceeded;
        finishNormalMode();
        break;
      default:
        presetPhase = PRESET_IDLE;
        break;
    }
  }

  void initializeClockSegments() {
    strip.setSegment(0, 0, 64);
    setBackgroundOff();

    strip.setSegment(1, 0, 2);
    Segment& words = strip.getSegment(1);
    if (words.colors[0] == 0) words.colors[0] = RGBW32(255, 180, 0, 0);
    words.setOption(SEG_OPTION_ON, true);
    words.setOption(SEG_OPTION_SELECTED, true);
    words.setMode(FX_MODE_STATIC);
    words.setPalette(0);

    ensureWordSegments();
  }

  void disableClockSegments() {
    presetPhase = PRESET_IDLE;
    presetStepComplete = false;
    presetStepSucceeded = false;
    chimeActive = false;
    setBackgroundOff();

    ensureWordSegments();
    for (uint8_t i = 1; i <= 5; i++) strip.setSegment(i, 0, 0);
    clearSegment(6);
    strip.trigger();
  }

  void displayTime(uint8_t hourVal, uint8_t minuteVal) {
    ensureWordSegments();
    // Presets can leave IT IS switched off or frozen even with all slots present.
    strip.setSegment(1, 0, 2);
    lockStatic(1);
    strip.getSegment(1).setOption(SEG_OPTION_ON, true);
    strip.getSegment(1).setOption(SEG_OPTION_FREEZE, false);

    clearSegment(2);
    clearSegment(3);
    clearSegment(4);
    clearSegment(5);
    clearSegment(6);

    bool toNext = false;

    if (minuteVal <= 4) {
      setWordSegment(5, 60, 63);  // OCLOCK
    } else if (minuteVal <= 9) {
      setWordSegment(3, 16, 17);  // FIVE
      setWordSegment(4, 24, 26);  // PAST
      setWordSegment(6, 18, 21);  // MINUTES
    } else if (minuteVal <= 14) {
      setWordSegment(3, 6, 7);    // TEN
      setWordSegment(4, 24, 26);  // PAST
      setWordSegment(6, 18, 21);  // MINUTES
    } else if (minuteVal <= 19) {
      setWordSegment(3, 8, 11);   // QUARTER
      setWordSegment(4, 24, 26);  // PAST
    } else if (minuteVal <= 24) {
      setWordSegment(3, 12, 15);  // TWENTY
      setWordSegment(4, 24, 26);  // PAST
      setWordSegment(6, 18, 21);  // MINUTES
    } else if (minuteVal <= 29) {
      setWordSegment(3, 12, 17);  // TWENTY FIVE
      setWordSegment(4, 24, 26);  // PAST
      setWordSegment(6, 18, 21);  // MINUTES
    } else if (minuteVal <= 34) {
      setWordSegment(3, 2, 5);    // HALF
      setWordSegment(4, 24, 26);  // PAST
    } else if (minuteVal <= 39) {
      setWordSegment(3, 12, 17);  // TWENTY FIVE
      setWordSegment(4, 22, 23);  // TO
      setWordSegment(6, 18, 21);  // MINUTES
      toNext = true;
    } else if (minuteVal <= 44) {
      setWordSegment(3, 12, 15);  // TWENTY
      setWordSegment(4, 22, 23);  // TO
      setWordSegment(6, 18, 21);  // MINUTES
      toNext = true;
    } else if (minuteVal <= 49) {
      setWordSegment(3, 8, 11);   // QUARTER
      setWordSegment(4, 22, 23);  // TO
      toNext = true;
    } else if (minuteVal <= 54) {
      setWordSegment(3, 6, 7);    // TEN
      setWordSegment(4, 22, 23);  // TO
      setWordSegment(6, 18, 21);  // MINUTES
      toNext = true;
    } else {
      setWordSegment(3, 16, 17);  // FIVE
      setWordSegment(4, 22, 23);  // TO
      setWordSegment(6, 18, 21);  // MINUTES
      toNext = true;
    }

    uint8_t dispHour = hourVal;
    if (toNext) dispHour++;
    dispHour %= 12;
    if (dispHour == 0) dispHour = 12;

    mapHourToSeg2(dispHour);
  }

public:
  inline void enable(bool en) {
    if (enabled == en) return;

    if (enabled && !en) {
      disableClockSegments();
    }

    enabled = en;

    if (enabled && initDone) {
      initializeClockSegments();
      applyNormalMode();
    }
  }

  inline bool isEnabled() { return enabled; }

  void setup() override {
    initDone = true;
    if (!enabled) return;

    initializeClockSegments();
    applyNormalMode();
  }

  void loop() override {
    if (!enabled || strip.isUpdating()) return;

    processPresetSequence();
    if (presetPhase != PRESET_IDLE) return;

    uint32_t now = millis();
    if (chimeActive && now - chimeStartedAt >= chimeDuration) {
      stopChime();
      return;
    }

    if (now - lastTick < 250) {
      syncWordColorsIfNeeded();
      return;
    }
    lastTick = now;

    updateLocalTime();
    uint8_t m = minute(localTime);
    uint8_t h = hour(localTime);

    if (m == lastMinute && h == lastHour) return;
    bool minuteChanged = m != lastMinute;
    lastMinute = m;
    lastHour = h;

    applyTimeBasedBrightness(h);
    displayTime(h, m);
    enforceWordAppearance();
    stateUpdated(CALL_MODE_DIRECT_CHANGE);

    if (minuteChanged && m == 0 && chimePresetId > 0) {
      startChime(h);
    }
  }

  void onStateChange(uint8_t mode) override {
    if (presetPhase != PRESET_IDLE && mode == CALL_MODE_NO_NOTIFY) {
      presetStepSucceeded = errorFlag == ERR_NONE;
      presetStepComplete = true;
    }
  }

  void addToJsonInfo(JsonObject& root) override {
    JsonObject user = root["u"];
    if (user.isNull()) user = root.createNestedObject("u");

    JsonArray arr = user.createNestedArray(FPSTR(_name));

    if (!enabled) {
      arr.add("disabled");
      return;
    }

    // Warn if 2D enabled (common mistake)
    if (strip.isMatrix) {
      arr.add("Disable 2D config");
      return;
    }

    // Show current time
    updateLocalTime();
    char timeStr[16];
    snprintf(timeStr, sizeof(timeStr), "%02d:%02d", hour(localTime), minute(localTime));
    arr.add(timeStr);

    // Show status
    if (chimeActive) {
      arr.add("chiming");
    } else if (isNightTime(hour(localTime))) {
      arr.add("night");
    } else {
      arr.add("day");
    }
  }

  void addToConfig(JsonObject& root) override {
    JsonObject top = root.createNestedObject(FPSTR(_name));
    top[FPSTR(_enabled)]        = enabled;
    top["dayBright"]            = dayBrightness;
    top["nightBright"]          = nightBrightness;
    top["nightStart"]           = nightStartHour;
    top["nightEnd"]             = nightEndHour;
    top["backgroundPreset"]     = backgroundPresetId;
    top["foregroundPreset"]     = foregroundPresetId;
    top["chimePreset"]          = chimePresetId;
    top["chimeDuration"]        = chimeDuration / 1000;
  }

  bool readFromConfig(JsonObject& root) override {
    JsonObject top = root[FPSTR(_name)];
    if (top.isNull()) return false;

    bool configComplete = true;
    bool requestedEnabled = enabled;

    configComplete &= getJsonValue(top[FPSTR(_enabled)], requestedEnabled, true);
    configComplete &= getJsonValue(top["dayBright"], dayBrightness, 180);
    configComplete &= getJsonValue(top["nightBright"], nightBrightness, 32);
    configComplete &= getJsonValue(top["nightStart"], nightStartHour, 22);
    configComplete &= getJsonValue(top["nightEnd"], nightEndHour, 7);
    configComplete &= getJsonValue(top["backgroundPreset"], backgroundPresetId, 0);
    configComplete &= getJsonValue(top["foregroundPreset"], foregroundPresetId, 0);
    configComplete &= getJsonValue(top["chimePreset"], chimePresetId, 0);

    uint32_t chimeSec = chimeDuration / 1000;
    configComplete &= getJsonValue(top["chimeDuration"], chimeSec, 60);
    if (chimeSec < 1) chimeSec = 1;
    else if (chimeSec > 600) chimeSec = 600;
    chimeDuration = chimeSec * 1000UL;

    // Validate ranges
    dayBrightness = constrain(dayBrightness, 1, 255);
    nightBrightness = constrain(nightBrightness, 1, 255);
    nightStartHour = constrain(nightStartHour, 0, 23);
    nightEndHour = constrain(nightEndHour, 0, 23);
    backgroundPresetId = constrain(backgroundPresetId, 0, 250);
    foregroundPresetId = constrain(foregroundPresetId, 0, 250);
    chimePresetId = constrain(chimePresetId, 0, 250);

    if (!initDone) {
      enabled = requestedEnabled;
    } else if (requestedEnabled != enabled) {
      enable(requestedEnabled);
    } else if (enabled) {
      // Apply changed brightness, schedule, and preset settings immediately.
      presetPhase = PRESET_IDLE;
      presetStepComplete = false;
      presetStepSucceeded = false;
      chimeActive = false;
      initializeClockSegments();
      applyNormalMode();
    }

    return configComplete;
  }

  uint16_t getId() override {
    return USERMOD_ID_WORD_CLOCK_MATRIX;
  }
};

// PROGMEM strings
const char WordClockMatrix::_name[]    PROGMEM = "WordClockMatrix";
const char WordClockMatrix::_enabled[] PROGMEM = "enabled";
