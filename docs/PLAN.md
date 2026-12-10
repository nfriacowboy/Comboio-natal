# PLAN — slices

One opencode session per slice. Each task ends with a commit and a green
`pio run -e esp32s3` + `pio test -e native` (or `npm test` for the relay).

## Slice 1 — Player (analysis step 1)
1.1 PlatformIO project per SPEC (envs `esp32s3`, `native`), `config.h`,
    `secrets.example.h`, empty `main.cpp` that builds.
1.2 `lib/playlist` + tests: add/sort/cap, next/prev with wrap, shuffle without repeats,
    select by index, empty list.
1.3 `src/player`: mount SD, scan `/natal`, ESP32-audioI2S on pins 5/6/7, play/pause,
    volume, end-of-track -> next, free space. Serial log of state changes.
    Acceptance: builds; with SD + amp attached, plays `/natal` in order.

## Slice 2 — BLE (step 2)
2.1 `lib/protocol` + tests: parse every CMD (valid, invalid, range, trailing CR/LF),
    parse WIFICFG, build STATUS JSON (escaping, truncation to a byte budget, 64-bit
    free), build LIST lines.
2.2 `src/ble_service`: NimBLE server per SPEC (UUIDs, security, MTU, re-advertise);
    callbacks enqueue commands; main loop executes them and notifies STATUS; paced LIST.
2.3 Persist volume/shuffle/LEDs in NVS.
    Acceptance: builds; testable with nRF Connect after pairing with the passkey.

## Slice 3 — LEDs (step 4)
3.1 `lib/bands` + tests: band energies for synthetic sines (100 Hz, 1 kHz, 5 kHz land in
    the right band), silence -> zero, normalisation/decay behaviour.
3.2 `src/leds`: sample tap, queue, core-0 task, PWM out, polarity flag, peak LED,
    `LEDS:ON|OFF`, fade on pause. Must not cause audio dropouts (no blocking in the tap).

## Slice 4 — Wi-Fi upload on the ESP32 (step 7, device side)
4.1 WIFICFG -> NVS; `WIFI:ON|OFF` state machine with timeouts; STATUS `wifi`/`ip`.
4.2 HTTP `/upload` + `/health` per SPEC (name validation, token, 507, .part + rename),
    idle timeout, rescan + notify on Wi-Fi off. Filename validation in `lib/protocol`
    with tests.

## Slice 5 — Web (steps 3 and 7, server side)
5.1 `web/server` relay + tests (private-IP guard, size limit, mp3 only, streaming
    forward against a fake ESP32 HTTP server, WebSocket progress).
5.2 `web/public/index.html` + manifest per SPEC.
5.3 nginx config, Dockerfiles, docker-compose, README section for Tailscale.

## Slice 6 — Docs
6.1 Root `README.md` (Portuguese): what it is, build/flash, SD prep, pairing, hosting,
    upload. `docs/LIGACOES.md` wiring + power warnings from ANALISE. `CHANGELOG`.

## Slice 7 — Published images and deploy
7.1 Build contexts never contain secrets: `.dockerignore` files exclude `relay.env`,
    `*.env`, `secrets.h` and `.git`; a check in `.devsecops/checks.sh` fails if a
    secret file would land inside a build context.
7.2 `.github/workflows/images.yml` per SPEC (build, trivy scan, push to GHCR).
7.3 `deploy/docker-compose.yml` (images only, `relay.env` required),
    `deploy/relay.env.example`, `deploy/README.md` (Portuguese); link from the root
    README; CHANGELOG entry. Root `docker-compose.yml` (local build) keeps working.

## Slice 8 — Hardening
8.1 Firmware secrets fail closed: no `secrets.h` -> `#error`; example values only with
    `COMBOIO_ALLOW_EXAMPLE_SECRETS` from a dedicated `[env:esp32s3-ci]` (build only,
    upload refused); placeholder values rejected at compile time in the real env.
    `checks.sh` builds the real env when `secrets.h` exists, else the CI env. README and
    `docs/TESTES_HARDWARE.md` updated.
8.2 Relay target pinning: `ESP_ALLOWED_CIDR` (required, private, no wider than /16) and
    optional `ESP_IP`; out-of-range ip -> 400 before any connection; the token never leaves
    for an address outside it; refuse to start without it. Tests; env examples, deploy
    README and SPEC updated.
8.3 Same-origin uploads: `POST /api/upload` and the `/api/ws` upgrade need
    `Sec-Fetch-Site: same-origin` or an `Origin` listed in `ALLOWED_ORIGINS`; anything else
    -> 403 before the body is read. nginx forwards `Origin` and `Sec-Fetch-Site` unchanged.
    Tests incl. missing headers, foreign origin and `null` origin.

## Slice 9 — Volume and USB log
9.1 Volume curve: 0 mute, 1–21 linear in dB from `VOLUME_MIN_DB` (-20 dB) to 0 dB at
    21, with level 21 exactly today's maximum. Pure `firmware/lib/volume` + Unity
    tests, wired into `src/player`. BLE protocol and web page unchanged.
    Acceptance: `pio test -e native` green; nothing audible below level ~10 with the
    MAX98357A at 12 dB is fixed by the curve, not by raising the maximum.
9.2 Serial log on the native USB port.
9.3 Beat LED: own detection on 40–500 Hz (1 s EMA, 1.5x threshold, rising edge,
    170 ms refractory), separate from the three band levels; 120 ms full + ~100 ms
    fade on the peak LED; `[leds]` diagnostics line every 10 s.
