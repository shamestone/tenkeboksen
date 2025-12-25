#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <utility>
#include <CST816S.h>
#include "pin_config.h"

struct TouchPoint {
    bool touched = false;
    uint16_t x = 0;
    uint16_t y = 0;
};

class TouchController {
public:
    TouchController() : touch(TOUCH_SDA, TOUCH_SCL, TOUCH_RST, TOUCH_INT) {}

    bool begin()
    {
        if (TOUCH_SDA < 0 || TOUCH_SCL < 0) return false;
        if (TOUCH_RST < 0 || TOUCH_INT < 0) return false;

        // Library does its own reset + Wire.begin(). We set pull-up and I2C speed afterwards.
        touch.begin(CHANGE);              // tolerate different edge polarities
        pinMode(TOUCH_INT, INPUT_PULLUP); // CST816x INT is typically open-drain
        Wire.setClock(400000);

        // Keep controller awake for responsiveness (costs a little current).
        touch.disable_auto_sleep();
        touch.set_auto_sleep_time(255);

        pressed = false;
        lastX = SCREEN_WIDTH / 2;
        lastY = SCREEN_HEIGHT / 2;
        lastPollMs = 0;
        return true;
    }

    bool read(TouchPoint &p)
    {
        bool updated = false;

        // Prefer IRQ-driven updates via library.
        if (touch.available()) {
            updated = applySample(touch.data.points, touch.data.event, touch.data.x, touch.data.y);
        } else {
            // Fallback: poll raw registers ~66 Hz so touch still works even if IRQ edge/pull-up is marginal.
            const uint32_t now = millis();
            if ((now - lastPollMs) >= 15) {
                lastPollMs = now;
                RawSample s;
                if (readRaw(s) || (delay(2), readRaw(s))) {
                    updated = applySample(s.points, s.event, s.x, s.y);
                }
            }
        }

        (void)updated;
        p.touched = pressed;
        if (pressed) {
            p.x = lastX;
            p.y = lastY;
        }
        return pressed;
    }

private:
    struct RawSample {
        uint8_t gesture = 0;
        uint8_t points = 0;
        uint8_t event = 0;
        int x = 0;
        int y = 0;
    };

    static bool i2cRead(uint8_t reg, uint8_t *buf, size_t n, bool repeatedStart)
    {
        Wire.beginTransmission(TOUCH_I2C_ADDR);
        Wire.write(reg);
        if (Wire.endTransmission(!repeatedStart) != 0) return false;
        const int got = Wire.requestFrom(static_cast<int>(TOUCH_I2C_ADDR), static_cast<int>(n));
        if (got != static_cast<int>(n)) return false;
        for (size_t i = 0; i < n; ++i) {
            buf[i] = Wire.read();
        }
        return true;
    }

    static bool readRaw(RawSample &out)
    {
        uint8_t data[6] = {0};
        if (!i2cRead(0x01, data, sizeof(data), true) && !i2cRead(0x01, data, sizeof(data), false)) {
            return false;
        }

        out.gesture = data[0];
        out.points = data[1];
        out.event = data[2] >> 6;
        out.x = ((data[2] & 0x0F) << 8) | data[3];
        out.y = ((data[4] & 0x0F) << 8) | data[5];
        return true;
    }

    bool applySample(uint8_t points, uint8_t event, int x, int y)
    {
        // event: 0=Down, 1=Up, 2=Contact (per CST816S lib)
        if (points == 0 || event == 1) {
            pressed = false;
            return true;
        }

        // Filter: only start a new touch on a real "Down" event.
        if (!pressed && event != 0) {
            return false;
        }

        if (TOUCH_SWAP_XY) {
            std::swap(x, y);
        }
        if (TOUCH_INVERT_X) {
            x = SCREEN_WIDTH - 1 - x;
        }
        if (TOUCH_INVERT_Y) {
            y = SCREEN_HEIGHT - 1 - y;
        }

        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (x >= SCREEN_WIDTH) x = SCREEN_WIDTH - 1;
        if (y >= SCREEN_HEIGHT) y = SCREEN_HEIGHT - 1;

        pressed = true;
        lastX = static_cast<uint16_t>(x);
        lastY = static_cast<uint16_t>(y);
        return true;
    }

    CST816S touch;
    bool pressed = false;
    uint16_t lastX = 0;
    uint16_t lastY = 0;
    uint32_t lastPollMs = 0;
};
