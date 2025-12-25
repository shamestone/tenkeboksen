#pragma once

// Update these pin assignments to match your specific round GC9A01 C3 board wiring.
// The defaults are common on several ESP32-C3 1.28" round display modules but
// double-check your schematic/silkscreen.

// Display (SPI) per ESPHome config for samme kort (GC9A01A)
constexpr int DISP_SCLK = 6;
constexpr int DISP_MOSI = 7;
constexpr int DISP_MISO = -1;  // GC9A01 usually writes nothing; keep -1
constexpr int DISP_DC   = 2;
constexpr int DISP_CS   = 10;
constexpr int DISP_RST  = -1;  // not used in ESPHome snippet
constexpr int DISP_BL   = 3;   // backlight enable

// Touch (CST816D per pinout). INT on GPIO0 is a boot strap; leave INT/RST disabled to avoid boot issues.
constexpr int TOUCH_SDA      = 4;
constexpr int TOUCH_SCL      = 5;
constexpr int TOUCH_INT      = 0;  // TP_INT (active-low, open-drain)
constexpr int TOUCH_RST      = 1;  // reset line to reinit touch at boot
constexpr uint8_t TOUCH_I2C_ADDR = 0x15;
constexpr bool TOUCH_SWAP_XY = false;
constexpr bool TOUCH_INVERT_X = false;
constexpr bool TOUCH_INVERT_Y = false;

// UART to servo-node (both boards are XIAO ESP32C3)
// Screen TX -> Servo RX, Screen RX -> Servo TX
constexpr int C6_UART_RX_PIN = 20; // screen RX  (connect to servo TX / GPIO21)
constexpr int C6_UART_TX_PIN = 21; // screen TX  (connect to servo RX / GPIO20)

// Boot/profile toggle button
constexpr int BOOT_BUTTON_PIN = 9; // on many C3 boards this is the BOOT key (input-only, pulldown to press)

// LVGL display geometry (matches GC9A01 240x240)
constexpr int SCREEN_WIDTH  = 240;
constexpr int SCREEN_HEIGHT = 240;
