# SPEC — binding technical decisions

## Repository layout
```
firmware/                 PlatformIO project
  platformio.ini
  include/config.h        pins, constants, UUIDs
  include/secrets.example.h  public placeholders; config.h #errors without secrets.h
                            and static_asserts that the placeholders were changed
  src/main.cpp            wiring of modules only
  src/player.{h,cpp}      SD + ESP32-audioI2S + playlist glue
  src/ble_service.{h,cpp} NimBLE server
  src/leds.{h,cpp}        sample tap -> analysis task -> PWM
  src/wifi_upload.{h,cpp} NVS credentials, Wi-Fi on/off, HTTP upload endpoint
  lib/protocol/           command parser + STATUS JSON builder   (pure C++)
  lib/playlist/           track list, next/prev, shuffle          (pure C++)
  lib/bands/              band-energy analysis + normalisation    (pure C++)
  test/test_protocol/ test/test_playlist/ test/test_bands/        (Unity, env native)
web/
  public/index.html       single file, inline JS+CSS (Web Bluetooth UI)
  public/manifest.webmanifest, icon
  server/                 Node 22 upload relay (/api/upload + WebSocket), with tests
  nginx/default.conf
  Dockerfile(s), docker-compose.yml
docs/                     PLAN, SPEC, ANALISE, LIGACOES (wiring), CARTAO_SD
```

## Hardware
- Board: ESP32-S3 DevKitC-1 **N8R2** (8 MB flash, 2 MB quad-SPI PSRAM), console on the
  native USB port (USB Serial/JTAG `303a:1001`, e.g. /dev/ttyACM0 on Linux). On-board RGB LED on GPIO 48
  (unused; keep it off).
- Pins: I2S BCLK 5, LRC 6, DOUT 7 · SD (SPI) CS 10, MOSI 11, SCK 12, MISO 13 ·
  LEDs bass 15 (red), mid 16 (green), treble 17 (blue), peak 18 (optional).
- LED polarity is not known yet: `LED_COMMON_ANODE` (0/1) in config.h inverts PWM duty.

## Firmware toolchain
- PlatformIO env `esp32s3`: board `esp32-s3-devkitc-1`, framework arduino with
  **Arduino-ESP32 core 3.x**. The stock `espressif32` platform ships core 2.x, so use the
  pioarduino platform release (pin an exact release URL/tag, not `stable`). Pinned:
  pioarduino `55.03.313` (Arduino core 3.3.13, ESP-IDF 5.5.6). Do not move to core 4.x
  (pioarduino 61.x) without a decision.
- 8 MB flash, partition table `default_8MB.csv`, PSRAM enabled
  (`board_build.arduino.memory_type = qio_qspi`, `-DBOARD_HAS_PSRAM`), USB CDC not
  required (UART bridge).
- Libraries, pinned to exact versions in `lib_deps`: schreibfaul1/ESP32-audioI2S 4.0.1,
  h2zero/NimBLE-Arduino 2.5.2, and an FFT lib only if `lib/bands` does not implement its own
  (preferred: Goertzel or a small fixed-size FFT in pure C++ so it is testable natively).
  Upload endpoint: the core's `WebServer` (no extra dependency).
- Env `native`: `platform = native`, Unity, builds only `lib/` + `test/`.

## Behaviour
- Boot: mount SD, scan `/natal` for `*.mp3` (case-insensitive, sorted by name, max 200
  tracks, names up to 63 chars), start BLE advertising, play track 0. Wi-Fi stays off.
  No SD or no tracks: keep running, STATUS shows `"i":-1,"t":""`, BLE still works.
- Volume 0–21 (library scale), default 10, persisted in NVS together with shuffle and
  LEDs on/off.
- End of track -> next (shuffle-aware, wraps around). `PREV` at track 0 wraps to last.
  ESP32-audioI2S 4.0.1 has no weak `audio_eof_mp3`: end of track arrives through
  `Audio::audio_info_callback` with `msg.e == evt_eof`; the callback only sets a flag.
- A track that fails to open or decode is skipped. After one full pass of the list with
  only failures the player stops (paused) and STATUS carries `"err":"decode"` instead of
  cycling forever.
