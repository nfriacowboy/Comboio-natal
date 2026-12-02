#include "ble_service.h"

#include <NimBLEAdvertising.h>
#include <NimBLECharacteristic.h>
#include <NimBLEConnInfo.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEService.h>

#include <algorithm>
#include <cstring>

#include "config.h"
#include "player.h"
#include "wifi_upload.h"

namespace {

constexpr size_t kCmdQueueLength = 8;

} // namespace

// ---------------------------------------------------------------------------
// Callbacks: they only copy bytes (or update the atomic connection state) and
// never block. Everything else runs from loop().
// ---------------------------------------------------------------------------

class BleService::ServerCallbacks : public NimBLEServerCallbacks {
  public:
    explicit ServerCallbacks(BleService *owner) : owner_(owner) {}

    void onConnect(NimBLEServer *, NimBLEConnInfo &connInfo) override {
        owner_->handleConnect(connInfo.getConnHandle());
        NimBLEDevice::startSecurity(connInfo.getConnHandle());
    }

    void onDisconnect(NimBLEServer *, NimBLEConnInfo &connInfo, int) override {
        owner_->handleDisconnect(connInfo.getConnHandle());
        NimBLEDevice::startAdvertising(); // re-advertise
    }

    void onMTUChange(uint16_t mtu, NimBLEConnInfo &) override {
        owner_->handleMtuChange(mtu);
    }

    void onAuthenticationComplete(NimBLEConnInfo &connInfo) override {
        owner_->handleAuthenticationComplete(connInfo.isEncrypted(),
                                             connInfo.isAuthenticated(),
                                             connInfo.getConnHandle());
    }

    uint32_t onPassKeyDisplay() override { return BLE_PASSKEY; }

  private:
    BleService *owner_;
};

class BleService::CmdCallbacks : public NimBLECharacteristicCallbacks {
  public:
    explicit CmdCallbacks(BleService *owner) : owner_(owner) {}

    void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &) override {
        const NimBLEAttValue value = characteristic->getValue();
        owner_->enqueueCommand(value.data(), value.size());
    }

  private:
    BleService *owner_;
};

class BleService::WifiCallbacks : public NimBLECharacteristicCallbacks {
  public:
    explicit WifiCallbacks(BleService *owner) : owner_(owner) {}

    void onWrite(NimBLECharacteristic *characteristic, NimBLEConnInfo &) override {
        // No local copy: hand the host task's value to the shared buffer before
        // clearing the characteristic value. SPEC: overwrite it with zeros of
        // the same length first.
        const NimBLEAttValue &value = characteristic->getValue();
        owner_->enqueueWifiCfg(value.data(), value.size());
        const std::size_t len =
            value.size() > kWifiCfgMaxLen ? kWifiCfgMaxLen : value.size();
        uint8_t zeros[kWifiCfgMaxLen] = {};
        characteristic->setValue(zeros, len);
        std::memset(zeros, 0, sizeof zeros);
        characteristic->setValue("");
    }

  private:
    BleService *owner_;
};

// ---------------------------------------------------------------------------

BleService::BleService(Player &player, WifiUpload &wifi)
    : player_(player), wifi_(wifi) {}

void BleService::begin() {
    cmdQueue_ = xQueueCreate(kCmdQueueLength, sizeof(CmdItem));
    if (cmdQueue_ == nullptr) {
        Serial.println("[ble] queue allocation failed");
        return;
    }

    NimBLEDevice::init(config::BLE_DEVICE_NAME);
    NimBLEDevice::setMTU(config::BLE_MTU);
    NimBLEDevice::setSecurityAuth(true, true, true); // bonding + MITM + SC
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
    NimBLEDevice::setSecurityPasskey(BLE_PASSKEY);

    server_ = NimBLEDevice::createServer();
    if (server_ == nullptr) {
        Serial.println("[ble] server creation failed");
        return;
    }
    server_->setCallbacks(new ServerCallbacks(this));

    NimBLEService *service = server_->createService(config::BLE_SERVICE_UUID);
    if (service == nullptr) {
        Serial.println("[ble] service creation failed");
        return;
    }

    NimBLECharacteristic *cmdChar = service->createCharacteristic(
        config::BLE_CMD_UUID,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC |
            NIMBLE_PROPERTY::WRITE_AUTHEN,
        kCmdMaxLen);
    cmdChar->setCallbacks(new CmdCallbacks(this));

    wifiChar_ = service->createCharacteristic(
        config::BLE_WIFICFG_UUID,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC |
            NIMBLE_PROPERTY::WRITE_AUTHEN,
        kWifiCfgMaxLen);
    wifiChar_->setCallbacks(new WifiCallbacks(this));

    statusChar_ = service->createCharacteristic(
        config::BLE_STATUS_UUID,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
            NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::NOTIFY);
    statusChar_->setValue("");

    listChar_ = service->createCharacteristic(
        config::BLE_LIST_UUID, NIMBLE_PROPERTY::NOTIFY);

    // The 128-bit service UUID does not fit next to the name in the 31-byte
    // advertising packet: name in the advertisement, UUID in the scan response.
    NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
    advertising->setName(config::BLE_DEVICE_NAME);
    advertising->enableScanResponse(true);
    advertising->addServiceUUID(config::BLE_SERVICE_UUID);
    advertising->start();

    Serial.printf("[ble] advertising as %s (MTU %u, passkey set)\n",
                  config::BLE_DEVICE_NAME, static_cast<unsigned>(config::BLE_MTU));
}

