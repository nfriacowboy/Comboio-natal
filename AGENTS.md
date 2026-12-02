# AGENTS.md — Comboio de Natal

Christmas-train MP3 player: ESP32-S3 firmware (PlatformIO, Arduino core 3.x) plus a
Web Bluetooth control page and a small upload relay server.

Read, in this order, at the start of a session and never re-paste them:
1. `AGENTS.md` (this file)
2. `docs/PLAN.md` (slices and acceptance criteria)
3. `docs/SPEC.md` (binding technical decisions: pins, UUIDs, protocol, layout)
4. `docs/ANALISE.md` (the owner's original analysis, in Portuguese; background only —
   where it differs from SPEC.md, SPEC.md wins)

## Rules
- Do exactly the task you are given, inside the current slice. No extra features.
- Code, identifiers and code comments in English. User-facing text (web UI, README) in
  European Portuguese.
- Firmware `loop()` must never block: no `delay()`, no long work in BLE callbacks
  (callbacks only enqueue; the main loop executes).
- Hardware-independent logic lives in `firmware/lib/` with no Arduino includes and has
  Unity tests under `firmware/test/` that run with `pio test -e native`.
- Never commit secrets. Wi-Fi credentials only ever live in NVS. Compile-time secrets go
  in `firmware/include/secrets.h` (gitignored); keep `secrets.example.h` up to date.
- Do not invent library APIs. Check the installed library headers under
  `firmware/.pio/libdeps/` before using a function, and make the build prove it.
- Before saying a task is done: `cd firmware && pio run -e esp32s3 && pio test -e native`
  must both pass; for `web/server`, `npm test` must pass.
- Conventional commits (`feat:`, `fix:`, `test:`, `docs:`, `chore:`), one commit per task.
  Never use `--no-verify`. Never push; never touch `main` or `develop`.
- Never flash or erase the board unless the task explicitly says so.
- Keep replies short: what changed (file list) and the build/test result. No essays.
