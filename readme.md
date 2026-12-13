# Word Clock Matrix for WLED

Brian Wente’s [8×8 word clock](https://www.hackster.io/bwente/word-clock-with-just-two-components-073834) displays local time in five-minute steps on a 64-pixel WS2812B panel. It rounds down, so 10:34 reads HALF PAST TEN and 10:35 reads TWENTY FIVE MINUTES TO ELEVEN.

The current usermod targets [WLED 16.0.1](https://github.com/wled/WLED/releases/tag/v16.0.1). The [0.14.1 header](usermod_word_clock_matrix.h) remains available for existing builds. The [older overlay](legacy/word-clock-matrix-overlay.cpp) is kept for reference. Only [src/word-clock-matrix.cpp](src/word-clock-matrix.cpp) is compiled by the new build.

## Build the firmware

Use a clean WLED 16.0.1 checkout, PlatformIO Core, Node.js 20 or newer and npm. WLED ships an older module under the same folder name. These profiles load this repository as an external library via `custom_usermods`. Leave the bundled module unselected. No edits to WLED source files or `USERMOD_WORD_CLOCK_MATRIX` define are needed.

1. Put this repository at `usermods/word-clock-matrix` alongside the folder `WLED-16.0.1`. From inside WLED, the module path should be `../usermods/word-clock-matrix`. If the module is elsewhere, change the `symlink://` path in the example.
2. Copy [platformio_override.ini.example](platformio_override.ini.example) to `WLED-16.0.1/platformio_override.ini`. If you have an override already, merge the environment sections and keep your personal settings.
3. In the WLED directory, run `npm ci`, then `npm run build`, then the build command for your board.

| Board | Default data pin | Build command | File under `build_output/release/` |
|---|---|---|---|
| Classic ESP32 dev board, 4 MB flash | GPIO 16 | `pio run -e wordclock_esp32` | `WLED_16.0.1_ESP32.bin` |
| ESP32-C3 SuperMini, 4 MB flash | GPIO 4 | `pio run -e wordclock_esp32c3` | `WLED_16.0.1_ESP32-C3.bin` |
| NodeMCU ESP8266, 4 MB flash | GPIO 2 | `pio run -e wordclock_esp8266` | `WLED_16.0.1_ESP8266.bin` |

The ESP32 profile is the default. All three profiles set 64 LEDs, the name `WLED-CLOCK` and NTP enabled for fresh installs. Existing WLED settings can override those defaults. The filenames follow WLED's release naming, so keep custom binaries separate from stock downloads.

On Apple Silicon, the default ESP8266 compiler may report `Bad CPU type`. The [ESPHome GCC 10.3 macOS arm64 toolchain](https://github.com/esphome-libs/xtensa-lx106-elf-toolchain/releases/tag/10.3.0-esphome.3) also works. To use it, verify the archive against the published checksums and set `platform_packages = toolchain-xtensa @ file://<path-to-archive>` in the ESP8266 environment.

## Upgrade and set up

- Back up your WLED configuration and presets first. Check the board, flash size and data pin. Some classic ESP32 devices running older WLED versions have a [bootloader that may complicate an over-the-air upgrade](https://github.com/wled/WLED/issues/5542). If its history is unknown, plan for USB access. The ESP32 release file above is an application image. For a full USB install with the matching bootloader and partition table, use the configured PlatformIO upload target.
- In **LED & Hardware**, configure exactly 64 LEDs in one continuous, non-serpentine strip. Leave 2D mode and the WLED analog clock overlay off. Use the [stencil](word%20clock%20stencil.svg) and [baffle](Word%20Clock%20Baffle.stl) for the physical layout.
- In **Time & Macros**, check NTP and set your local time zone. The face stays dark until WLED has a time source. Check **Info → WordClockMatrix** for the time, status or setup warning. The module ID in `/json/info` is `1010`.
- In **Usermods**, check the `WordClockMatrix` settings. The clock respects WLED's power switch. It reapplies scheduled brightness on power-on, a minute change or a settings change.

## Preview WLED effects

In **Config → Usermods → WordClockMatrix**, uncheck **enabled** and save. A running clock releases its word segments and selects segment 0 across all 64 LEDs. It starts with the solid word color, using amber if the words were black. Choose an effect in WLED as usual.

Preview brightness starts at the lower of the current setting and 32/255 because the whole panel lights up. If WLED is off, it stays off until you turn it on. Re-enable the clock and save to restore the clock face, scheduled brightness and configured presets. The clock leaves WLED alone if it boots disabled.

## Hourly chime

On a fresh install, the clock creates **Hourly Chime** in WLED preset 1 and sets `chimePreset` to `1`. At the top of each hour, an amber Lighthouse trail moves behind the words for 60 seconds. The clock then restores the normal background. The clock must be on and synchronized as the hour changes.

The installer runs only when WLED has no saved configuration or backup and the preset file still contains only WLED's original empty entry. Upgrades preserve existing presets and settings. Deleting the preset or setting `chimePreset` to `0` disables the effect across restarts.

To add the same chime to an existing clock, save a preset in a free slot with segment 0 on, **Lighthouse** (41), speed 76, intensity 218, segment brightness 165, default palette, primary color `#FF8A18` and black secondary and tertiary colors. In **Config → Usermods → WordClockMatrix**, set `chimePreset` to that slot and save. Leave `backgroundPreset` at `0` for a dark background between chimes.

## Colors and presets

Use segment 1 (IT IS) to change the word color. The clock reserves segment 0 for the background and 1–6 for the words. Avoid extra overlapping segments on this dedicated strip. The initial word color is amber when no word color is available.

**Preset behavior changed in the 16.0.1 port.** Use saved WLED state presets numbered 1–250. The clock reads just the relevant segment. It ignores global power, brightness, segment bounds, playlists and commands. A background or chime uses segment 0's saved effect, palette, colors, opacity, speed, intensity and effect controls. Save it with segment 0 on. A foreground preset reads the primary RGB, RGBW or hex color from segment 1. An unnumbered single `seg` object targets the requested segment.

The normal presets load at startup and when settings are saved. Save the settings again to reload edited presets. A missing background leaves the background off, a missing foreground keeps the current color, and a missing chime skips that hour.

| Setting | Default | Meaning |
|---|---|---|
| `enabled` | `true` | Enable the clock. Disable it to preview effects on the full panel. |
| `dayBright` | `180` | Day brightness, 1–255 |
| `nightBright` | `32` | Night brightness, 1–255 |
| `nightStart` | `22` | First night hour, 0–23 |
| `nightEnd` | `7` | First day hour, 0–23. Equal start and end hours disable night dimming. |
| `backgroundPreset` | `0` | Normal background. Zero turns it off. |
| `foregroundPreset` | `0` | Word color. Zero keeps the current color. |
| `chimePreset` | `1` on fresh installs | Hourly effect. Zero disables it and remains the fallback if setup skips preset creation. |
| `chimeDuration` | `60` | Effect duration in seconds, 1–600 |

## Test the clock

From the WLED directory with the example layout, run the following commands with a C++17 compiler.

```sh
c++ -std=c++17 -Wall -Wextra -Werror -I../usermods/word-clock-matrix/tests \
  -Iwled00/src/dependencies/json ../usermods/word-clock-matrix/tests/test-clock.cpp \
  -o /tmp/test-word-clock
/tmp/test-word-clock
```

The tests use WLED's ArduinoJson header, simulated storage and simulated segments. They cover fresh installs, existing presets, write failures, the stencil for all 1,440 minutes, settings, power, time sync, segment recovery and chimes. Check actual LED order, brightness and effects on the physical clock.

## Images

![image](https://user-images.githubusercontent.com/371964/197094071-f8ccaf59-1d85-4dd2-8e09-1389675291e1.png)

![image](https://user-images.githubusercontent.com/371964/197094211-6c736257-95ff-491f-9f0d-35d5135ecfea.png)

### Templates

![stencil](https://user-images.githubusercontent.com/371964/197094410-7c275f3f-743b-477a-bc15-5e7bdbcbd833.svg)

![box](https://user-images.githubusercontent.com/371964/197094496-fa49b355-164b-4bf5-84fd-f22f5206c645.svg)

## Legacy Version

Looking for the standalone (non-WLED) Arduino version? Check the [`legacy` branch](https://github.com/bwente/8x8_word_clock/tree/legacy).
