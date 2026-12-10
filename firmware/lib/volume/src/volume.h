// Volume curve: user level 0-21 -> dB -> linear sample gain (pure C++17,
// host-testable, no Arduino includes).
//
// 0 is mute. Levels 1..21 are linear in dB: level 1 is minDb (the level-1
// attenuation below full scale, config::VOLUME_MIN_DB), level 21 is maxDb
// (config::VOLUME_MAX_DB, 0 dB today). ESP32-audioI2S 4.0.1 clamps the curve to
// [-60, 0] dB, so maxDb above 0 dB cannot be louder than the stock maximum: more
// loudness has to come from the hardware.
#pragma once

namespace volume {

// User levels accepted by the BLE protocol (VOL:n, STATUS "v").
constexpr float kMaxLevel = 21.0f;

// Silence floor of ESP32-audioI2S 4.0.1: its curve result is clamped to this
// dB range, and setVolumeCurve() documents a -60..0 dB return value.
constexpr float kSilenceDb = -60.0f;

// dB for one level. level <= 0 is mute (-infinity); 1..21 are linear between
// minDb (level 1) and maxDb (level 21); out-of-range levels clamp. Between 0 and
// 1 the dB falls from kSilenceDb to minDb so a fade ramps in from silence.
float levelToDb(float level, float minDb, float maxDb);

// Linear sample gain powf(10, levelToDb(level) / 20): exactly 0 for mute,
// powf(10, maxDb / 20) at level 21.
float levelToGain(float level, float minDb, float maxDb);

// The same mapping in the Audio::setVolumeCurve() form: t = cur_volume / steps
// in 0..1, returning a dB value clamped to the library's kSilenceDb..0 range
// whatever maxDb is. t = 0 gives kSilenceDb (the library silences volume 0
// before calling the curve).
float curveDb(float t, float minDb, float maxDb);

} // namespace volume
