#include <unity.h>

#include <cstdint>
#include <cstring>
#include <string>

#include <protocol.h>

namespace {

protocol::Command parse(const std::string &text) {
    return protocol::parseCommand(reinterpret_cast<const uint8_t *>(text.data()),
                                  text.size());
}

bool parseWifi(const std::string &text, std::string &ssid, std::string &pass,
               const char *&error) {
    return protocol::parseWifiCfg(reinterpret_cast<const uint8_t *>(text.data()),
                                  text.size(), ssid, pass, error);
}

void assertCommand(const std::string &text, protocol::CmdType type, int32_t value) {
    const protocol::Command cmd = parse(text);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(type), static_cast<int>(cmd.type));
    TEST_ASSERT_EQUAL_INT32(value, cmd.value);
    TEST_ASSERT_NULL(cmd.error);
}

void assertInvalid(const std::string &text, const char *reason) {
    const protocol::Command cmd = parse(text);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(protocol::CmdType::Invalid),
                          static_cast<int>(cmd.type));
    TEST_ASSERT_NOT_NULL(cmd.error);
    TEST_ASSERT_EQUAL_STRING(reason, cmd.error);
}

void assertInvalid(const std::string &text) {
    const protocol::Command cmd = parse(text);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(protocol::CmdType::Invalid),
                          static_cast<int>(cmd.type));
    TEST_ASSERT_NOT_NULL(cmd.error);
}

// Minimal JSON object checker: string and number values only, no whitespace.
bool parseJsonString(const std::string &s, std::size_t &i) {
    if (i >= s.size() || s[i] != '"') {
        return false;
    }
    ++i;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c == '"') {
            ++i;
            return true;
        }
        if (c == '\\') {
            ++i;
            if (i >= s.size()) {
                return false;
            }
            const char e = s[i];
            if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' ||
                e == 'n' || e == 'r' || e == 't') {
                ++i;
                continue;
            }
            if (e == 'u') {
                if (i + 4 >= s.size()) {
                    return false;
                }
                for (std::size_t k = 1; k <= 4; ++k) {
                    const char h = s[i + k];
                    const bool hex = (h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') ||
                                     (h >= 'A' && h <= 'F');
                    if (!hex) {
                        return false;
                    }
                }
                i += 5;
                continue;
            }
            return false;
        }
        if (c < 0x20) {
            return false;
        }
        ++i;
    }
    return false;
}

bool parseJsonNumber(const std::string &s, std::size_t &i) {
    if (i >= s.size()) {
        return false;
    }
    if (s[i] == '-') {
        ++i;
    }
    const std::size_t start = i;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
        ++i;
    }
    return i > start;
}

bool isValidStatusJson(const std::string &s) {
    if (s.size() < 2 || s.front() != '{' || s.back() != '}') {
        return false;
    }
    std::size_t i = 1;
    while (true) {
        if (!parseJsonString(s, i) || i >= s.size() || s[i] != ':') {
            return false;
        }
        ++i;
        if (i < s.size() && s[i] == '"') {
            if (!parseJsonString(s, i)) {
                return false;
            }
        } else if (!parseJsonNumber(s, i)) {
            return false;
        }
        if (i >= s.size()) {
            return false;
        }
        if (s[i] == ',') {
            ++i;
            continue;
        }
        return s[i] == '}' && i + 1 == s.size();
    }
}

bool isValidUtf8(const std::string &s) {
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        std::size_t extra = 0;
        if ((c & 0xE0) == 0xC0) {
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= s.size()) {
            return false;
        }
        for (std::size_t k = 1; k <= extra; ++k) {
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) {
                return false;
            }
        }
        i += extra + 1;
    }
    return true;
}

} // namespace

void test_valid_simple_commands() {
    assertCommand("PLAY", protocol::CmdType::Play, 0);
    assertCommand("PAUSE", protocol::CmdType::Pause, 0);
    assertCommand("NEXT", protocol::CmdType::Next, 0);
    assertCommand("PREV", protocol::CmdType::Prev, 0);
    assertCommand("LIST", protocol::CmdType::List, 0);
    assertCommand("SPACE", protocol::CmdType::Space, 0);
}

