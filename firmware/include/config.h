// Comboio de Natal - hardware and protocol constants (see docs/SPEC.md).
#pragma once

#include <cstddef>
#include <cstdint>

// Compile-time secrets: copy include/secrets.example.h to include/secrets.h
// (gitignored) and fill in the real values. The example values are public
// (they are on GitHub), so a firmware built with them must never be flashed:
// the build fails without secrets.h, and also when secrets.h still holds the
// example values. CI and checks.sh build without real secrets through the
// build-only [env:esp32s3-ci], which defines COMBOIO_ALLOW_EXAMPLE_SECRETS and
// refuses to upload (never use that flag for a firmware you flash).
#if __has_include("secrets.h")
#include "secrets.h"
#elif defined(COMBOIO_ALLOW_EXAMPLE_SECRETS)
#include "secrets.example.h"
#else
#error "firmware/include/secrets.h is missing: copy include/secrets.example.h to include/secrets.h and change BLE_PASSKEY and UPLOAD_TOKEN (see README, secrets.h)"
#endif

namespace config_secrets_check {

constexpr bool sameText(const char *a, const char *b) {
    return *a == *b && (*a == '\0' || sameText(a + 1, b + 1));
}

static_assert(BLE_PASSKEY <= 999999u, "BLE_PASSKEY must have at most 6 digits");

#ifndef COMBOIO_ALLOW_EXAMPLE_SECRETS
static_assert(BLE_PASSKEY != 123456u,
              "BLE_PASSKEY still has the public example value: change it in secrets.h");
static_assert(!sameText(UPLOAD_TOKEN, "change-me"),
              "UPLOAD_TOKEN still has the public example value: change it in secrets.h");
static_assert(UPLOAD_TOKEN[0] != '\0',
              "an empty UPLOAD_TOKEN turns upload authentication off: set a token in secrets.h");
#endif

} // namespace config_secrets_check

namespace config {

// ----- Board -----
// ESP32-S3 DevKitC-1 N8R2: 8 MB flash, 2 MB quad-SPI PSRAM.
constexpr uint32_t SERIAL_BAUD = 115200;
// On-board WS2812 RGB LED; unused, always kept off (rgbLedWrite, not digitalWrite).
constexpr uint8_t RGB_LED_PIN = 48;

// ----- I2S audio output (MAX98357A) -----
constexpr uint8_t I2S_BCLK_PIN = 5;
constexpr uint8_t I2S_LRC_PIN = 6;
constexpr uint8_t I2S_DOUT_PIN = 7;

// ----- SD card (SPI) -----
constexpr uint8_t SD_CS_PIN = 10;
constexpr uint8_t SD_MOSI_PIN = 11;
constexpr uint8_t SD_SCK_PIN = 12;
constexpr uint8_t SD_MISO_PIN = 13;

// ----- Level LEDs (PWM) -----
constexpr uint8_t LED_BASS_PIN = 15;   // red
constexpr uint8_t LED_MID_PIN = 16;    // green
constexpr uint8_t LED_TREBLE_PIN = 17; // blue
constexpr uint8_t LED_PEAK_PIN = 18;   // optional
// 0 = common cathode, 1 = common anode (inverts the PWM duty).
constexpr uint8_t LED_COMMON_ANODE = 0;
constexpr uint32_t LED_PWM_FREQ_HZ = 5000;
constexpr uint8_t LED_PWM_RESOLUTION_BITS = 8;
// Peak LED on a beat: full for the hold, then a fade of the fade length.
constexpr uint32_t LED_PEAK_HOLD_MS = 120;
constexpr uint32_t LED_PEAK_FADE_MS = 100;

// ----- Playlist -----
constexpr uint8_t VOLUME_MIN = 0;
constexpr uint8_t VOLUME_MAX = 21;
constexpr uint8_t VOLUME_DEFAULT = 10;
// Attenuation at level 1: levels 1..21 are linear in dB from here to VOLUME_MAX_DB.
constexpr float VOLUME_MIN_DB = -20.0f;
// Level 21. ESP32-audioI2S 4.0.1 clamps the curve to [-60, 0] dB, so nothing above
// 0 dB is applied: more loudness has to come from the hardware.
constexpr float VOLUME_MAX_DB = 0.0f;
static_assert(VOLUME_MAX_DB <= 0.0f,
              "ESP32-audioI2S 4.0.1 clamps the curve to [-60, 0] dB: no digital gain above unity");
static_assert(VOLUME_MIN_DB < VOLUME_MAX_DB && VOLUME_MIN_DB >= -60.0f,
              "the volume curve must fit the library's [-60, 0] dB range");
constexpr size_t MAX_TRACKS = 200;
constexpr size_t MAX_NAME_LEN = 63;
constexpr char MUSIC_DIR[] = "/natal";

// ----- BLE -----
constexpr char BLE_DEVICE_NAME[] = "Comboio-Natal";
constexpr uint16_t BLE_MTU = 247;
constexpr char BLE_SERVICE_UUID[] = "f5d4320f-2e2d-456a-b948-2f860416cece";
constexpr char BLE_CMD_UUID[] = "55fe7a8f-3225-404b-9042-4785388dbf4d";
constexpr char BLE_WIFICFG_UUID[] = "74b8320a-8ccf-4577-a11b-d74ba4986c50";
constexpr char BLE_STATUS_UUID[] = "9ff0d689-cdc0-4289-b1ed-0b12edd49ed8";
constexpr char BLE_LIST_UUID[] = "d51867ce-93ff-445b-9425-d51a0d7f4550";

} // namespace config
