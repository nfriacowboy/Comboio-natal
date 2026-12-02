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
