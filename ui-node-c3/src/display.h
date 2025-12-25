#pragma once

#include <LovyanGFX.hpp>
#include "pin_config.h"

class LGFX : public lgfx::LGFX_Device {
public:
    LGFX()
    {
        { // SPI bus
            auto cfg = _bus_instance.config();
            cfg.spi_host = SPI2_HOST;
            cfg.spi_mode = 0;
            cfg.freq_write = 40 * 1000 * 1000; // 40 MHz
            cfg.freq_read = 20 * 1000 * 1000;
            cfg.spi_3wire = false;
            cfg.use_lock = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk = DISP_SCLK;
            cfg.pin_mosi = DISP_MOSI;
            cfg.pin_miso = DISP_MISO;
            cfg.pin_dc   = DISP_DC;
            _bus_instance.config(cfg);
            _panel_instance.setBus(&_bus_instance);
        }

        { // Panel
            auto cfg = _panel_instance.config();
            cfg.pin_cs = DISP_CS;
            cfg.pin_rst = DISP_RST;
            cfg.pin_busy = -1;
            cfg.panel_width  = SCREEN_WIDTH;
            cfg.panel_height = SCREEN_HEIGHT;
            cfg.memory_width  = SCREEN_WIDTH;
            cfg.memory_height = SCREEN_HEIGHT;
            cfg.offset_rotation = 0;
            cfg.offset_x = 0;
            cfg.offset_y = 0;
            cfg.invert = true;      // GC9A01 typically needs color invert
            cfg.readable = false;
            cfg.dummy_read_pixel = 8;
            cfg.dummy_read_bits = 1;
            cfg.bus_shared = true;
            _panel_instance.config(cfg);
        }

        { // Backlight
            auto cfg = _light_instance.config();
            cfg.pin_bl = DISP_BL;
            cfg.invert = false;
            cfg.freq = 5000;
            cfg.pwm_channel = 1;
            _light_instance.config(cfg);
            _panel_instance.setLight(&_light_instance);
        }

        setPanel(&_panel_instance);
    }

private:
    lgfx::Panel_GC9A01 _panel_instance;
    lgfx::Bus_SPI _bus_instance;
    lgfx::Light_PWM _light_instance;
};

inline LGFX display;
