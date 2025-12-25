# C3 rund skjerm UI-node (GC9A01 + touch + UART mot C6)

## Kjøring
- Installer PlatformIO CLI (`pip install --user platformio`) om nødvendig.
- Konfigurer pinner i `config/pin_config.h` (SPI, touch, UART, BOOT). Defaults er placeholders; sjekk silkscreen/skjema.
- Bygg/flash: `pio run -t upload`
- Monitor: `pio device monitor -b 115200`

## Modes
- `TEST_MODE` i `src/main.cpp` er `true` først: venstre halvdel i PACKS-state sender `UNLOCK` én gang (for systemtest).
- Sett `TEST_MODE` til `false` for å aktivere kode + timer (30s). Koder per profil settes i `PROFILE_RAKEL/PROFILE_CHRISTIAN`.
- BOOT-knapp toggler profil og lagres i NVS.

## Tilstandsmaskin
- START: viser *_start-bakgrunn. Første touch går til PACKS.
- PACKS: viser *_pakker. Venstre/høyre halvdel er R/B. Visuell blink 60–120 ms på touch. Timeout (kode-modus): 30s -> reset til START.
- Korrekt kode -> sender `UNLOCK`, går til OPENING (viser opening.png), nedtelling 10s, deretter START.

## UART-protokoll mot C6
- Åpner Serial1 115200 8N1 på `C6_UART_TX_PIN/C6_UART_RX_PIN` (kryss til C6 GPIO17/16).
- Sender `PING` hvert 300 ms til `PONG` mottas; viser "Venter på C6..." hvis ingen link.
- `UNLOCK` sendes med én retransmit hvis ingen `ACK UNLOCK` innen 500 ms.

## Touch/GC9A01
- Display-driver: LovyanGFX `Panel_GC9A01` + LVGL flush.
- Touch-driver: enkel CST816S/D over I2C (`TOUCH_*` i pin_config). Juster `SWAP/INVERT`-flagg for orientering.

## Bilder
- Legg PNG-ene i `assets/`: `rakel_start.png`, `rakel_pakker.png`, `christian_start.png`, `christian_pakker.png`, `opening.png` (felles for begge profiler).
- Konverter til LVGL C-filer (RGB565, true color). Eksempel med `lv_img_conv` (npm):
  ```bash
  npm install -g lv_img_conv
  cd assets
  for name in rakel_start rakel_pakker christian_start christian_pakker opening; do
    lv_img_conv --format RGB565 --no-alpha --output ../src/ui/images/${name}.c ${name}.png
  done
  ```
  (juster flagg hvis du bruker en annen converter; behold filnavnene).
- Inntil konvertering er gjort brukes små farge-placholders slik at prosjektet bygger.

## Kobling (tekst)
- GND felles mellom C3-skjermkort og C6.
- UART: skjerm-TX -> C6 GPIO17 (RX), skjerm-RX -> C6 GPIO16 (TX).
- Display/touch: bruk kortets faste pinner (SPI/I2C) etter skjema.

Når hardware-pinene er bekreftet og bildene er konvertert kan du skru av `TEST_MODE` og bruke kode-modusen.
