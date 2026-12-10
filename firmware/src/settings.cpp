#include "settings.h"

#include <Arduino.h>

uint8_t Settings::clampVolume(uint8_t volume) {
    if (volume < config::VOLUME_MIN) {
        return config::VOLUME_MIN;
    }
    if (volume > config::VOLUME_MAX) {
        return config::VOLUME_MAX;
    }
    return volume;
}

void Settings::begin() {
    if (!prefs_.begin(kNamespace, false)) {
        Serial.println("[settings] NVS open failed, using defaults");
        value_ = Values{};
        stored_ = value_;
        return;
    }
    value_.volume =
        clampVolume(prefs_.getUChar(kKeyVolume, config::VOLUME_DEFAULT));
    value_.shuffle = prefs_.getBool(kKeyShuffle, false);
    value_.leds = prefs_.getBool(kKeyLeds, true);
    prefs_.end();
    stored_ = value_;
    Serial.printf("[settings] vol=%u sh=%d leds=%d\n",
                  static_cast<unsigned>(value_.volume), value_.shuffle ? 1 : 0,
                  value_.leds ? 1 : 0);
}

void Settings::update(uint8_t volume, bool shuffle, bool leds) {
    const uint8_t clamped = clampVolume(volume);
    if (clamped == value_.volume && shuffle == value_.shuffle &&
        leds == value_.leds) {
        return;
    }
    value_.volume = clamped;
    value_.shuffle = shuffle;
    value_.leds = leds;
    dirty_ = true;
    lastChangeMs_ = millis();
}

void Settings::loop() {
    if (!dirty_) {
        return;
    }
    if (millis() - lastChangeMs_ < kSaveDelayMs) {
        return;
    }
    save();
}

void Settings::save() {
    if (!prefs_.begin(kNamespace, false)) {
        Serial.println("[settings] NVS open failed, retrying later");
        lastChangeMs_ = millis();
        return;
    }
    bool written = false;
    if (value_.volume != stored_.volume) {
        prefs_.putUChar(kKeyVolume, value_.volume);
        written = true;
    }
    if (value_.shuffle != stored_.shuffle) {
        prefs_.putBool(kKeyShuffle, value_.shuffle);
        written = true;
    }
    if (value_.leds != stored_.leds) {
        prefs_.putBool(kKeyLeds, value_.leds);
        written = true;
    }
    prefs_.end();
    stored_ = value_;
    dirty_ = false;
    if (written) {
        Serial.printf("[settings] saved vol=%u sh=%d leds=%d\n",
                      static_cast<unsigned>(value_.volume), value_.shuffle ? 1 : 0,
                      value_.leds ? 1 : 0);
    }
}
