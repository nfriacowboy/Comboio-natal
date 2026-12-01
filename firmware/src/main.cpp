// Comboio de Natal - firmware entry point.
// Wiring of the modules only (see docs/SPEC.md); modules arrive in later slices.
#include <Arduino.h>

#include "config.h"

void setup() {
    Serial.begin(config::SERIAL_BAUD);
    rgbLedWrite(config::RGB_LED_PIN, 0, 0, 0); // keep the on-board WS2812 off
    Serial.println("Comboio de Natal - boot");
}

void loop() {
    // No delay(): the main loop must never block.
}
