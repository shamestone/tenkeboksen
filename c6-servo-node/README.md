# C6 servo-node (XIAO ESP32C6 + SG90)

## Kjøring
- Installer PlatformIO CLI (`pip install --user platformio`) hvis `pio` ikke finnes.
- Bygg/flash: `pio run -t upload`
- Seriell monitor: `pio device monitor -b 115200`

## Oppførsel
- Boot: går til `LATCH_ANGLE`, holder 500 ms, detacher PWM for å spare strøm.
- Kommandoer (UART 115200 8N1 på GPIO17 RX / GPIO16 TX):
  - `PING` -> svar `PONG`
  - `UNLOCK` -> attach PWM, gå til `UNLATCH_ANGLE`, hold 10 s, tilbake til latch, detacher etter 500 ms, svar `ACK UNLOCK`
  - `LOCK` -> gå til latch, hold 500 ms, detacher, svar `ACK LOCK`
- Nye `UNLOCK`-kommandoer under unlock-reise restartes 10s-timeren (forleng åpningen).

## Pinner
- Servo signal: GPIO2
- UART RX/TX: GPIO17/16
- Servo-forsyning: 5.0–5.1 V (ikke fra 3V3). Felles GND med UI-node.
- Anbefaling: sett en elektrolytt 470–1000 µF (100 µF om det er det du har) nær servoens 5V/GND for å ta toppstrømmer.

Juster `LATCH_ANGLE`/`UNLATCH_ANGLE` og PWM-pulsgrenser i `src/main.cpp` etter mekanikk/servo.
