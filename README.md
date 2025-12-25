# tenkeboksen

To noder (PlatformIO):
- `c6-servo-node/` (XIAO ESP32C6) – mottar UART-kommandoer og styrer SG90.
- `ui-node-c3/` (ESP32-C3 rund GC9A01) – LVGL UI + touch, sender UART til C6.

## UART mellom noder
- UI TX -> C6 GPIO17 (RX)
- UI RX -> C6 GPIO16 (TX)
- GND felles

## Bygg/flash
Installer PlatformIO CLI:
- `brew install pipx`
- `pipx install platformio`
- sørg for at `~/.local/bin` er i `PATH`

C6:
- `cd c6-servo-node && pio run -t upload && pio device monitor -b 115200`

C3:
- oppdater pinner i `ui-node-c3/config/pin_config.h` til ditt skjermkort
- `cd ui-node-c3 && pio run -t upload && pio device monitor -b 115200`
