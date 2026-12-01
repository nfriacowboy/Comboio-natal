// Wi-Fi upload mode: NVS credentials, the WIFI:ON|OFF state machine (slice 4.1)
// and the HTTP upload endpoint on port 80 (slice 4.2).
#pragma once

#include <Arduino.h>
#include <FS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <freertos/FreeRTOS.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

class Player;

class WifiUpload {
  public:
    static constexpr uint8_t kOff = 0;
    static constexpr uint8_t kConnecting = 1;
    static constexpr uint8_t kConnected = 2;
    // Internal only: the HTTP task is still winding down. Reports as
    // kConnected, so STATUS stays within 0/1/2 and playback is refused.
    static constexpr uint8_t kStopping = 3;

    explicit WifiUpload(Player &player);

    // Polls connect/idle timeouts, the link state and the HTTP task; call from
    // loop(), never blocks.
    void loop();

    // Stores a validated SSID/password pair in NVS and wipes both strings.
    bool storeCredentials(std::string &ssid, std::string &pass);

    // WIFI:ON. Returns a short error reason ("nocfg", "wifi") or nullptr.
    const char *on();
    // WIFI:OFF. Stops the server, drops the link and rescans the card.
    void off();

    // HTTP activity from the upload endpoint postpones the idle timeout; also
    // written by the HTTP task.
    void touch();

    uint8_t state() const {
        const uint8_t state = state_.load();
        return state == kStopping ? kConnected : state;
    }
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
    static constexpr uint32_t kHttpTaskStack = 8192;
    static constexpr uint32_t kHttpTaskPriority = 1;
    static constexpr uint32_t kUploadSpaceMargin = 5u * 1024u * 1024u;

    static void wipe(std::string &secret);

    // Reads the stored pair into wiped fixed buffers; false when no SSID is
    // stored.
    bool loadCredentials(char *ssid, std::size_t ssidLen, char *pass,
                         std::size_t passLen);
    // Requests the server stop; the radio is switched off in finishDisable()
    // once the HTTP task has exited.
    void disable();
    void finishDisable();

    // The HTTP server runs in its own task: an upload keeps handleClient()
    // busy for minutes and loop() must stay free for BLE.
    void startServer();
    void stopServer();
    static void taskEntry(void *arg);
    void serverLoop();
    void registerRoutes();
    void handleUploadChunk();
    void handleUploadStart();
    void handleUploadWrite();
    void handleUploadEnd();
    void handleUploadAborted();
    void handleUploadFinal();
    void handleHealth();
    void handleNotFound();
    void sendJson(int code, const std::string &body);
    // Constant time compare with UPLOAD_TOKEN (length + XOR fold).
    bool tokenMatches(const String &candidate) const;
    void rejectUpload(int code, const char *reason);
    void closePart();

    Player &player_;
    Preferences prefs_;
    // Read from the HTTP task through state(); written by loop().
    std::atomic<uint8_t> state_{kOff};
    std::string ip_;
    uint32_t connectStartMs_ = 0;
    std::atomic<uint32_t> lastActivityMs_{0};
    bool changed_ = false;
    bool listRequest_ = false;
    const char *error_ = nullptr;

    // HTTP server and upload state (touched only by the HTTP task, except the
    // atomics below).
    WebServer server_{80};
    bool routesReady_ = false;
    bool serverStarted_ = false;
    TaskHandle_t serverTask_ = nullptr;
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> serverTaskRunning_{false};
    fs::File partFile_;
    bool partOpen_ = false;
    std::string partPath_;
    std::string finalPath_;
    std::string uploadName_;
    std::size_t uploadBytes_ = 0;
    // Declared Content-Length and the free-space budget taken at START.
    uint64_t declaredLength_ = 0;
    uint64_t spaceLimit_ = 0;
    // Request/ownership tracking: only the request that opened the .part may
    // close or remove it.
    uint32_t requestId_ = 0;
    uint32_t partOwner_ = 0;
    bool uploadStarted_ = false;
    bool uploadOk_ = false;
    bool uploadRejected_ = false;
    int rejectCode_ = 0;
    const char *rejectReason_ = nullptr;
};
