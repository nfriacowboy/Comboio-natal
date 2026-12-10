#include "protocol.h"

#include <cstdio>
#include <string_view>

namespace protocol {
namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::string_view trimEol(const uint8_t *data, std::size_t len) {
    while (len > 0 && (data[len - 1] == '\r' || data[len - 1] == '\n')) {
        --len;
    }
    return std::string_view(reinterpret_cast<const char *>(data), len);
}

// Parses `arg` as decimal digits restricted to [0, maxValue]. Empty, signed,
// spaced or non-numeric input is "format"; a representable but too big number
// is "range".
Command numberCommand(CmdType type, std::string_view arg, int32_t maxValue) {
    if (arg.empty()) {
        return {CmdType::Invalid, 0, "format"};
    }
    for (char c : arg) {
        if (!isDigit(c)) {
            return {CmdType::Invalid, 0, "format"};
        }
    }
    uint64_t value = 0;
    bool outOfRange = false;
    for (char c : arg) {
        if (outOfRange) {
            break;
        }
        if (value > (UINT64_MAX - 9) / 10) {
            outOfRange = true;
            break;
        }
        value = value * 10 + static_cast<uint64_t>(c - '0');
        if (value > static_cast<uint64_t>(maxValue)) {
            outOfRange = true;
        }
    }
    if (outOfRange) {
        return {CmdType::Invalid, 0, "range"};
    }
    return {type, static_cast<int32_t>(value), nullptr};
}

Command onOffCommand(CmdType type, std::string_view arg) {
    if (arg == "ON") {
        return {type, 1, nullptr};
    }
    if (arg == "OFF") {
        return {type, 0, nullptr};
    }
    return {CmdType::Invalid, 0, "format"};
}

void appendEscapedByte(std::string &out, unsigned char c) {
    if (c == '"' || c == '\\') {
        out += '\\';
        out += static_cast<char>(c);
    } else if (c < 0x20) {
        char buf[7];
        std::snprintf(buf, sizeof buf, "\\u%04X", static_cast<unsigned>(c));
        out += buf;
    } else {
        out += static_cast<char>(c);
    }
}

// Byte length of the UTF-8 sequence starting with `c` (1 for ASCII and for
// stray continuation bytes).
std::size_t utf8UnitLength(unsigned char c) {
    if ((c & 0xE0) == 0xC0) {
        return 2;
    }
    if ((c & 0xF0) == 0xE0) {
        return 3;
    }
    if ((c & 0xF8) == 0xF0) {
        return 4;
    }
    return 1;
}

std::string jsonEscape(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) {
        appendEscapedByte(out, c);
    }
    return out;
}

// Appends whole escaped units of `text` while they fit in `budget` bytes; a
// unit is one character (ASCII, control or quote/backslash) or one complete
// UTF-8 sequence. Returns the number of bytes appended.
std::size_t appendEscapedFitted(std::string &out, const std::string &text,
                                std::size_t budget) {
    std::size_t used = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        std::size_t unit = 1;
        std::string escaped;
        if (c < 0x80) {
            appendEscapedByte(escaped, c);
        } else {
            unit = utf8UnitLength(c);
            if (unit > text.size() - i) {
                unit = text.size() - i;
            }
            escaped.assign(text, i, unit);
        }
        if (used + escaped.size() > budget) {
            break;
        }
        out += escaped;
        used += escaped.size();
        i += unit;
    }
    return used;
}

std::string statusHead(const Status &status) {
    return "{\"i\":" + std::to_string(status.index) + ",\"t\":\"";
}

std::string statusTail(const Status &status) {
    std::string out = "\",\"p\":";
    out += status.playing ? '1' : '0';
    out += ",\"v\":" + std::to_string(static_cast<int>(status.volume));
    out += ",\"leds\":";
    out += status.leds ? '1' : '0';
    out += ",\"sh\":";
    out += status.shuffle ? '1' : '0';
    out += ",\"wifi\":" + std::to_string(static_cast<int>(status.wifi));
    out += ",\"free\":" + std::to_string(status.freeBytes);
    if (status.wifi == 2 && !status.ip.empty()) {
        out += ",\"ip\":\"" + jsonEscape(status.ip) + "\"";
    }
    return out;
}

} // namespace

