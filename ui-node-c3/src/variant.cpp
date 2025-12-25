#include <Arduino.h>
#include "pin_config.h"

// Runs before `setup()` on Arduino-ESP32.
// Some boards need the backlight pin asserted very early (especially on battery power-up),
// otherwise the display can stay dark until a hardware button is pressed.
extern "C" void initVariant()
{
    pinMode(DISP_BL, OUTPUT);
    digitalWrite(DISP_BL, HIGH);
}