- Shuffle: random order without repeating a track until all have played.
  With shuffle saved ON, boot starts on a random track (not track 0).
- LEDs: tap the decoded PCM via the library's weak hook
  `audio_process_raw_samples(int32_t* outBuff, int16_t validSamples)` (pre-volume, so the
  LEDs do not depend on the volume setting). Do not use the library's `evt_spectrum`/`evt_vu`;
  the analysis is our own in `lib/bands` so it is testable natively. Copy 512-sample mono blocks to a queue, and
  analyse them in a FreeRTOS task pinned to core 0 at priority 1. ESP32-audioI2S 4.0.1 runs
  its own audio task (priority 2, core 0 by default, the hook runs inside it), so analysis
  stays below audio; the Arduino loop is on core 1. Bands: bass
  20–250 Hz, mid 250–2000 Hz, treble 2–8 kHz. Normalise each band against a moving
  average with decay, map to 8-bit PWM with `ledcAttach`/`ledcWrite`. Peak LED flashes
  on bass onsets. `LEDS:OFF` forces all off. Paused -> LEDs fade to off.

## Volume
- Volume stays the user level 0–21: NVS, `VOL:n` (0–21), STATUS `v` and the web page
  are unchanged.
- 0 is mute. Levels 1–21 are linear in dB between `config::VOLUME_MIN_DB`
  (`-20.0f`, level 1) and `config::VOLUME_MAX_DB` (`0.0f`, level 21), i.e.
  `(VOLUME_MAX_DB - VOLUME_MIN_DB) / 20` dB per level.
- Level 21 is exactly today's maximum, never louder. ESP32-audioI2S 4.0.1 keeps 21
  steps; the stock curve `-112t³ + 172t² - 60` and the linear curve both reach
  `t = 1` -> 0 dB -> sample gain `10^(0/20) = 1.0`. The maximum cannot be raised above
  0 dB: `calculateVolumeLimits()` clamps the curve to [-60, 0] dB, so more loudness has
  to come from the hardware. `config.h` asserts this at compile time.
- Applied with `Audio::setVolumeCurve` (the `curve` argument of
  `setVolume(vol, curve)` is obsolete in 4.0.1 and ignored). The library derives
  `t = cur_volume / volume_steps`, calls the curve for `t > 0`, clamps the result to
  -60…0 dB and uses `powf(10, dB/20)` as the sample gain; `t = 0` is real silence.
- The mapping is pure in `lib/volume` (no Arduino includes): `levelToDb`,
  `levelToGain` and `curveDb` (the `setVolumeCurve` form of the same mapping). It is a
  parameter of `VOLUME_MIN_DB`, not a hard-coded curve. Out-of-range levels clamp;
  below level 1 the dB falls from the library's -60 dB floor to `VOLUME_MIN_DB`, so the
  library's fade ramps in from silence instead of jumping to full level.

## Serial console
- The firmware console is the **native USB port** (ESP32-S3 USB Serial/JTAG, Espressif
  `303a:1001`, e.g. `/dev/ttyACM0` on Linux): `-DARDUINO_USB_CDC_ON_BOOT=1` makes `Serial` the core's
  `HWCDCSerial`. The UART-bridge USB-C port no longer carries the log.
- The player runs on batteries with no USB host, so the console must never block or delay
  audio, and boot never waits for it: no `while (!Serial)`. `setup()` calls
  `Serial.setTxTimeoutMs(0)` before `Serial.begin()` (HWCDC's TX timeout defaults to
  100 ms, `HWCDC.cpp:138`, and bounds every write), so writes without a host return at
  once and data is dropped instead of waiting. The core's `app_main()` also calls
  `Serial.begin()` at boot when CDC-on-boot is set (`main.cpp:113`).

## Beat detection (peak LED)
- The peak LED has its own detector; the bass/mid/treble levels and their bands are
  unchanged. `Energies` gains a `beat` band: bins 40–500 Hz (kick, bass line, low toms,
  piano left hand), because Christmas songs often have a weak kick.