Command parseCommand(const uint8_t *data, std::size_t len) {
    if (data == nullptr) {
        return {CmdType::Invalid, 0, "format"};
    }
    const std::string_view text = trimEol(data, len);
    if (text.empty()) {
        return {CmdType::Invalid, 0, "format"};
    }
    if (text.front() == ' ' || text.back() == ' ') {
        return {CmdType::Invalid, 0, "format"};
    }
    for (char c : text) {
        if (c == '\0') {
            return {CmdType::Invalid, 0, "format"};
        }
    }

    if (text == "PLAY") {
        return {CmdType::Play, 0, nullptr};
    }
    if (text == "PAUSE") {
        return {CmdType::Pause, 0, nullptr};
    }
    if (text == "NEXT") {
        return {CmdType::Next, 0, nullptr};
    }
    if (text == "PREV") {
        return {CmdType::Prev, 0, nullptr};
    }
    if (text == "LIST") {
        return {CmdType::List, 0, nullptr};
    }
    if (text == "SPACE") {
        return {CmdType::Space, 0, nullptr};
    }
    if (text.rfind("VOL:", 0) == 0) {
        return numberCommand(CmdType::Vol, text.substr(4), kMaxVolume);
    }
    if (text.rfind("PLAYIDX:", 0) == 0) {
        return numberCommand(CmdType::PlayIdx, text.substr(8), INT32_MAX);
    }
    if (text.rfind("LEDS:", 0) == 0) {
        return onOffCommand(CmdType::Leds, text.substr(5));
    }
    if (text.rfind("SHUFFLE:", 0) == 0) {
        return onOffCommand(CmdType::Shuffle, text.substr(8));
    }
    if (text.rfind("WIFI:", 0) == 0) {
        return onOffCommand(CmdType::Wifi, text.substr(5));
    }
    return {CmdType::Invalid, 0, "unknown"};
}

bool parseWifiCfg(const uint8_t *data, std::size_t len, std::string &ssid,
                  std::string &pass, const char *&error) {
    ssid.clear();
    pass.clear();
    error = nullptr;
    if (data == nullptr) {
        error = "format";
        return false;
    }
    std::size_t separator = std::string::npos;
    for (std::size_t i = 0; i < len; ++i) {
        if (data[i] == 0) {
            error = "format";
            return false;
        }
        if (data[i] == '\n') {
            if (separator != std::string::npos) {
                error = "format";
                return false;
            }
            separator = i;
        }
    }
    if (separator == std::string::npos) {
        error = "format";
        return false;
    }
    std::size_t ssidLen = separator;
    if (ssidLen > 0 && data[ssidLen - 1] == '\r') {
        --ssidLen;
    }
    const std::size_t passLen = len - separator - 1;
    if (ssidLen < 1 || ssidLen > kMaxSsidBytes) {
        error = "range";
        return false;
    }
    if (passLen != 0 && (passLen < kMinPasswordBytes || passLen > kMaxPasswordBytes)) {
        error = "range";
        return false;
    }
    ssid.assign(reinterpret_cast<const char *>(data), ssidLen);
    pass.assign(reinterpret_cast<const char *>(data + separator + 1), passLen);
    return true;
}

bool isValidUploadName(const std::string &name) {
    constexpr std::size_t kMinNameLen = 5;  // "a.mp3"
    constexpr std::size_t kMaxNameLen = 63;
    if (name.size() < kMinNameLen || name.size() > kMaxNameLen) {
        return false;
    }
    if (name.front() == '.') {
        return false;
    }
    if (name.find("..") != std::string::npos ||
        name.find('/') != std::string::npos ||
        name.find('\\') != std::string::npos) {
        return false;
    }
    for (char ch : name) {
        const unsigned char c = static_cast<unsigned char>(ch);
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                             (c >= '0' && c <= '9') || c == '_' || c == '.' ||
                             c == '-';
        if (!allowed) {
            return false;
        }
    }
    const auto lower = [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + 32) : c;
    };
    const std::size_t n = name.size();
    return name[n - 4] == '.' && lower(static_cast<unsigned char>(name[n - 3])) == 'm' &&
           lower(static_cast<unsigned char>(name[n - 2])) == 'p' && name[n - 1] == '3';
}

std::string buildStatus(const Status &status, std::size_t maxBytes) {
    const std::string head = statusHead(status);
    const std::string tail = statusTail(status);
    const std::string errPart =
        status.err.empty() ? std::string() : ",\"err\":\"" + jsonEscape(status.err) + "\"";

    auto attempt = [&](bool withErr) {
        const std::string closing = (withErr ? errPart : std::string()) + "}";
        const std::size_t fixed = head.size() + tail.size() + closing.size();
        const std::size_t budget = maxBytes > fixed ? maxBytes - fixed : 0;
        std::string out = head;
        appendEscapedFitted(out, status.track, budget);
        out += tail;
        out += closing;
        return out;
    };

    std::string result = attempt(!errPart.empty());
    if (result.size() <= maxBytes) {
        return result;
    }
    // Even the empty name does not fit with the error: drop it.
    return attempt(false);
}

std::string buildListLine(std::size_t index, const std::string &name) {
    return std::to_string(index) + "|" + name;
}

const char *listEnd() { return "END"; }

} // namespace protocol
