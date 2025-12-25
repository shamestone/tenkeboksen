#include <cmath>
#include <string>
#include <vector>
#include <cstring>
#include <cctype>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

// Pin mapping for Seeed XIAO ESP32C3 (per pinout: TX=GPIO21, RX=GPIO20)
static constexpr gpio_num_t UART_RX_PIN = GPIO_NUM_20; // connect to UI TX
static constexpr gpio_num_t UART_TX_PIN = GPIO_NUM_21; // connect to UI RX
static constexpr gpio_num_t SERVO_PIN   = GPIO_NUM_2;  // PWM to SG90 signal (D0)

// Servo PWM settings
static constexpr ledc_timer_t SERVO_TIMER   = LEDC_TIMER_0;
static constexpr ledc_channel_t SERVO_CH    = LEDC_CHANNEL_0;
static constexpr ledc_timer_bit_t SERVO_RES = LEDC_TIMER_14_BIT;
static constexpr uint32_t SERVO_FREQ_HZ     = 50;      // 50 Hz (20 ms)
static constexpr uint32_t SERVO_MIN_US      = 500;     // adjust if needed
static constexpr uint32_t SERVO_MAX_US      = 2500;

// Angles (adjust to your mechanical setup)
static constexpr int LATCH_ANGLE   = 0;    // typically 0 or 90
static constexpr int UNLATCH_ANGLE = 110;  // opposite of latch (increase if you need more travel)

// Timings
static constexpr uint32_t LATCH_DETACH_DELAY_MS = 500;   // hold latch for stability before detaching
static constexpr uint32_t UNLOCK_HOLD_MS        = 10'000; // how long to stay unlocked

static const char *TAG = "servo-node";

enum class ServoOpState { Idle, UnlockActive, LatchHold };
static ServoOpState opState = ServoOpState::Idle;

static bool pwmAttached = false;
static uint64_t unlockStartMs = 0;
static uint64_t detachAtMs = 0;

uint32_t microsToDuty(uint32_t us)
{
    const uint32_t maxDuty = (1u << SERVO_RES) - 1u;
    const float dutyF = (static_cast<float>(us) / 20'000.0f) * static_cast<float>(maxDuty);
    return static_cast<uint32_t>(dutyF + 0.5f);
}

uint32_t angleToDuty(int angle)
{
    if (angle < 0) angle = 0;
    if (angle > 180) angle = 180;
    const uint32_t us = SERVO_MIN_US + ((SERVO_MAX_US - SERVO_MIN_US) * angle) / 180;
    return microsToDuty(us);
}

void attachPwmIfNeeded()
{
    if (pwmAttached) return;

    ledc_timer_config_t tcfg = {};
    tcfg.speed_mode = LEDC_LOW_SPEED_MODE;
    tcfg.timer_num = SERVO_TIMER;
    tcfg.duty_resolution = SERVO_RES;
    tcfg.freq_hz = SERVO_FREQ_HZ;
    tcfg.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&tcfg));

    ledc_channel_config_t ccfg = {};
    ccfg.gpio_num = SERVO_PIN;
    ccfg.speed_mode = LEDC_LOW_SPEED_MODE;
    ccfg.channel = SERVO_CH;
    ccfg.intr_type = LEDC_INTR_DISABLE;
    ccfg.timer_sel = SERVO_TIMER;
    ccfg.duty = 0;
    ccfg.hpoint = 0;
    ESP_ERROR_CHECK(ledc_channel_config(&ccfg));

    pwmAttached = true;
}

void detachPwm()
{
    if (!pwmAttached) return;
    ledc_stop(LEDC_LOW_SPEED_MODE, SERVO_CH, 0);
    gpio_reset_pin(SERVO_PIN);
    pwmAttached = false;
}

void moveServoTo(int angle)
{
    attachPwmIfNeeded();
    const uint32_t duty = angleToDuty(angle);
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_CH, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_CH));
}

uint64_t nowMs()
{
    return static_cast<uint64_t>(esp_timer_get_time() / 1000ULL);
}

void scheduleDetach(uint32_t delayMs)
{
    detachAtMs = nowMs() + delayMs;
    opState = ServoOpState::LatchHold;
}

void goToLatch()
{
    ESP_LOGI(TAG, "Latch");
    moveServoTo(LATCH_ANGLE);
    scheduleDetach(LATCH_DETACH_DELAY_MS);
}

void startUnlockSequence()
{
    ESP_LOGI(TAG, "Unlock sequence start");
    moveServoTo(UNLATCH_ANGLE);
    unlockStartMs = nowMs();
    detachAtMs = 0;
    opState = ServoOpState::UnlockActive;
}

void sendLine(const char *line)
{
    uart_write_bytes(UART_NUM_1, line, strlen(line));
    uart_write_bytes(UART_NUM_1, "\n", 1);
}

void handleCommand(const std::string &cmd)
{
    if (cmd == "PING") {
        sendLine("PONG");
        return;
    }
    if (cmd == "UNLOCK") {
        startUnlockSequence();
        sendLine("ACK UNLOCK");
        return;
    }
    if (cmd == "LOCK") {
        goToLatch();
        sendLine("ACK LOCK");
        return;
    }
}

void processSerial()
{
    static std::string line;
    uint8_t buf[64];
    const int len = uart_read_bytes(UART_NUM_1, buf, sizeof(buf), 0);
    if (len <= 0) return;
    for (int i = 0; i < len; ++i) {
        char c = static_cast<char>(buf[i]);
        if (c == '\r') continue;
        if (c != '\n') {
            line.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
            if (line.size() > 64) line.clear();
            continue;
        }
        // newline
        while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
        if (!line.empty()) {
            handleCommand(line);
        }
        line.clear();
    }
}

extern "C" void app_main(void)
{
    // UART setup
    uart_config_t ucfg = {};
    ucfg.baud_rate = 115200;
    ucfg.data_bits = UART_DATA_8_BITS;
    ucfg.parity = UART_PARITY_DISABLE;
    ucfg.stop_bits = UART_STOP_BITS_1;
    ucfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_1, &ucfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_1, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_1, 1024, 0, 0, nullptr, 0));

    // On boot: go to latch, hold, then detach to save power.
    goToLatch();

    while (true) {
        processSerial();

        const uint64_t now = nowMs();
        if (opState == ServoOpState::UnlockActive && (now - unlockStartMs) >= UNLOCK_HOLD_MS) {
            goToLatch();
        }
        if (opState == ServoOpState::LatchHold && detachAtMs != 0 && now >= detachAtMs) {
            detachPwm();
            opState = ServoOpState::Idle;
            detachAtMs = 0;
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

// Hardware tip: place a bulk capacitor (470–1000 uF; 100 uF if that's all you have)
// close to the servo's 5V and GND to handle current peaks.
