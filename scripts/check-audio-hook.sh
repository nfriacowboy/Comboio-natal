#!/usr/bin/env bash
# Fails when the LED tap is not wired into the firmware.
#
# ESP32-audioI2S declares `audio_process_raw_samples` weak with an empty stub.
# src/leds.cpp provides the real one and must win at link time. If Audio.h ever
# ends up included in leds.cpp (or the library changes), the linker can silently
# keep the empty stub and the LEDs go dark with a green build. This check proves,
# from the linked ELF, that the symbol is strong (T) and that its address maps
# back to src/leds.cpp.
#
# Usage: scripts/check-audio-hook.sh [firmware-dir]   (run after `pio run`)
set -euo pipefail
DIR="${1:-firmware}"
ENV="${PIO_ENV:-esp32s3}"
ELF="$DIR/.pio/build/$ENV/firmware.elf"
SYM="audio_process_raw_samples"

[ -f "$ELF" ] || { echo "check-audio-hook: $ELF not found (run pio run first)" >&2; exit 1; }

TOOLBIN="${PIO_TOOLCHAIN_BIN:-$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin}"
NM="$TOOLBIN/xtensa-esp32s3-elf-nm"
A2L="$TOOLBIN/xtensa-esp32s3-elf-addr2line"
[ -x "$NM" ] && [ -x "$A2L" ] || { echo "check-audio-hook: xtensa toolchain not found in $TOOLBIN" >&2; exit 1; }

# Demangled lines for the symbol, e.g. "420b4df4 T audio_process_raw_samples(long*, short)"
LINES="$("$NM" -C "$ELF" | grep -E " ${SYM}\(" || true)"
COUNT="$(printf '%s\n' "$LINES" | grep -c . || true)"
if [ "$COUNT" != 1 ]; then
  echo "check-audio-hook: expected exactly one ${SYM} in the ELF, found ${COUNT}:" >&2
  printf '%s\n' "$LINES" >&2
  exit 1
fi
ADDR="$(printf '%s' "$LINES" | awk '{print $1}')"
TYPE="$(printf '%s' "$LINES" | awk '{print $2}')"
if [ "$TYPE" != "T" ]; then
  echo "check-audio-hook: ${SYM} is '$TYPE', not a strong text symbol (T): the library stub won" >&2
  exit 1
fi
SRC="$("$A2L" -e "$ELF" "0x$ADDR" | head -1)"
case "$SRC" in
  */src/leds.cpp:*) echo "check-audio-hook: OK ${SYM} -> ${SRC##*/firmware/}" ;;
  *) echo "check-audio-hook: ${SYM} resolves to '$SRC', expected src/leds.cpp" >&2; exit 1 ;;
esac
