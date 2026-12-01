#include "wifi_upload.h"

#include <Arduino.h>
#include <WiFi.h>

#include <algorithm>
#include <cstring>

#include "player.h"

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
    if (state_ != kOff) {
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

    state_ = kConnecting;
    connectStartMs_ = millis();
    error_ = nullptr;
    changed_ = true;
    Serial.println("[wifi] connecting");
    return nullptr;
}

void WifiUpload::off() {
    if (state_ == kOff) {
        return;
    }
    disable();
    Serial.println("[wifi] off");
}

void WifiUpload::disable() {
    stopServer();
    // No wait loop: the loop() must not block (timeoutLength 0).
    WiFi.disconnect(true, false, 0);
    WiFi.mode(WIFI_OFF);
    state_ = kOff;
    ip_.clear();
    player_.rescan(); // refreshes the cached free space, stays paused
    changed_ = true;
    listRequest_ = true;
}

void WifiUpload::touch() {
    if (state_ == kConnected) {
        lastActivityMs_ = millis();
    }
}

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
    switch (state_) {
    case kConnecting:
        if (WiFi.status() == WL_CONNECTED) {
            state_ = kConnected;
            ip_.assign(WiFi.localIP().toString().c_str());
            lastActivityMs_ = now;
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
        } else if (now - lastActivityMs_ >= kIdleTimeoutMs) {
            Serial.println("[wifi] idle timeout");
            disable();
        }
        break;
    default:
        break;
    }
}

void WifiUpload::startServer() {
    // Slice 4.2: create the HTTP server (port 80) here.
}

void WifiUpload::stopServer() {
    // Slice 4.2: stop the HTTP server here.
}