- `bands::BeatDetector` (pure, `lib/bands`): a true EMA of the beat energy with a ~1 s
  time constant expressed in blocks from `kBlock / sampleRate`, so it holds at 22050,
  44100 and 48000 Hz. A beat is energy > `mean * 1.5` **and** energy > the previous
  block's energy (rising edge) **and** energy > the noise floor (10) **and** at least
  170 ms since the last beat. The old peak-hold onset in `Normaliser` is not used by the
  firmware.
- Peak LED: full for `config::LED_PEAK_HOLD_MS` (120 ms), then a fade of about
  `config::LED_PEAK_FADE_MS` (100 ms) with `bands::fade`, through the same PWM and
  polarity inversion as the band LEDs.
- Diagnostics, every 10 s from the LED task only (never from the audio hook):
  `[leds] onsets=N beatMean=<x> beat=<y> sr=<hz>`, counters reset on each line. The
  hook only copies and enqueues blocks; all counters live in the analysis task, so
  nothing is shared with the audio side but the queue, and the line goes out over the
  non-blocking native CDC.

## BLE protocol
Device name `Comboio-Natal`. Re-advertise after disconnect. Security: bonding + MITM +
secure connections, static 6-digit passkey `BLE_PASSKEY` (`uint32_t`) from secrets.h (display-only IO
capability). All characteristics below require an encrypted, authenticated link.

| Item | UUID | Properties |
| --- | --- | --- |
| Service | f5d4320f-2e2d-456a-b948-2f860416cece | |
| CMD | 55fe7a8f-3225-404b-9042-4785388dbf4d | write |
| WIFICFG | 74b8320a-8ccf-4577-a11b-d74ba4986c50 | write only, never readable |
| STATUS | 9ff0d689-cdc0-4289-b1ed-0b12edd49ed8 | notify, read |
| LIST | d51867ce-93ff-445b-9425-d51a0d7f4550 | notify |

CMD is ASCII, case-sensitive, no terminator needed (trailing `\r`/`\n` tolerated):
`PLAY`, `PAUSE`, `NEXT`, `PREV`, `VOL:n` (0–21), `PLAYIDX:n`, `LIST`, `LEDS:ON|OFF`,
`SHUFFLE:ON|OFF`, `WIFI:ON|OFF`, `SPACE`. Invalid or out-of-range commands are ignored
and reported as `"err":"<short reason>"` in the next STATUS.
While Wi-Fi is on (`wifi` 1 or 2) playback is paused and `PLAY`, `NEXT`, `PREV` and
`PLAYIDX:n` are refused with `"err":"wifi"`; the other commands keep working.

STATUS `err` values (sent once, in the STATUS after the event):

| `err` | Meaning |
| --- | --- |
| `unknown` | command not recognised |
| `format` | malformed argument (`VOL:`, `VOL:1a`, `LEDS:on`, ...) |
| `range` | number out of range (`VOL:22`, `PLAYIDX` beyond the track count) |
| `wificfg` | WIFICFG payload invalid (separator, SSID/password length, NUL) |
| `nocfg` | `WIFI:ON` without stored Wi-Fi credentials |
| `wifi` | Wi-Fi connect timeout (15 s) or link lost; or a playback command while Wi-Fi is on |
| `decode` | one full pass of the list without any playable track; player stopped |

WIFICFG payload: `SSID\nPASSWORD` (SSID 1–32 bytes, password 0 or 8–63 bytes). Stored in
NVS namespace `wifi`. Never logged, never sent back. After consuming a WIFICFG write, overwrite the
characteristic value with zeros of the same length before clearing it, and wipe every
temporary copy.

STATUS: compact JSON, sent on every state change and after every command:
`{"i":3,"t":"Jingle Bells.mp3","p":1,"v":12,"leds":1,"sh":0,"wifi":0,"free":1234567890}`
- `i` track index (-1 none), `t` file name, `p` 1 playing / 0 paused, `v` volume,
  `leds`, `sh` shuffle, `wifi` 0 off / 1 connecting / 2 connected, `free` bytes free on
  the card (number, may exceed 32 bits).