void test_valid_argument_commands() {
    assertCommand("VOL:0", protocol::CmdType::Vol, 0);
    assertCommand("VOL:10", protocol::CmdType::Vol, 10);
    assertCommand("VOL:21", protocol::CmdType::Vol, 21);
    assertCommand("PLAYIDX:0", protocol::CmdType::PlayIdx, 0);
    assertCommand("PLAYIDX:12", protocol::CmdType::PlayIdx, 12);
    assertCommand("PLAYIDX:2147483647", protocol::CmdType::PlayIdx, 2147483647);
    assertCommand("LEDS:ON", protocol::CmdType::Leds, 1);
    assertCommand("LEDS:OFF", protocol::CmdType::Leds, 0);
    assertCommand("SHUFFLE:ON", protocol::CmdType::Shuffle, 1);
    assertCommand("SHUFFLE:OFF", protocol::CmdType::Shuffle, 0);
    assertCommand("WIFI:ON", protocol::CmdType::Wifi, 1);
    assertCommand("WIFI:OFF", protocol::CmdType::Wifi, 0);
}

void test_trailing_eol_accepted() {
    assertCommand("PLAY\r\n", protocol::CmdType::Play, 0);
    assertCommand("PLAY\n\n", protocol::CmdType::Play, 0);
    assertCommand("VOL:5\r", protocol::CmdType::Vol, 5);
    assertCommand("PAUSE\r\r\n\n", protocol::CmdType::Pause, 0);
    assertCommand("WIFI:ON\n", protocol::CmdType::Wifi, 1);
}

void test_invalid_unknown_commands() {
    assertInvalid("play", "unknown");
    assertInvalid("Play", "unknown");
    assertInvalid("PLAYX", "unknown");
    assertInvalid("PLAY:1", "unknown");
    assertInvalid("NEXT2", "unknown");
    assertInvalid("SPACEX", "unknown");
    assertInvalid("vol:5", "unknown");
    assertInvalid("x", "unknown");
}

void test_invalid_arguments() {
    assertInvalid("VOL:", "format");
    assertInvalid("VOL:-1", "format");
    assertInvalid("VOL:+5", "format");
    assertInvalid("VOL:1a", "format");
    assertInvalid("VOL: 5", "format");
    assertInvalid("VOL:5 ", "format");
    assertInvalid("VOL:22", "range");
    assertInvalid("VOL:99999999999", "range");
    assertInvalid("PLAYIDX:", "format");
    assertInvalid("PLAYIDX:-1", "format");
    assertInvalid("PLAYIDX:12x", "format");
    assertInvalid("PLAYIDX:2147483648", "range");
    assertInvalid("PLAYIDX:999999999999999999999999", "range");
    assertInvalid("LEDS:", "format");
    assertInvalid("LEDS:on", "format");
    assertInvalid("LEDS:ONX", "format");
    assertInvalid("SHUFFLE:", "format");
    assertInvalid("SHUFFLE:Off", "format");
    assertInvalid("WIFI:", "format");
    assertInvalid("WIFI:0", "format");
}

void test_invalid_payloads() {
    assertInvalid("", "format");
    assertInvalid("\r\n", "format");
    assertInvalid("\n\n\n", "format");
    assertInvalid(" PLAY", "format");
    assertInvalid("PLAY ", "format");
    assertInvalid(std::string("PL\0AY", 5), "format");
    assertInvalid(std::string("\0", 1), "format");
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(protocol::CmdType::Invalid),
        static_cast<int>(protocol::parseCommand(nullptr, 0).type));
}

