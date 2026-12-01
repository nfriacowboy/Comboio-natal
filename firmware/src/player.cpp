#include "player.h"

#include <esp_random.h>

namespace {

constexpr uint32_t kSdFrequencyHz = 10000000; // 10 MHz: plenty for mp3, tolerant of wiring

} // namespace

Player *Player::instance_ = nullptr;

Player::Player() : playlist_(config::MAX_TRACKS, config::MAX_NAME_LEN) {}

void Player::begin() {
    SPI.begin(config::SD_SCK_PIN, config::SD_MISO_PIN, config::SD_MOSI_PIN,
              config::SD_CS_PIN);
    sdReady_ = SD.begin(config::SD_CS_PIN, SPI, kSdFrequencyHz);
    if (!sdReady_) {
        Serial.println("[player] SD mount failed");
    }

    audio_.setPinout(config::I2S_BCLK_PIN, config::I2S_LRC_PIN, config::I2S_DOUT_PIN);
    audio_.setVolume(config::VOLUME_DEFAULT);
    instance_ = this;
    Audio::audio_info_callback = &Player::onAudioInfo;

    rescan();
    if (trackCount() > 0) {
        playlist_.select(0);
        startCurrentWithRetries();
    }
}

void Player::loop() {
    audio_.loop();
    if (eofPending_) {
        eofPending_ = false;
        Serial.println("[player] end of track");
        next();
        return;
    }
    // Decoder stopped without an EOF event (corrupt file, read error).
    // A paused player has playing_ == false, so pause does not land here.
    if (playing_ && loaded_ && !audio_.isRunning()) {
        Serial.println("[player] decoder stopped unexpectedly");
        next();
    }
}

void Player::rescan() {
    const std::string previous = trackName();
    if (loaded_ || playing_ || audio_.isRunning()) {
        audio_.stopSong();
    }
    loaded_ = false;
    playing_ = false;

    if (!sdReady_) {
        sdReady_ = SD.begin(config::SD_CS_PIN, SPI, kSdFrequencyHz);
        if (sdReady_) {
            Serial.println("[player] SD mounted");
        }
    }

    playlist_.clear();
    if (sdReady_) {
        File dir = SD.open(config::MUSIC_DIR);
        if (dir && dir.isDirectory()) {
            for (File entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
                if (!entry.isDirectory()) {
                    playlist_.add(baseName(entry.path()));
                }
                entry.close();
            }
        }
        dir.close();
        playlist_.sort();
        // Keep the track that was playing (by name) selected; stay paused.
        const int found = playlist_.indexOf(previous);
        if (found >= 0) {
            playlist_.select(static_cast<size_t>(found));
        }
    }
    refreshFreeSpace();
    markChanged();
}

void Player::play() {
    if (playlist_.empty() || playing_) {
        return;
    }
    if (loaded_ && audio_.pauseResume()) {
        playing_ = true;
        markChanged();
        return;
    }
    loaded_ = false;
    startCurrentWithRetries();
}

void Player::pause() {
    if (!playing_) {
        return;
    }
    if (audio_.pauseResume()) {
        playing_ = false;
        markChanged();
    }
}

void Player::togglePause() {
    if (playing_) {
        pause();
    } else {
        play();
    }
}

int Player::next() {
    if (playlist_.empty()) {
        return -1;
    }
    playlist_.next();
    startCurrentWithRetries();
    return playlist_.current();
}

int Player::prev() {
    if (playlist_.empty()) {
        return -1;
    }
    playlist_.prev();
    startCurrentWithRetries();
    return playlist_.current();
}

bool Player::playIndex(size_t index) {
    if (!playlist_.select(index)) {
        return false;
    }
    loaded_ = false;
    startCurrentWithRetries();
    return true;
}

void Player::setVolume(uint8_t volume) {
    const uint8_t clamped = volume < config::VOLUME_MIN   ? config::VOLUME_MIN
                            : volume > config::VOLUME_MAX ? config::VOLUME_MAX
                                                          : volume;
    if (clamped == volume_) {
        return;
    }
    volume_ = clamped;
    audio_.setVolume(volume_);
    markChanged();
}

void Player::setShuffle(bool on) {
    if (on == playlist_.shuffle()) {
        return;
    }
    playlist_.setShuffle(on, esp_random());
    markChanged();
}

bool Player::takeChanged() {
    const bool changed = changed_;
    changed_ = false;
    return changed;
}

std::string Player::trackName() const {
    const int idx = playlist_.current();
    return idx < 0 ? std::string() : playlist_.name(static_cast<size_t>(idx));
}

void Player::onAudioInfo(Audio::msg_t msg) {
    if (msg.e == Audio::evt_eof && instance_ != nullptr) {
        instance_->eofPending_ = true;
    }
}

bool Player::startCurrentWithRetries() {
    if (playlist_.empty()) {
        loaded_ = false;
        playing_ = false;
        return false;
    }
    const size_t attempts = playlist_.size();
    for (size_t i = 0; i < attempts; ++i) {
        if (startTrack(playlist_.current())) {
            loaded_ = true;
            playing_ = true;
            markChanged();
            return true;
        }
        playlist_.next(); // skip the unplayable file
    }
    loaded_ = false;
    playing_ = false;
    markChanged();
    return false;
}

bool Player::startTrack(int index) {
    if (!sdReady_ || index < 0 || static_cast<size_t>(index) >= playlist_.size()) {
        return false;
    }
    const std::string path =
        std::string(config::MUSIC_DIR) + "/" + playlist_.name(static_cast<size_t>(index));
    if (!audio_.connecttoFS(SD, path.c_str())) {
        Serial.printf("[player] cannot play %s\n", path.c_str());
        return false;
    }
    return true;
}

void Player::refreshFreeSpace() {
    freeBytes_ = sdReady_ ? SD.totalBytes() - SD.usedBytes() : 0;
}

void Player::markChanged() {
    changed_ = true;
    logState();
}

void Player::logState() const {
    Serial.printf("[player] idx=%d \"%s\" playing=%d vol=%u sh=%d free=%llu\n",
                  index(), trackName().c_str(), playing_ ? 1 : 0,
                  static_cast<unsigned>(volume_), shuffle() ? 1 : 0,
                  static_cast<unsigned long long>(freeBytes_));
}

std::string Player::baseName(const char *path) {
    if (path == nullptr) {
        return std::string();
    }
    const std::string full(path);
    const size_t slash = full.find_last_of('/');
    return slash == std::string::npos ? full : full.substr(slash + 1);
}