- When `wifi` is 2 add `"ip":"a.b.c.d"`. Optional `"err"`.
- Must fit the negotiated MTU: request MTU 247; if the JSON is longer than MTU-3,
  truncate `t` (never emit invalid JSON). Escape `"` and `\` in names.

LIST: on `LIST`, one notification per track `idx|name`, then `END`. Paced from the main
loop (not from the callback) so notifications are not dropped.

## Wi-Fi and upload
- `WIFI:ON`: pause playback, connect in station mode with the NVS credentials
  (15 s timeout -> `wifi:0` + `"err":"wifi"`), start the HTTP server on port 80.
- `POST /upload` multipart, one file field `file`. Accept only `.mp3` names made of
  `[A-Za-z0-9_.-]`, max 63 chars; anything else -> 400. Header `X-Upload-Token` must
  equal `UPLOAD_TOKEN` from secrets.h (non-empty, enforced at compile time), else 401. Check free space
  (Content-Length + 5 MB margin) before writing -> 507. Write to `/natal/<name>.part`
  and rename on success; delete the partial file on failure. Reply JSON
  `{"ok":true,"name":"...","bytes":n}`. `GET /health` -> `{"ok":true,"free":n}`.
- Upload error replies, all `{"ok":false,"error":"<code>"}` with `Content-Type:
  application/json`:

  | HTTP | `error` | When |
  | --- | --- | --- |
  | 400 | `name` | file name fails the name rule (`lib/protocol` `isValidUploadName`) |
  | 400 | `body` | request without a usable `file` part |
  | 401 | `token` | `X-Upload-Token` missing or wrong (constant-time compare) |
  | 409 | `exists` | `/natal/<name>` already exists |
  | 409 | `busy` | another upload is in progress |
  | 411 | `length` | no `Content-Length` |
  | 507 | `space` | `Content-Length` + 5 MB > cached free space |
  | 500 | `open` / `write` / `rename` | SD error; the `.part` file is removed |
  | 404 | `notfound` | any other path |
- `WIFI:OFF` while an upload is running takes effect when that upload ends or times out
  (the HTTP server task handles one request at a time); BLE keeps working meanwhile.
- `WIFI:OFF` or 5 minutes without HTTP activity: stop server, Wi-Fi off, rescan
  `/natal`, notify LIST + STATUS, stay paused.
- Free space: `SD.totalBytes() - SD.usedBytes()`. `usedBytes()` walks the FAT, so the value
  is cached and refreshed only in `begin()`, `rescan()` and after an upload.

## Web page (`web/public/index.html`)
Single file, inline CSS/JS, no build step, no external requests. Portuguese UI, mobile
first (Chrome on Android), Christmas look. Connect button ->
`navigator.bluetooth.requestDevice({filters:[{name:'Comboio-Natal'}],
optionalServices:[SERVICE]})`; subscribe STATUS and LIST; send `LIST`. Shows connection
state, current track, prev / play-pause / next, volume slider (debounced `VOL:n`),
clickable track list (`PLAYIDX:n`), LEDs and shuffle switches, free space. Auto-reconnect
on `gattserverdisconnected`. Settings screen: SSID + password sent once to WIFICFG and
then cleared from the DOM; never stored. Upload flow: pick `.mp3` -> `SPACE` -> block if
size + 5 MB > free -> `WIFI:ON` -> wait for `ip` in STATUS -> `POST /api/upload`
(multipart: `file`, `ip`) -> progress via WebSocket `/api/ws` -> `WIFI:OFF`. Shows a
clear message when Web Bluetooth is unavailable (iPhone, non-HTTPS). PWA manifest.

## Upload relay (`web/server`)
Node 22, minimal dependencies (`ws`, `busboy`); tests with `node --test`.
- `POST /api/upload`: streams the file to `http://<ip>/upload` without buffering it all
  in memory, forwarding `X-Upload-Token` from env `UPLOAD_TOKEN`. `ip` must be a private
  IPv4 address (10/8, 172.16/12, 192.168/16) — reject anything else with 400 (SSRF
  guard). Max size from env `MAX_UPLOAD_MB` (default 50) -> 413. Only `.mp3`.
- WebSocket `/api/ws?id=<uploadId>`: `{"type":"progress","sent":n,"total":n}`, then
  `{"type":"done"}` or `{"type":"error","message":"..."}`.