void test_wifi_cfg_valid() {
    std::string ssid;
    std::string pass;
    const char *error = "x";
    TEST_ASSERT_TRUE(parseWifi("MyNet\npass1234", ssid, pass, error));
    TEST_ASSERT_NULL(error);
    TEST_ASSERT_EQUAL_STRING("MyNet", ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("pass1234", pass.c_str());
}

void test_wifi_cfg_empty_password() {
    std::string ssid;
    std::string pass;
    const char *error = "x";
    TEST_ASSERT_TRUE(parseWifi("MyNet\n", ssid, pass, error));
    TEST_ASSERT_NULL(error);
    TEST_ASSERT_EQUAL_STRING("MyNet", ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("", pass.c_str());
}

void test_wifi_cfg_crlf() {
    std::string ssid;
    std::string pass;
    const char *error = "x";
    TEST_ASSERT_TRUE(parseWifi("MyNet\r\npass1234", ssid, pass, error));
    TEST_ASSERT_NULL(error);
    TEST_ASSERT_EQUAL_STRING("MyNet", ssid.c_str());
    TEST_ASSERT_EQUAL_STRING("pass1234", pass.c_str());
}

void test_wifi_cfg_max_lengths() {
    const std::string ssid32(32, 's');
    const std::string pass63(63, 'p');
    std::string ssid;
    std::string pass;
    const char *error = "x";
    TEST_ASSERT_TRUE(
        parseWifi(ssid32 + "\n" + pass63, ssid, pass, error));
    TEST_ASSERT_NULL(error);
    TEST_ASSERT_EQUAL_UINT(32, ssid.size());
    TEST_ASSERT_EQUAL_UINT(63, pass.size());
}

void test_wifi_cfg_invalid() {
    struct Case {
        std::string payload;
        const char *reason;
    };
    const std::string ssid33(33, 's');
    const std::string pass64(64, 'p');
    const Case cases[] = {
        {"MyNetpass1234", "format"},
        {"a\nb\nc", "format"},
        {"\npass1234", "range"},
        {ssid33 + "\npass1234", "range"},
        {"ssid\nx", "range"},
        {"ssid\n1234567", "range"},
        {"ssid\n" + pass64, "range"},
        {std::string("ssid\npass\0word", 14), "format"},
    };
    for (const Case &c : cases) {
        std::string ssid = "junk";
        std::string pass = "junk";
        const char *error = nullptr;
        TEST_ASSERT_FALSE(parseWifi(c.payload, ssid, pass, error));
        TEST_ASSERT_NOT_NULL(error);
        TEST_ASSERT_EQUAL_STRING(c.reason, error);
        TEST_ASSERT_EQUAL_STRING("", ssid.c_str());
        TEST_ASSERT_EQUAL_STRING("", pass.c_str());
    }
}

void test_status_exact() {
    protocol::Status st;
    st.index = 3;
    st.track = "Jingle Bells.mp3";
    st.playing = true;
    st.volume = 12;
    st.leds = true;
    st.shuffle = false;
    st.wifi = 0;
    st.freeBytes = 1234567890ULL;
    const std::string out = protocol::buildStatus(st, 244);
    TEST_ASSERT_EQUAL_STRING(
        "{\"i\":3,\"t\":\"Jingle Bells.mp3\",\"p\":1,\"v\":12,\"leds\":1,"
        "\"sh\":0,\"wifi\":0,\"free\":1234567890}",
        out.c_str());
}

void test_status_escaping() {
    protocol::Status st;
    st.index = 0;
    st.track = "a\"b\\c\n";
    const std::string out = protocol::buildStatus(st, 244);
    TEST_ASSERT_EQUAL_STRING(
        "{\"i\":0,\"t\":\"a\\\"b\\\\c\\u000A\",\"p\":0,\"v\":0,\"leds\":0,"
        "\"sh\":0,\"wifi\":0,\"free\":0}",
        out.c_str());
    TEST_ASSERT_TRUE(isValidStatusJson(out));

    st.err = "bad \"x\"";
    const std::string withErr = protocol::buildStatus(st, 244);
    TEST_ASSERT_NOT_NULL(strstr(withErr.c_str(), ",\"err\":\"bad \\\"x\\\"\"}"));
    TEST_ASSERT_TRUE(isValidStatusJson(withErr));
}

void test_status_ip_only_when_connected() {
    protocol::Status st;
    st.index = 1;
    st.track = "t.mp3";
    st.ip = "192.168.1.50";

    TEST_ASSERT_NULL(strstr(protocol::buildStatus(st, 244).c_str(), "\"ip\""));
    st.wifi = 1;
    TEST_ASSERT_NULL(strstr(protocol::buildStatus(st, 244).c_str(), "\"ip\""));
    st.wifi = 2;
    const std::string connected = protocol::buildStatus(st, 244);
    TEST_ASSERT_NOT_NULL(strstr(connected.c_str(), ",\"ip\":\"192.168.1.50\"}"));
    TEST_ASSERT_TRUE(isValidStatusJson(connected));

    st.ip.clear();
    const std::string noIp = protocol::buildStatus(st, 244);
    TEST_ASSERT_NULL(strstr(noIp.c_str(), "\"ip\""));
    TEST_ASSERT_TRUE(isValidStatusJson(noIp));
}

void test_status_err_optional() {
    protocol::Status st;
    st.index = 0;
    TEST_ASSERT_NULL(strstr(protocol::buildStatus(st, 244).c_str(), "\"err\""));
    st.err = "decode";
    TEST_ASSERT_NOT_NULL(
        strstr(protocol::buildStatus(st, 244).c_str(), ",\"err\":\"decode\"}"));
}

void test_status_free_64bit() {
    protocol::Status st;
    st.freeBytes = 1099511627776ULL; // 2^40
    const std::string out = protocol::buildStatus(st, 244);
    TEST_ASSERT_NOT_NULL(strstr(out.c_str(), "\"free\":1099511627776}"));
    TEST_ASSERT_TRUE(isValidStatusJson(out));
}

protocol::Status makeLongStatus() {
    protocol::Status st;
    st.index = 0;
    st.track = std::string(59, 'a') + ".mp3"; // 63 bytes
    st.playing = true;
    st.volume = 10;
    st.freeBytes = 1099511627776ULL;
    st.err = "decode";
    return st;
}

void test_status_fits_within_244() {
    const std::string out = protocol::buildStatus(makeLongStatus(), 244);
    TEST_ASSERT_LESS_OR_EQUAL_UINT(244, out.size());
    TEST_ASSERT_TRUE(isValidStatusJson(out));
    TEST_ASSERT_TRUE(isValidUtf8(out));
    TEST_ASSERT_NOT_NULL(strstr(out.c_str(), "\"err\":\"decode\""));
}

void test_status_shortens_track() {
    const protocol::Status st = makeLongStatus();
    const std::string full = protocol::buildStatus(st, 244);
    const std::string trimmed = protocol::buildStatus(st, 120);
    TEST_ASSERT_LESS_OR_EQUAL_UINT(120, trimmed.size());
    TEST_ASSERT_TRUE(isValidStatusJson(trimmed));
    TEST_ASSERT_TRUE(isValidUtf8(trimmed));
    TEST_ASSERT_TRUE(trimmed.size() < full.size());
}

void test_status_tiny_budget_is_valid_json() {
    const protocol::Status st = makeLongStatus();
    const std::size_t budgets[] = {0, 1, 5, 10, 20, 40};
    for (std::size_t maxBytes : budgets) {
        const std::string out = protocol::buildStatus(st, maxBytes);
        TEST_ASSERT_TRUE(isValidStatusJson(out));
        TEST_ASSERT_TRUE(isValidUtf8(out));
        TEST_ASSERT_EQUAL_CHAR('{', out.front());
        TEST_ASSERT_EQUAL_CHAR('}', out.back());
    }
}

void test_status_utf8_truncation() {
    protocol::Status st;
    st.index = 0;
    for (int i = 0; i < 40; ++i) {
        st.track += "\xC3\xA9"; // é, two bytes
    }
    const std::string out = protocol::buildStatus(st, 90);
    TEST_ASSERT_LESS_OR_EQUAL_UINT(90, out.size());
    TEST_ASSERT_TRUE(isValidStatusJson(out));
    TEST_ASSERT_TRUE(isValidUtf8(out));
    TEST_ASSERT_NOT_NULL(strstr(out.c_str(), "\xC3\xA9"));
}

void test_status_escape_not_split() {
    protocol::Status st;
    st.index = 0;
    st.track = std::string(50, '\n');
    const std::string out = protocol::buildStatus(st, 72);
    TEST_ASSERT_TRUE(isValidStatusJson(out));
    TEST_ASSERT_TRUE(isValidUtf8(out));
    TEST_ASSERT_NOT_NULL(strstr(out.c_str(), "\\u000A"));
}

void test_list_line() {
    TEST_ASSERT_EQUAL_STRING("0|a.mp3", protocol::buildListLine(0, "a.mp3").c_str());
    TEST_ASSERT_EQUAL_STRING("199|", protocol::buildListLine(199, "").c_str());
    TEST_ASSERT_EQUAL_STRING("END", protocol::listEnd());
}

void test_upload_name_valid() {
    TEST_ASSERT_TRUE(protocol::isValidUploadName("a.mp3"));
    TEST_ASSERT_TRUE(protocol::isValidUploadName("Song-01_test.MP3"));
    TEST_ASSERT_TRUE(protocol::isValidUploadName("A_1-2.3.mp3"));
    const std::string longest = std::string(59, 'a') + ".mp3"; // 63 bytes
    TEST_ASSERT_EQUAL_UINT(63, longest.size());
    TEST_ASSERT_TRUE(protocol::isValidUploadName(longest));
}

void test_upload_name_rejects_bad_names() {
    const char *bad[] = {
        "",
        "a.wav",
        "a.mp3.part",
        "../a.mp3",
        "a/b.mp3",
        "a\\b.mp3",
        ".a.mp3",
        ".mp3",
        "..mp3",
        "a b.mp3",
        "a..mp3",
        "a.Mp3.bak",
        "mp3",
        "a.mp4",
    };
    for (const char *name : bad) {
        TEST_ASSERT_FALSE_MESSAGE(protocol::isValidUploadName(name), name);
    }
    // 64 bytes, one over the limit.
    const std::string tooLong = std::string(60, 'a') + ".mp3";
    TEST_ASSERT_EQUAL_UINT(64, tooLong.size());
    TEST_ASSERT_FALSE(protocol::isValidUploadName(tooLong));
}

void test_upload_name_rejects_utf8_and_space() {
    TEST_ASSERT_FALSE(protocol::isValidUploadName("can\xC3\xA7\xC3\xA3o.mp3"));
    TEST_ASSERT_FALSE(protocol::isValidUploadName("a b.mp3"));
    TEST_ASSERT_FALSE(protocol::isValidUploadName("a\tb.mp3"));
    TEST_ASSERT_FALSE(protocol::isValidUploadName("a\x7F.mp3"));
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_valid_simple_commands);
    RUN_TEST(test_valid_argument_commands);
    RUN_TEST(test_trailing_eol_accepted);
    RUN_TEST(test_invalid_unknown_commands);
    RUN_TEST(test_invalid_arguments);
    RUN_TEST(test_invalid_payloads);
    RUN_TEST(test_wifi_cfg_valid);
    RUN_TEST(test_wifi_cfg_empty_password);
    RUN_TEST(test_wifi_cfg_crlf);
    RUN_TEST(test_wifi_cfg_max_lengths);
    RUN_TEST(test_wifi_cfg_invalid);
    RUN_TEST(test_status_exact);
    RUN_TEST(test_status_escaping);
    RUN_TEST(test_status_ip_only_when_connected);
    RUN_TEST(test_status_err_optional);
    RUN_TEST(test_status_free_64bit);
    RUN_TEST(test_status_fits_within_244);
    RUN_TEST(test_status_shortens_track);
    RUN_TEST(test_status_tiny_budget_is_valid_json);
    RUN_TEST(test_status_utf8_truncation);
    RUN_TEST(test_status_escape_not_split);
    RUN_TEST(test_list_line);
    RUN_TEST(test_upload_name_valid);
    RUN_TEST(test_upload_name_rejects_bad_names);
    RUN_TEST(test_upload_name_rejects_utf8_and_space);
    return UNITY_END();
}