// ---------------------------------------------------------------------------
// NimBLE host task side: atomics and fixed buffers only
// ---------------------------------------------------------------------------

void BleService::enqueueCommand(const uint8_t *data, std::size_t len) {
    if (cmdQueue_ == nullptr || data == nullptr || len == 0) {
        return;
    }
    CmdItem item{};
    item.len = static_cast<uint8_t>(len > kCmdMaxLen ? kCmdMaxLen : len);
    std::memcpy(item.data, data, item.len);
    if (xQueueSend(cmdQueue_, &item, 0) != pdTRUE) {
        ++droppedCommands_;
        Serial.printf("[ble] command queue full, dropped (total %lu)\n",
                      static_cast<unsigned long>(droppedCommands_));
    }
}

void BleService::enqueueWifiCfg(const uint8_t *data, std::size_t len) {
    if (data == nullptr || len == 0) {
        return;
    }
    const std::size_t copyLen = len > kWifiCfgMaxLen ? kWifiCfgMaxLen : len;
    bool dropped = false;
    taskENTER_CRITICAL(&wifiMux_);
    if (wifiReady_) {
        dropped = true;
    } else {
        std::memcpy(wifiData_, data, copyLen);
        wifiLen_ = static_cast<uint8_t>(copyLen);
        wifiReady_ = true;
    }
    taskEXIT_CRITICAL(&wifiMux_);
    if (dropped) {
        ++droppedWifiCfg_;
        Serial.printf("[ble] wifi config dropped (total %lu)\n",
                      static_cast<unsigned long>(droppedWifiCfg_));
    }
}

void BleService::handleConnect(uint16_t connHandle) {
    peerHandle_.store(connHandle);
    authenticated_.store(false);
    mtu_.store(kMinMtu);
    connectMs_.store(millis());
    connectEvent_.store(true);
}

void BleService::handleDisconnect(uint16_t connHandle) {
    (void)connHandle;
    authenticated_.store(false);
    peerHandle_.store(kNoPeer);
    disconnectEvent_.store(true);
}

void BleService::handleAuthenticationComplete(bool encrypted, bool authenticated,
                                              uint16_t connHandle) {
    if (!encrypted || !authenticated) {
        Serial.println("[ble] link not encrypted+authenticated, disconnecting");
        if (server_ != nullptr) {
            server_->disconnect(connHandle, BLE_ERR_AUTH_FAIL);
        }
        return;
    }
    peerHandle_.store(connHandle);
    authenticated_.store(true);
    authEvent_.store(true);
}

void BleService::handleMtuChange(uint16_t mtu) {
    if (mtu > mtu_.load()) {
        mtu_.store(mtu);
    }
}

// ---------------------------------------------------------------------------
// Main loop side
// ---------------------------------------------------------------------------

void BleService::loop() {
    serviceConnectionEvents();
    if (player_.takeChanged()) {
        statusPending_ = true;
    }
    if (const char *playerErr = player_.takeError()) {
        pendingErr_ = playerErr;
        statusPending_ = true;
    }
    if (wifi_.takeChanged()) {
        statusPending_ = true;
    }
    if (const char *wifiErr = wifi_.takeError()) {
        pendingErr_ = wifiErr;
        statusPending_ = true;
    }
    if (wifi_.takeListRequest()) {
        startList();
        statusPending_ = true;
    }
    processCommand();
    processWifiCfg();
    if (listActive_) {
        stepList();
    }
    if (statusPending_) {
        sendStatus();
    }
    checkPairingTimeout();
}

