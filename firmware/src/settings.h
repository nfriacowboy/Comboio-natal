// Persistent player settings (volume, shuffle, LEDs) in NVS (slice 2.3).
#pragma once

#include <Preferences.h>

#include <cstdint>

#include "config.h"

class Settings {
  public:
    // Loads the stored values once, clamping the volume to the library range.
    void begin();

    // Compares the live values with the pending ones; a difference starts the
    // 2 s debounce.
    void update(uint8_t volume, bool shuffle, bool leds);
    // Writes the pending values once the debounce has elapsed (call from loop()).
    void loop();

    uint8_t volume() const { return value_.volume; }
    bool shuffle() const { return value_.shuffle; }
    bool leds() const { return value_.leds; }

  private:
    static constexpr const char *kNamespace = "player";
    static constexpr const char *kKeyVolume = "vol";
    static constexpr const char *kKeyShuffle = "sh";
    static constexpr const char *kKeyLeds = "leds";
    static constexpr uint32_t kSaveDelayMs = 2000;

    struct Values {
        uint8_t volume = config::VOLUME_DEFAULT;
        bool shuffle = false;
        bool leds = true;
    };

    static uint8_t clampVolume(uint8_t volume);

    void save();

    Preferences prefs_;
    Values value_;
    // What NVS holds, so only genuinely changed keys are written.
    Values stored_;
    bool dirty_ = false;
    uint32_t lastChangeMs_ = 0;
};
