// Comboio de Natal - firmware entry point.
// Wiring of the modules only (see docs/SPEC.md).
#include <Arduino.h>

#include "ble_service.h"
#include "config.h"
#include "leds.h"
#include "player.h"
#include "settings.h"
#include "wifi_upload.h"

namespace {

Player player;
WifiUpload wifi(player);
Leds leds;
BleService ble(player, wifi);
Settings settings;

#ifdef COMBOIO_SERIAL_DEBUG
void handleSerial() {
    while (Serial.available() > 0) {
        switch (Serial.read()) {
        case 'p':
            player.togglePause();
            break;
        case 'n':
            player.next();
            break;
        case 'b':
            player.prev();
            break;
        case '+':
            if (player.volume() < config::VOLUME_MAX) {
                player.setVolume(static_cast<uint8_t>(player.volume() + 1));
            }
            break;
        case '-':
            if (player.volume() > config::VOLUME_MIN) {
                player.setVolume(static_cast<uint8_t>(player.volume() - 1));
            }
            break;
        case 's':
            player.setShuffle(!player.shuffle());
            break;
        case 'r':
            player.rescan();
            break;
        default:
            break;
        }
    }
}
#endif

} // namespace

void setup() {
    // Serial is the native USB CDC (ARDUINO_USB_CDC_ON_BOOT): with no host attached
    // every write must fail fast instead of waiting. HWCDC's tx timeout defaults to
    // 100 ms (HWCDC.cpp:138) and bounds each write; 0 makes it non-blocking, and
    // nothing here waits for the port to appear.
    Serial.setTxTimeoutMs(0);
    Serial.begin(config::SERIAL_BAUD);
    rgbLedWrite(config::RGB_LED_PIN, 0, 0, 0); // keep the on-board WS2812 off
    Serial.println("Comboio de Natal - boot");
    settings.begin();
    player.begin(settings.volume(), settings.shuffle());
    leds.begin();
    ble.setLeds(settings.leds());
    ble.begin();
}

void loop() {
    // No delay(): the main loop must never block.
    player.loop();
    wifi.loop();
    leds.setSampleRate(player.sampleRate());
    leds.setEnabled(ble.leds());
    leds.setPlaying(player.isPlaying());
    ble.loop();
    settings.update(player.volume(), player.shuffle(), ble.leds());
    settings.loop();
#ifdef COMBOIO_SERIAL_DEBUG
    handleSerial();
#endif
}