void BleService::serviceConnectionEvents() {
    if (connectEvent_.exchange(false)) {
        listActive_ = false;
        listIndex_ = 0;
        statusPending_ = false;
        pendingErr_ = nullptr;
        pairingTimedOut_ = false;
        statusNextMs_ = 0;
        Serial.println("[ble] peer connected, requesting security");
    }
    if (authEvent_.exchange(false)) {
        statusPending_ = true; // greet the peer with a fresh STATUS
        pairingTimedOut_ = false;
        Serial.println("[ble] peer authenticated");
    }
    if (disconnectEvent_.exchange(false)) {
        listActive_ = false;
        listIndex_ = 0;
        statusPending_ = false;
        pendingErr_ = nullptr;
        pairingTimedOut_ = false;
        Serial.println("[ble] peer disconnected");
    }
}

void BleService::checkPairingTimeout() {
    if (peerHandle_.load() == kNoPeer || authenticated_.load() || pairingTimedOut_) {
        return;
    }
    if (millis() - connectMs_.load() < kPairingTimeoutMs) {
        return;
    }
    pairingTimedOut_ = true;
    Serial.println("[ble] pairing timeout, disconnecting");
    if (server_ != nullptr) {
        server_->disconnect(peerHandle_.load(), BLE_ERR_AUTH_FAIL);
    }
}

void BleService::processCommand() {
    if (cmdQueue_ == nullptr) {
        return;
    }
    CmdItem item{};
    if (xQueueReceive(cmdQueue_, &item, 0) != pdTRUE) {
        return;
    }
    execute(protocol::parseCommand(item.data, item.len));
    std::memset(item.data, 0, sizeof item.data);
}

void BleService::execute(const protocol::Command &command) {
    // Playback stays paused while the upload Wi-Fi is on (SPEC).
    if (wifi_.state() != WifiUpload::kOff) {
        switch (command.type) {
        case protocol::CmdType::Play:
        case protocol::CmdType::Next:
        case protocol::CmdType::Prev:
        case protocol::CmdType::PlayIdx:
            pendingErr_ = "wifi";
            statusPending_ = true;
            return;
        default:
            break;
        }
    }

    const char *error = nullptr;
    switch (command.type) {
    case protocol::CmdType::Play:
        player_.play();
        break;
    case protocol::CmdType::Pause:
        player_.pause();
        break;
    case protocol::CmdType::Next:
        player_.next();
        break;
    case protocol::CmdType::Prev:
        player_.prev();
        break;
    case protocol::CmdType::Vol:
        player_.setVolume(static_cast<uint8_t>(command.value));
        break;
    case protocol::CmdType::PlayIdx:
        if (command.value < 0 ||
            static_cast<std::size_t>(command.value) >= player_.trackCount()) {
            error = "range";
        } else {
            player_.playIndex(static_cast<std::size_t>(command.value));
        }
        break;
    case protocol::CmdType::List:
        startList();
        break;
    case protocol::CmdType::Leds:
        setLeds(command.value != 0);
        break;
    case protocol::CmdType::Shuffle:
        player_.setShuffle(command.value != 0);
        break;
    case protocol::CmdType::Wifi:
        if (command.value != 0) {
            error = wifi_.on();
        } else {
            wifi_.off(); // the LIST request is picked up in loop()
        }
        break;
    case protocol::CmdType::Space:
        break; // free space is already cached in the player
    case protocol::CmdType::Invalid:
        error = command.error != nullptr ? command.error : "unknown";
        break;
    }

    if (const char *playerErr = player_.takeError()) {
        if (error == nullptr) {
            error = playerErr;
        }
    }
    if (error != nullptr) {
        pendingErr_ = error;
    }
    statusPending_ = true;
}

