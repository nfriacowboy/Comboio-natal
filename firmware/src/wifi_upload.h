// Wi-Fi upload mode: NVS credentials and the WIFI:ON|OFF state machine
// (slice 4.1). The HTTP endpoint lives in slice 4.2 behind startServer() and
// stopServer().
#pragma once

#include <Preferences.h>

#include <cstddef>
#include <cstdint>
#include <string>

class Player;

class WifiUpload {
  public:
    static constexpr uint8_t kOff = 0;
    static constexpr uint8_t kConnecting = 1;
    static constexpr uint8_t kConnected = 2;

    explicit WifiUpload(Player &player);

    // Polls connect/idle timeouts and the link state; call from loop(), never
    // blocks.
    void loop();

    // Stores a validated SSID/password pair in NVS and wipes both strings.
    bool storeCredentials(std::string &ssid, std::string &pass);

    // WIFI:ON. Returns a short error reason ("nocfg", "wifi") or nullptr.
    const char *on();
    // WIFI:OFF. Drops the link and rescans the card; the player stays paused.
    void off();

    // HTTP activity from the upload endpoint (slice 4.2) postpones the idle
    // timeout.
    void touch();

    uint8_t state() const { return state_; }
    const std::string &ip() const { return ip_; }

    // True once after the state changed, so BLE can push a fresh STATUS.
    bool takeChanged();
    // True once after Wi-Fi went off, so BLE can push a fresh LIST.
    bool takeListRequest();
    // "wifi" after a failed connect or a lost link, nullptr otherwise.
    const char *takeError();

  private:
    static constexpr const char *kNamespace = "wifi";
    static constexpr const char *kKeySsid = "ssid";
    static constexpr const char *kKeyPass = "pass";
    static constexpr uint32_t kConnectTimeoutMs = 15000;
    static constexpr uint32_t kIdleTimeoutMs = 300000; // 5 minutes
    static constexpr std::size_t kMaxSsidLen = 32;
    static constexpr std::size_t kMaxPassLen = 63;
    // Stack buffers for the NVS read: one extra byte for the terminator.
    static constexpr std::size_t kSsidBufLen = kMaxSsidLen + 1;
    static constexpr std::size_t kPassBufLen = kMaxPassLen + 1;

    static void wipe(std::string &secret);

    // Reads the stored pair into wiped fixed buffers; false when no SSID is
    // stored.
    bool loadCredentials(char *ssid, std::size_t ssidLen, char *pass,
                         std::size_t passLen);
    // Stops the server, turns the radio off, rescans and asks for a LIST.
    void disable();

    // Slice 4.2 hooks: the HTTP server on port 80 is created and destroyed
    // here.
    void startServer();
    void stopServer();

    Player &player_;
    Preferences prefs_;
    uint8_t state_ = kOff;
    std::string ip_;
    uint32_t connectStartMs_ = 0;
    uint32_t lastActivityMs_ = 0;
    bool changed_ = false;
    bool listRequest_ = false;
    const char *error_ = nullptr;
};
