// Comboio de Natal - hardware and protocol constants (see docs/SPEC.md).
#pragma once

#include <cstddef>
#include <cstdint>

// Compile-time secrets: copy include/secrets.example.h to include/secrets.h
// (gitignored) and fill in the real values. Without secrets.h the example
// placeholders are used so that the project still builds.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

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

// ----- Playlist -----
constexpr uint8_t VOLUME_MIN = 0;
constexpr uint8_t VOLUME_MAX = 21;
constexpr uint8_t VOLUME_DEFAULT = 10;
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