void BleService::processWifiCfg() {
    uint8_t local[kWifiCfgMaxLen] = {};
    uint8_t len = 0;
    bool ready = false;
    taskENTER_CRITICAL(&wifiMux_);
    if (wifiReady_) {
        len = wifiLen_;
        std::memcpy(local, wifiData_, len);
        std::memset(wifiData_, 0, sizeof wifiData_);
        wifiLen_ = 0;
        wifiReady_ = false;
        ready = true;
    }
    taskEXIT_CRITICAL(&wifiMux_);
    if (!ready) {
        return;
    }

    std::string ssid;
    std::string pass;
    const char *error = nullptr;
    const bool valid = protocol::parseWifiCfg(local, len, ssid, pass, error);
    std::memset(local, 0, sizeof local);

    if (!valid) {
        pendingErr_ = "wificfg";
    } else {
        onWifiCredentials(ssid, pass);
    }
    std::fill(ssid.begin(), ssid.end(), '\0');
    std::fill(pass.begin(), pass.end(), '\0');
    ssid.clear();
    pass.clear();
    statusPending_ = true;
}

void BleService::onWifiCredentials(std::string &ssid, std::string &pass) {
    // Stored in NVS; never logged and never echoed back in STATUS.
    if (!wifi_.storeCredentials(ssid, pass)) {
        pendingErr_ = "wificfg";
    }
    std::fill(ssid.begin(), ssid.end(), '\0');
    std::fill(pass.begin(), pass.end(), '\0');
    ssid.clear();
    pass.clear();
    Serial.println("[ble] wifi credentials received");
}

void BleService::sendStatus() {
    if (statusChar_ == nullptr) {
        statusPending_ = false;
        return;
    }
    if (!canNotify()) {
        return; // keep it pending until an authenticated peer is there
    }
    const uint32_t now = millis();
    if (static_cast<int32_t>(now - statusNextMs_) < 0) {
        return;
    }
    const std::string json = buildStatusJson(pendingErr_);
    statusChar_->setValue(reinterpret_cast<const uint8_t *>(json.data()), json.size());
    if (!statusChar_->notify(reinterpret_cast<const uint8_t *>(json.data()),
                             json.size(), peerHandle_.load())) {
        statusNextMs_ = now + kStatusRetryMs; // keep pending
        return;
    }
    statusPending_ = false;
    pendingErr_ = nullptr;
}

std::string BleService::buildStatusJson(const char *err) const {
    protocol::Status status;
    status.index = player_.index();
    status.track = player_.trackName();
    status.playing = player_.isPlaying();
    status.volume = player_.volume();
    status.leds = leds_;
    status.shuffle = player_.shuffle();
    status.wifi = wifi_.state();
    status.freeBytes = player_.freeBytes();
    if (status.wifi == WifiUpload::kConnected) {
        status.ip = wifi_.ip();
    }
    if (err != nullptr) {
        status.err = err;
    }
    const uint16_t mtu = peerMtu();
    const std::size_t budget = mtu > 3 ? static_cast<std::size_t>(mtu - 3) : 20;
    return protocol::buildStatus(status, budget);
}

void BleService::startList() {
    listActive_ = true;
    listIndex_ = 0;
    listNextMs_ = millis();
}

void BleService::stepList() {
    if (!canNotify() || listChar_ == nullptr) {
        listActive_ = false;
        return;
    }
    const uint32_t now = millis();
    if (static_cast<int32_t>(now - listNextMs_) < 0) {
        return;
    }

    bool sent = false;
    if (listIndex_ < player_.trackCount()) {
        const std::string line = protocol::buildListLine(
            listIndex_, player_.trackName(listIndex_));
        sent = listChar_->notify(reinterpret_cast<const uint8_t *>(line.data()),
                                 line.size(), peerHandle_.load());
        if (sent) {
            ++listIndex_;
        }
    } else {
        const char *end = protocol::listEnd();
        sent = listChar_->notify(reinterpret_cast<const uint8_t *>(end),
                                 std::strlen(end), peerHandle_.load());
        if (sent) {
            listActive_ = false;
            return;
        }
    }
    // The same line (or END) is retried on the next tick when not sent.
    listNextMs_ = now + kListIntervalMs;
}

bool BleService::canNotify() const {
    return authenticated_.load() && peerHandle_.load() != kNoPeer &&
           statusChar_ != nullptr;
}

uint16_t BleService::peerMtu() const {
    uint16_t mtu = 0;
    const uint16_t handle = peerHandle_.load();
    if (server_ != nullptr && handle != kNoPeer) {
        mtu = server_->getPeerMTU(handle);
    }
    if (mtu == 0) {
        mtu = mtu_.load();
    }
    return mtu < kMinMtu ? kMinMtu : mtu;
}
