#include "wifi_upload.h"

#include <Arduino.h>
#include <SD.h>
#include <WiFi.h>

#include <algorithm>
#include <cstring>

#include "config.h"
#include "player.h"
#include "protocol.h"

WifiUpload::WifiUpload(Player &player) : player_(player) {}

void WifiUpload::wipe(std::string &secret) {
    std::fill(secret.begin(), secret.end(), '\0');
    secret.clear();
}

bool WifiUpload::storeCredentials(std::string &ssid, std::string &pass) {
    bool ok = prefs_.begin(kNamespace, false);
    if (ok) {
        prefs_.putString(kKeySsid, ssid);
        prefs_.putString(kKeyPass, pass);
        prefs_.end();
    }
    wipe(ssid);
    wipe(pass);
    Serial.println(ok ? "[wifi] credentials stored" : "[wifi] NVS open failed");
    return ok;
}

bool WifiUpload::loadCredentials(char *ssid, std::size_t ssidLen, char *pass,
                                 std::size_t passLen) {
    std::memset(ssid, 0, ssidLen);
    std::memset(pass, 0, passLen);
    if (!prefs_.begin(kNamespace, false)) {
        Serial.println("[wifi] NVS open failed");
        return false;
    }
    // Fixed stack buffers, not the std::string overload (its heap copies are
    // freed unwiped).
    prefs_.getString(kKeySsid, ssid, ssidLen);
    prefs_.getString(kKeyPass, pass, passLen);
    prefs_.end();
    return std::strlen(ssid) > 0;
}

const char *WifiUpload::on() {
    if (state_.load() != kOff) {
        return nullptr; // already connecting or connected
    }

    char ssid[kSsidBufLen] = {};
    char pass[kPassBufLen] = {};
    if (!loadCredentials(ssid, sizeof ssid, pass, sizeof pass)) {
        std::memset(ssid, 0, sizeof ssid);
        std::memset(pass, 0, sizeof pass);
        return "nocfg";
    }

    player_.pause();
    WiFi.mode(WIFI_STA);
    const wl_status_t status = WiFi.begin(ssid, pass);
    std::memset(ssid, 0, sizeof ssid);
    std::memset(pass, 0, sizeof pass);
    if (status == WL_CONNECT_FAILED) {
        WiFi.mode(WIFI_OFF);
        return "wifi";
    }

    state_.store(kConnecting);
    connectStartMs_ = millis();
    error_ = nullptr;
    changed_ = true;
    Serial.println("[wifi] connecting");
    return nullptr;
}

void WifiUpload::off() {
    if (state_.load() == kOff) {
        return;
    }
    disable();
    Serial.println("[wifi] off");
}

void WifiUpload::disable() {
    if (state_.load() == kOff || state_.load() == kStopping) {
        return;
    }
    stopServer();
    if (serverTaskRunning_.load()) {
        // The HTTP task may be inside handleClient(): switch the radio off
        // only once it has exited (finishDisable from loop()).
        state_.store(kStopping);
        changed_ = true;
        return;
    }
    finishDisable();
}

void WifiUpload::finishDisable() {
    // No wait loop: the loop() must not block (timeoutLength 0).
    WiFi.disconnect(true, false, 0);
    WiFi.mode(WIFI_OFF);
    state_.store(kOff);
    ip_.clear();
    player_.rescan(); // refreshes the cached free space, stays paused
    changed_ = true;
    listRequest_ = true;
}

void WifiUpload::touch() { lastActivityMs_.store(millis()); }

bool WifiUpload::takeChanged() {
    const bool changed = changed_;
    changed_ = false;
    return changed;
}

bool WifiUpload::takeListRequest() {
    const bool requested = listRequest_;
    listRequest_ = false;
    return requested;
}

const char *WifiUpload::takeError() {
    const char *error = error_;
    error_ = nullptr;
    return error;
}

