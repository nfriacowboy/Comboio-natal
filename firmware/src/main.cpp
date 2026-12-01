// Comboio de Natal - firmware entry point.
// Wiring of the modules only (see docs/SPEC.md).
#include <Arduino.h>

#include "ble_service.h"
#include "config.h"
#include "player.h"

namespace {

Player player;
BleService ble(player);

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
    Serial.begin(config::SERIAL_BAUD);
    rgbLedWrite(config::RGB_LED_PIN, 0, 0, 0); // keep the on-board WS2812 off
    Serial.println("Comboio de Natal - boot");
    player.begin();
    ble.begin();
}

void loop() {
    // No delay(): the main loop must never block.
    player.loop();
    ble.loop();
#ifdef COMBOIO_SERIAL_DEBUG
    handleSerial();
#endif
}