- `GET /api/health`.

## Hosting
`docker-compose.yml`: nginx (static `public/`, proxies `/api/` incl. WebSocket upgrade to
the relay) bound to `127.0.0.1:8098`; HTTPS is provided by the host's Tailscale
(`tailscale serve --bg 8098`), documented in the README, not run by compose. Containers
run as non-root, read-only root filesystem where practical, images pinned by tag. The
relay must reach the ESP32 on the home LAN.

## Published images and deploy
- Registry GHCR, public packages: `ghcr.io/nfriacowboy/comboio-natal-web` (nginx +
  static page, context `web/`, `web/nginx/Dockerfile`) and
  `ghcr.io/nfriacowboy/comboio-natal-relay` (context `web/server`). Existing
  Dockerfiles and contexts, not weakened.
- Images hold code only: no secrets, no `.env` files, no `.git`. Secrets reach the relay
  at runtime through `env_file: ./relay.env`.
- `.github/workflows/images.yml`: on push to `develop` and `main`, tags `v*` and
  `workflow_dispatch`; never on `pull_request`. Top-level `permissions: contents: read`;
  the publishing job adds `packages: write` only. `runs-on: ubuntu-latest`. Third-party
  actions pinned by full commit SHA with a version comment (`actions/checkout` >= 7.0.1,
  SHA-256 repo). Login to ghcr.io with `GITHUB_TOKEN` only, no new secrets. Tags: branch
  name, `sha-<short>`, and on `v*` the version plus `latest`. OCI labels including
  `org.opencontainers.image.source=https://github.com/nfriacowboy/comboio-natal`,
  revision and licenses. Platforms `linux/amd64` and `linux/arm64`. Each image is
  scanned with trivy (HIGH,CRITICAL, fails the job) before it is pushed.
- `deploy/docker-compose.yml`: same hardening as the root compose (read-only, tmpfs,
  `cap_drop: ALL`, `no-new-privileges`, non-root, healthchecks, limits, web on
  `127.0.0.1:8098`), `image:` from GHCR with tag `${COMBOIO_TAG:-develop}`, no `build:`,
  and the relay's `env_file: ./relay.env` required (compose fails if it is missing).
  The deploy host runs `docker compose pull && docker compose up -d`; HTTPS through
  `tailscale serve --bg 8098`, documented only. The relay must reach the ESP32 on the
  home LAN.

## Hardening (slice 8)
- **Firmware secrets.** `config.h` includes `secrets.h`; when it is missing the build stops
  with `#error` explaining how to create it from `secrets.example.h`. The example file is
  used only when `COMBOIO_ALLOW_EXAMPLE_SECRETS` is defined, which only
  `[env:esp32s3-ci]` (extends `esp32s3`, used by CI and the git hooks) does; that env is
  never the default and refuses to upload. Outside it, the build fails if `BLE_PASSKEY` is
  `123456` or `UPLOAD_TOKEN` is empty or `"change-me"`.
- **Relay target pinning.** Env `ESP_ALLOWED_CIDR` (required; an RFC 1918 IPv4 network no
  wider than /16, e.g. `192.168.1.0/24`) and optional `ESP_IP` (exact address, must lie
  inside the CIDR; when set, it is the only accepted target). The relay exits at start-up
  with a clear message if `ESP_ALLOWED_CIDR` is missing or invalid. A client `ip` outside
  the allowed range is rejected with 400 before any connection is opened, so
  `X-Upload-Token` is only ever sent to an allowed address.
- **Same-origin uploads.** `POST /api/upload` and the `/api/ws` upgrade are accepted only
  when `Sec-Fetch-Site: same-origin`, or when `Origin` exactly equals (scheme, host, port)
  one of the comma-separated `ALLOWED_ORIGINS` (e.g.
  `https://<host>.<tailnet>.ts.net:<port>`). Missing headers, a foreign origin, `null` and
  `Sec-Fetch-Site` other than `same-origin` without a listed origin -> 403, before the body
  is read or the socket is upgraded. nginx passes `Origin` and `Sec-Fetch-Site` through
  unchanged.
