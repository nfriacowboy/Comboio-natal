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

# PlatformIO (ESP32 firmware)
if [ -f platformio.ini ]; then
  PIO="$(command -v pio || command -v platformio || echo "$HOME/.platformio/penv/bin/pio")"
  step "$PIO" run
  # host-side unit tests, only when a [env:native] exists
  if grep -Eq '^\[env:native\]' platformio.ini; then step "$PIO" test -e native; fi
  # static analysis (cppcheck) on the full CI run only
  [ "$MODE" = ci ] && step "$PIO" check --fail-on-defect=high --skip-packages
fi

[ "$ran" = 1 ] || echo "checks.sh: no stack detected yet - nothing to run ($MODE)"