void WifiUpload::loop() {
    const uint32_t now = millis();
    switch (state_.load()) {
    case kConnecting:
        if (WiFi.status() == WL_CONNECTED) {
            state_.store(kConnected);
            ip_.assign(WiFi.localIP().toString().c_str());
            lastActivityMs_.store(now);
            startServer();
            error_ = nullptr;
            changed_ = true;
            Serial.printf("[wifi] connected, ip=%s\n", ip_.c_str());
        } else if (now - connectStartMs_ >= kConnectTimeoutMs) {
            Serial.println("[wifi] connect timeout");
            disable();
            error_ = "wifi";
        }
        break;
    case kConnected:
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("[wifi] link lost");
            disable();
            error_ = "wifi";
        } else if (now - lastActivityMs_.load() >= kIdleTimeoutMs) {
            Serial.println("[wifi] idle timeout");
            disable();
        }
        break;
    case kStopping:
        if (!serverTaskRunning_.load()) {
            finishDisable();
        }
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// HTTP server: own FreeRTOS task, core 1, below the Arduino loop task
// ---------------------------------------------------------------------------

void WifiUpload::taskEntry(void *arg) {
    static_cast<WifiUpload *>(arg)->serverLoop();
    vTaskDelete(nullptr);
}

void WifiUpload::startServer() {
    if (!routesReady_) {
        registerRoutes();
        routesReady_ = true;
    }
    stopRequested_.store(false);
    serverTaskRunning_.store(true);
    if (xTaskCreatePinnedToCore(&WifiUpload::taskEntry, "http", kHttpTaskStack,
                                this, kHttpTaskPriority, &serverTask_, 1) !=
        pdPASS) {
        serverTaskRunning_.store(false);
        Serial.println("[wifi] http task creation failed");
    }
}

void WifiUpload::stopServer() {
    if (!serverTaskRunning_.load()) {
        return;
    }
    stopRequested_.store(true); // the task reports back through serverTaskRunning_
}

void WifiUpload::serverLoop() {
    server_.enableDelay(false); // the task sleeps between handleClient() calls
    while (!stopRequested_.load()) {
        if (!serverStarted_) {
            server_.begin();
            const char *keys[] = {"X-Upload-Token"};
            server_.collectHeaders(keys, 1);
            serverStarted_ = true;
        }
        server_.handleClient();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    closePart();
    server_.stop();
    serverStarted_ = false;
    serverTaskRunning_.store(false);
}

void WifiUpload::registerRoutes() {
    server_.on("/upload", HTTP_POST,
               [this]() { handleUploadFinal(); },
               [this]() { handleUploadChunk(); });
    server_.on("/health", HTTP_GET, [this]() { handleHealth(); });
    server_.onNotFound([this]() { handleNotFound(); });
}

void WifiUpload::handleUploadChunk() {
    switch (server_.upload().status) {
    case UPLOAD_FILE_START:
        handleUploadStart();
        break;
    case UPLOAD_FILE_WRITE:
        handleUploadWrite();
        break;
    case UPLOAD_FILE_END:
        handleUploadEnd();
        break;
    case UPLOAD_FILE_ABORTED:
        handleUploadAborted();
        break;
    }
}

void WifiUpload::rejectUpload(int code, const char *reason) {
    uploadRejected_ = true;
    rejectCode_ = code;
    rejectReason_ = reason;
    // The caller decides whether a .part opened by its own request must go.
}

void WifiUpload::handleUploadStart() {
    const uint32_t request = requestId_ + 1;

    // Busy check first: never clear per-upload state for, or touch the .part
    // of, a different request.
    if (partOpen_ && partOwner_ != request) {
        rejectUpload(409, "busy");
        return;
    }
    if (uploadStarted_) {
        // A second file part in this request: keep the first one intact.
        rejectUpload(400, "body");
        return;
    }

    uploadBytes_ = 0;
    uploadOk_ = false;
    uploadRejected_ = false;
    rejectCode_ = 0;
    rejectReason_ = nullptr;
    uploadName_.clear();
    partPath_.clear();
    finalPath_.clear();
    declaredLength_ = 0;
    spaceLimit_ = 0;

    HTTPUpload &upload = server_.upload();
    const std::string name(upload.filename.c_str());
    if (!protocol::isValidUploadName(name)) {
        rejectUpload(400, "name");
        return;
    }
    if (!tokenMatches(server_.header("X-Upload-Token"))) {
        rejectUpload(401, "token");
        return;
    }
    touch(); // only authenticated activity postpones the idle timeout
    const int contentLength = server_.clientContentLength();
    if (contentLength <= 0) {
        rejectUpload(411, "length");
        return;
    }
    const uint64_t freeBytes = player_.freeBytes();
    if (static_cast<uint64_t>(contentLength) + kUploadSpaceMargin > freeBytes) {
        rejectUpload(507, "space");
        return;
    }
    declaredLength_ = static_cast<uint64_t>(contentLength);
    spaceLimit_ = freeBytes - kUploadSpaceMargin;
    partPath_ = std::string(config::MUSIC_DIR) + "/" + name + ".part";
    finalPath_ = std::string(config::MUSIC_DIR) + "/" + name;
    if (SD.exists(finalPath_.c_str())) {
        rejectUpload(409, "exists");
        return;
    }

    partFile_ = SD.open(partPath_.c_str(), FILE_WRITE);
    if (!partFile_) {
        rejectUpload(500, "open");
        return;
    }
    partOpen_ = true;
    partOwner_ = request;
    uploadStarted_ = true;
    uploadName_ = name;
    Serial.printf("[upload] start \"%s\"\n", uploadName_.c_str());
}

void WifiUpload::handleUploadWrite() {
    if (uploadRejected_ || !partOpen_) {
        return; // rejected request: drain the body and touch nothing
    }
    touch(); // authenticated activity
    HTTPUpload &upload = server_.upload();
    const uint64_t next =
        static_cast<uint64_t>(uploadBytes_) + upload.currentSize;
    if (next > declaredLength_ || next > spaceLimit_) {
        Serial.printf("[upload] too large \"%s\"\n", uploadName_.c_str());
        closePart(); // ours: this request opened it
        rejectUpload(507, "space");
        return;
    }
    const std::size_t written = partFile_.write(upload.buf, upload.currentSize);
    if (written != upload.currentSize) {
        Serial.printf("[upload] write failed \"%s\"\n", uploadName_.c_str());
        closePart();
        rejectUpload(500, "write");
        return;
    }
    uploadBytes_ += written;
}

void WifiUpload::handleUploadEnd() {
    if (uploadRejected_ || !partOpen_) {
        return;
    }
    partFile_.close();
    partOpen_ = false;
    if (!SD.rename(partPath_.c_str(), finalPath_.c_str())) {
        SD.remove(partPath_.c_str());
        Serial.printf("[upload] rename failed \"%s\"\n", uploadName_.c_str());
        uploadBytes_ = 0;
        rejectUpload(500, "rename");
        return;
    }
    player_.adjustFreeBytes(-static_cast<int64_t>(uploadBytes_));
    uploadOk_ = true;
    Serial.printf("[upload] done \"%s\" %u bytes\n", uploadName_.c_str(),
                  static_cast<unsigned>(uploadBytes_));
}

void WifiUpload::handleUploadAborted() {
    if (partOpen_ && partOwner_ == requestId_ + 1) {
        Serial.printf("[upload] aborted \"%s\"\n", uploadName_.c_str());
        closePart();
    }
    uploadBytes_ = 0;
    uploadOk_ = false;
    ++requestId_; // this request ended without a final handler
}

void WifiUpload::closePart() {
    if (!partOpen_) {
        return;
    }
    partFile_.close();
    partOpen_ = false;
    if (!partPath_.empty()) {
        SD.remove(partPath_.c_str());
    }
}

void WifiUpload::handleUploadFinal() {
    if (uploadRejected_) {
        sendJson(rejectCode_,
                 std::string("{\"ok\":false,\"error\":\"") + rejectReason_ +
                     "\"}");
    } else if (!uploadOk_) {
        sendJson(400, "{\"ok\":false,\"error\":\"body\"}");
    } else {
        // The name passed isValidUploadName(), so it needs no JSON escaping.
        sendJson(200, "{\"ok\":true,\"name\":\"" + uploadName_ +
                          "\",\"bytes\":" + std::to_string(uploadBytes_) + "}");
    }
    // The reply is out: no stale result may leak into the next request, and a
    // .part this request opened but never finished is removed here.
    if (uploadStarted_ && partOpen_ && partOwner_ == requestId_ + 1) {
        closePart();
    }
    uploadOk_ = false;
    uploadRejected_ = false;
    uploadStarted_ = false;
    rejectCode_ = 0;
    rejectReason_ = nullptr;
    ++requestId_;
}

void WifiUpload::handleHealth() {
    sendJson(200, "{\"ok\":true,\"free\":" + std::to_string(player_.freeBytes()) +
                      "}");
}

void WifiUpload::handleNotFound() {
    sendJson(404, "{\"ok\":false,\"error\":\"notfound\"}");
}

void WifiUpload::sendJson(int code, const std::string &body) {
    server_.send(code, "application/json", String(body.c_str()));
}

bool WifiUpload::tokenMatches(const String &candidate) const {
    constexpr std::size_t expectedLen = sizeof(UPLOAD_TOKEN) - 1;
    if (expectedLen == 0) {
        return true; // only reachable with COMBOIO_ALLOW_EXAMPLE_SECRETS (config.h)
    }
    const std::size_t gotLen = candidate.length();
    uint8_t diff = gotLen == expectedLen ? 0 : 1;
    for (std::size_t i = 0; i < expectedLen; ++i) {
        const char got = i < gotLen ? candidate[i] : '\0';
        diff |= static_cast<uint8_t>(got) ^ static_cast<uint8_t>(UPLOAD_TOKEN[i]);
    }
    return diff == 0;
}

