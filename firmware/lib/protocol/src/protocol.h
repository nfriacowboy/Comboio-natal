// BLE command parser and STATUS/LIST builders (pure C++17, host-testable).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace protocol {

// Limits from SPEC.
constexpr int32_t kMaxVolume = 21;
constexpr std::size_t kMaxSsidBytes = 32;
constexpr std::size_t kMinPasswordBytes = 8;
constexpr std::size_t kMaxPasswordBytes = 63;

enum class CmdType {
    Play,
    Pause,
    Next,
    Prev,
    Vol,
    PlayIdx,
    List,
    Leds,
    Shuffle,
    Wifi,
    Space,
    Invalid,
};

// `value` carries the number for VOL/PLAYIDX and 1/0 for ON/OFF commands.
// `error` is a static short reason (nullptr when valid): "unknown", "range",
// "format".
struct Command {
    CmdType type = CmdType::Invalid;
    int32_t value = 0;
    const char *error = nullptr;
};

// Parses one CMD characteristic payload: ASCII, case-sensitive, any number of
// trailing CR/LF stripped.
Command parseCommand(const uint8_t *data, std::size_t len);

// Parses a WIFICFG payload `SSID\nPASSWORD`. On failure ssid and pass stay
// empty and `error` points to a static reason.
bool parseWifiCfg(const uint8_t *data, std::size_t len, std::string &ssid,
                  std::string &pass, const char *&error);

// Upload name guard for POST /upload: only [A-Za-z0-9_.-], 5..63 chars, ends
// with .mp3 (case-insensitive), no leading dot and no "..".
bool isValidUploadName(const std::string &name);

struct Status {
    int32_t index = -1;
    std::string track;
    bool playing = false;
    uint8_t volume = 0;
    bool leds = false;
    bool shuffle = false;
    uint8_t wifi = 0;
    uint64_t freeBytes = 0;
    std::string ip;
    std::string err;
};

// Compact STATUS JSON in SPEC key order; `ip` only when wifi == 2 and non-empty,
// `err` only when non-empty. When the result would exceed maxBytes the track
// name is shortened (never inside an escape or a UTF-8 sequence), then `err` is
// dropped; the result is always valid JSON.
std::string buildStatus(const Status &status, std::size_t maxBytes);

// One LIST notification line: `<index>|<name>`.
std::string buildListLine(std::size_t index, const std::string &name);

// The LIST terminator notification.
const char *listEnd();

} // namespace protocol
