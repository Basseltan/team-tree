# Team-Tree

3D-printed Christmas tree with 15 WS2812B LEDs (144 LEDs/m strip) driven by an
ESP32-C3 Super Mini.
All trees subscribe to the same retained MQTT message (EMQX Cloud Serverless),
so they always show the same colours and animations - in lock-step, thanks to
NTP-synced, time-based effects.

## Wiring

| ESP32-C3 Super Mini | WS2812B strip |
|---|---|
| 5V | 5V (+ 470-1000 µF capacitor across 5V/GND) |
| GND | GND |
| GPIO10 | DIN via ~330 Ω resistor |

The data line runs at 3.3 V, which is usually fine for short wires. If the
first LED flickers, power only that LED through a 1N4148 diode (~4.3 V) so
3.3 V is a valid "high" level for it.

## Setup

1. `cp include/secrets.example.h include/secrets.h` and fill in the broker
   address and the `tree` user credentials.
2. `pio run -e team-tree -t upload` - this USB build stores the broker
   credentials in the tree's NVS (namespace `broker`, kept on factory reset).
3. Connect to the WiFi `Team-Tree-xxxx` and configure WiFi (and optionally the
   tree's name / MQTT settings) in the captive portal. The last LED blinks
   blue while the portal is open.

## BOOT button

| Press | Action |
|---|---|
| short | LEDs on/off (local only) |
| hold 2-5 s | open config portal (e.g. to change WiFi) |
| hold >= 5 s | factory reset (WiFi, name, last state; broker credentials stay) |

## MQTT topics

| Topic | Direction | Retained | Payload |
|---|---|---|---|
| `team-tree/state` | app -> trees | yes | see below |
| `team-tree/status/<id>` | tree -> | yes (LWT `online:false`) | `{"online":true,"name":"...","fw":"1.0.0","rssi":-60,...}` |
| `team-tree/ota` | admin -> trees | yes | `{"version":"1.0.1","url":"https://.../firmware.bin","sha256":"..."}` |

State payload:

```json
{"mode":"twinkle","colors":["#ff0000","#ffffff"],"speed":5,"brightness":80,"by":"Anna"}
```

- `mode`: `off`, `solid`, `breathe`, `fade`, `rainbow`, `chase`, `twinkle`,
  `candle`
- `colors`: 1-6 hex colours (ignored by `rainbow`)
- `speed`: 1-10, `brightness`: 0-100

Colours are perceptual, i.e. they look on the LEDs like they look on screen:
the firmware applies gamma 2.8 per channel (like WLED), scales the
brightness in 16 bit and dithers back to 8 bit at 200 fps
([src/LedOutput.cpp](src/LedOutput.cpp)), so dim fades stay smooth.

## Web app (smartphone remote)

[web/](web/) is a dependency-free PWA (plain HTML/JS, mqtt.js 5.10.1 vendored in web/vendor/, MIT). It
connects as user `remote` via MQTT over WebSocket (`wss://...:8084/mqtt`),
publishes the retained state and lists all trees from their status topics.
The preview uses a JS port of the effects ([web/effects.js](web/effects.js)) and
the same epoch time, so it runs in sync with the real trees - keep it in sync
with [src/Effects.cpp](src/Effects.cpp).

- The password is not in the code; each user enters it once (stored in the
  browser's localStorage).
- The app disconnects 15 s after going to the background to save session
  minutes on the free broker tier.
- Local test: open `web/index.html` directly in a browser.
- Hosting: any static HTTPS host, e.g. GitHub Pages (publish the `web/` folder).
  HTTPS is required for "Add to home screen" and the offline cache.

## OTA update

OTA images are public GitHub release assets, so they are built without
credentials (env `team-tree-release`, `-DTREE_RELEASE_BUILD`). Trees use the
credentials stored in NVS by their USB build - **every tree must have been
flashed via USB with >= 1.2.5 once** before it receives an OTA image.

1. Bump `FW_VERSION` in [include/Config.h](include/Config.h), commit and push.
2. `powershell -ExecutionPolicy Bypass -File scripts\release.ps1 -Publish`
   builds the image, checks that it doesn't contain the broker password,
   creates the GitHub release `v<version>` and prints the OTA message.
   Without `-Publish` it only builds and prints.
3. Publish that message **as `admin`**, retained, on `team-tree/ota`. Each tree
   with a different version downloads the image, verifies the SHA-256 and
   restarts; the LEDs show a green progress bar meanwhile. Trees that are
   offline update when they come back. A failed version is not retried until
   the next reboot.

Broker ACL (EMQX, whitelist via an "All Users" rule `#` deny):

| User | Rules |
|---|---|
| `tree` | publish `team-tree/status/#`, subscribe `team-tree/state`, `team-tree/ota` |
| `remote` | subscribe `team-tree/status/#`, publish+subscribe `team-tree/state` |
| `admin` | publish+subscribe `team-tree/status/#`, `team-tree/state`, publish `team-tree/ota` |
