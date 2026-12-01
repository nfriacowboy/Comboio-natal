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

# cppcheck via PlatformIO. Its bundled binary links against libpcre.so.3 (PCRE1), which recent
# distributions no longer ship: when the binary cannot even start, warn loudly and skip instead of
# failing with exit 127. Real findings still fail the build. CI installs libpcre3 so it really runs.
pio_static_check() {
  local pio="$1" dir="$2" bin="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/tool-cppcheck/cppcheck"
  if [ -x "$bin" ] && ! "$bin" --version >/dev/null 2>&1; then
    echo "!! WARNING: static analysis SKIPPED: $bin cannot start ($("$bin" --version 2>&1 | head -1))." >&2
    echo "!!          Install libpcre3 (provides libpcre.so.3) to run 'pio check'." >&2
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
  # firmware build on pre-push and CI
  if [ "$MODE" != pre-commit ]; then
    step "$PIO" run -d "$PIO_DIR"
    # the LED tap must override the audio library's weak stub
    if grep -q 'audio_process_raw_samples' "$PIO_DIR"/src/*.cpp 2>/dev/null; then
      step scripts/check-audio-hook.sh "$PIO_DIR"
    fi
  fi
  # static analysis (cppcheck) on the full CI run only
  if [ "$MODE" = ci ]; then pio_static_check "$PIO" "$PIO_DIR"; fi
done

[ "$ran" = 1 ] || echo "checks.sh: no stack detected yet - nothing to run ($MODE)"
