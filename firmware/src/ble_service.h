// NimBLE control service: CMD/WIFICFG in, STATUS/LIST out (slice 2.2).
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

#include "protocol.h"

class Player;
class WifiUpload;
class NimBLEServer;
class NimBLECharacteristic;

class BleService {
  public:
    BleService(Player &player, WifiUpload &wifi);

    void begin();
    // Reacts to connection events, drains one queued command per call and paces
    // the LIST transfer; never blocks.
    void loop();

    // LED state reported in STATUS; slice 3 drives the actual LEDs.
    void setLeds(bool on) { leds_ = on; }
    bool leds() const { return leds_; }

  private:
    static constexpr uint16_t kNoPeer = 0xFFFF;
    static constexpr uint16_t kMinMtu = 23;
    static constexpr std::size_t kCmdMaxLen = 64;
    static constexpr std::size_t kWifiCfgMaxLen = 96;
    static constexpr uint32_t kListIntervalMs = 15;
    static constexpr uint32_t kStatusRetryMs = 15;
    static constexpr uint32_t kPairingTimeoutMs = 30000;

    struct CmdItem {
        uint8_t len;
        uint8_t data[kCmdMaxLen];
    };

    class ServerCallbacks;
    class CmdCallbacks;
    class WifiCallbacks;

    // Called from the NimBLE host task through the callback classes: they only
    // copy bytes or update the atomic connection state.
    void enqueueCommand(const uint8_t *data, std::size_t len);
    void enqueueWifiCfg(const uint8_t *data, std::size_t len);
    void handleConnect(uint16_t connHandle);
    void handleDisconnect(uint16_t connHandle);
    void handleAuthenticationComplete(bool encrypted, bool authenticated,
                                      uint16_t connHandle);
    void handleMtuChange(uint16_t mtu);

    // loop()-side reactions to the host-task events.
    void serviceConnectionEvents();
    void checkPairingTimeout();
    void processCommand();
    void processWifiCfg();
    void execute(const protocol::Command &command);
    // Stores the credentials in NVS and wipes every temporary (slice 4.1).
    void onWifiCredentials(std::string &ssid, std::string &pass);

    void sendStatus();
    std::string buildStatusJson(const char *err) const;
    void startList();
    void stepList();

    bool canNotify() const;
    uint16_t peerMtu() const;

    Player &player_;
    WifiUpload &wifi_;
    NimBLEServer *server_ = nullptr;
    NimBLECharacteristic *wifiChar_ = nullptr;
    NimBLECharacteristic *statusChar_ = nullptr;
    NimBLECharacteristic *listChar_ = nullptr;
    QueueHandle_t cmdQueue_ = nullptr;

    // Connection state: written by the NimBLE host task, read by loop().
    std::atomic<uint16_t> peerHandle_{kNoPeer};
    std::atomic<bool> authenticated_{false};
    std::atomic<uint16_t> mtu_{kMinMtu};
    std::atomic<uint32_t> connectMs_{0};
    std::atomic<bool> connectEvent_{false};
    std::atomic<bool> disconnectEvent_{false};
    std::atomic<bool> authEvent_{false};

    // WIFICFG one-slot buffer shared between the host task and loop().
    uint8_t wifiData_[kWifiCfgMaxLen] = {};
    uint8_t wifiLen_ = 0;
    bool wifiReady_ = false;
    portMUX_TYPE wifiMux_ = portMUX_INITIALIZER_UNLOCKED;
    uint32_t droppedWifiCfg_ = 0;

    // Host-task counters (written only by the NimBLE host task).
    uint32_t droppedCommands_ = 0;

    // loop()-only state.
    bool statusPending_ = false;
    const char *pendingErr_ = nullptr;
    uint32_t statusNextMs_ = 0;
    bool leds_ = false;
    bool pairingTimedOut_ = false;
    bool listActive_ = false;
    std::size_t listIndex_ = 0;
    uint32_t listNextMs_ = 0;
};
