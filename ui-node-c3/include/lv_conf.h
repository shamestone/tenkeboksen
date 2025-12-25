#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

// Basic display configuration
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0
#define LV_HOR_RES_MAX 240
#define LV_VER_RES_MAX 240

#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE <Arduino.h>
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_18 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_USE_PERF_MONITOR 0
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN

#define LV_USE_IMG 1
#define LV_IMG_CACHE_DEF_SIZE 4

#define LV_USE_FILESYSTEM 0

#define LV_USE_USER_DATA 1

#endif // LV_CONF_H
