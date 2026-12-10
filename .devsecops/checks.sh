#!/usr/bin/env bash
# Project checks run by the git hooks and CI (dev_env DevSecOps kit).
#   pre-commit : fast - formatting/lint + unit tests
#   pre-push   : full test suite
#   ci         : full test suite (CI job "tests")
# Detects the stack; replace the auto-detection with the project's own commands once they exist.
set -euo pipefail
MODE="${1:-pre-push}"
cd "$(git rev-parse --show-toplevel)"
ran=0
step() { echo "--> $*"; ran=1; "$@"; }

# Python
if [ -f pyproject.toml ] || [ -f requirements.txt ] || [ -f setup.py ]; then
  command -v ruff >/dev/null && step ruff check .
  if [ -d tests ] || ls test_*.py >/dev/null 2>&1; then
    if [ "$MODE" = pre-commit ]; then step python3 -m pytest -q -x -m "not slow and not integration" 2>/dev/null \
      || step python3 -m pytest -q -x; else step python3 -m pytest -q; fi
  fi
fi
# Node / TypeScript
if [ -f package.json ]; then
  has() { node -e "process.exit(require('./package.json').scripts?.['$1'] ? 0 : 1)" 2>/dev/null; }
  has lint && step npm run -s lint
  has typecheck && step npm run -s typecheck
  has test && step npm test --silent
fi
# Node upload relay (web/server): full install + tests on pre-push and CI
if [ -f web/server/package.json ] && [ "$MODE" != pre-commit ]; then
  step npm ci --prefix web/server
  step npm test --prefix web/server
fi
# Strict CSP: the inline <script>/<style> hashes must match web/nginx/default.conf
if [ -f web/public/index.html ] && [ -f web/nginx/default.conf ] && [ "$MODE" != pre-commit ]; then
  step scripts/csp-hashes.sh --check
fi
# Image build contexts: no relay.env / *.env / secrets.h / .git may reach an image (plan 7.1)
if [ -x scripts/check-build-context.sh ] && [ "$MODE" != pre-commit ]; then
  step scripts/check-build-context.sh
fi
# PHP
if [ -f composer.json ]; then
  [ -x vendor/bin/pint ] && step vendor/bin/pint --test
  [ -x vendor/bin/phpstan ] && [ "$MODE" != pre-commit ] && step vendor/bin/phpstan analyse --no-progress
  [ -x vendor/bin/phpunit ] && step vendor/bin/phpunit
fi
# Go
if [ -f go.mod ]; then step go vet ./...; step go test ./...; fi
# Rust
if [ -f Cargo.toml ]; then step cargo clippy -q -- -D warnings; step cargo test -q; fi
# Flutter / Dart
if [ -f pubspec.yaml ]; then step flutter analyze; step flutter test; fi

# Static analysis (cppcheck) of the project's own firmware sources.
# Preferred: a system cppcheck run directly on src/, lib/ and include/ (library headers are not parsed:
# the cppcheck 2.11 bundled with PlatformIO segfaults on ESP32-audioI2S and reports a syntax error inside
# NimBLE's headers, neither of which is this project's code). Any error, warning, performance or
# portability finding fails the build.
# Fallback: `pio check`, when its bundled binary can start (it needs libpcre.so.3).
# When neither can run, warn loudly and skip instead of failing with exit 127.
pio_static_check() {
  local pio="$1" dir="$2" bin="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/tool-cppcheck/cppcheck"
  if command -v cppcheck >/dev/null 2>&1; then
    local inc=() d
    for d in "$dir"/include "$dir"/lib/*/src; do [ -d "$d" ] && inc+=(-I "$d"); done
    step cppcheck --enable=warning,performance,portability --inline-suppr --std=c++17 --language=c++ \
      --error-exitcode=1 --suppress=missingInclude --suppress=missingIncludeSystem -q \
      "${inc[@]}" "$dir/src" "$dir/lib"
    return
  fi
  if [ -x "$bin" ] && ! "$bin" --version >/dev/null 2>&1; then
    echo "!! WARNING: static analysis SKIPPED: no system cppcheck, and $bin cannot start ($("$bin" --version 2>&1 | head -1))." >&2
    echo "!!          Install cppcheck (e.g. apt install cppcheck) to run it." >&2
    return 0
  fi
  step "$pio" check -d "$dir" --fail-on-defect=high --skip-packages
}

# PlatformIO (ESP32 firmware): project at the root or in firmware/
for PIO_DIR in . firmware; do
  [ -f "$PIO_DIR/platformio.ini" ] || continue
  PIO="$(command -v pio || command -v platformio || echo "$HOME/.platformio/penv/bin/pio")"
  # host-side unit tests (fast), only when an [env:native] exists
  if grep -Eq '^\[env:native\]' "$PIO_DIR/platformio.ini"; then step "$PIO" test -d "$PIO_DIR" -e native; fi
  # firmware build on pre-push and CI. The real env needs secrets.h; CI and fresh
  # checkouts do not have it, so they build the build-only esp32s3-ci env (example
  # placeholders allowed, upload refused).
  if [ "$MODE" != pre-commit ]; then
    if [ -f "$PIO_DIR/include/secrets.h" ]; then PIO_ENV=esp32s3; else PIO_ENV=esp32s3-ci; fi
    export PIO_ENV # check-audio-hook.sh reads the built env from it
    echo "--> firmware build: env $PIO_ENV"
    step "$PIO" run -d "$PIO_DIR" -e "$PIO_ENV"
    # the LED tap must override the audio library's weak stub
    if grep -q 'audio_process_raw_samples' "$PIO_DIR"/src/*.cpp 2>/dev/null; then
      step scripts/check-audio-hook.sh "$PIO_DIR"
    fi
  fi
  # static analysis (cppcheck) on the full CI run only
  if [ "$MODE" = ci ]; then pio_static_check "$PIO" "$PIO_DIR"; fi
done

[ "$ran" = 1 ] || echo "checks.sh: no stack detected yet - nothing to run ($MODE)"
