#include "player.h"

#include <esp_random.h>

#include <volume.h>

namespace {

constexpr uint32_t kSdFrequencyHz = 10000000; // 10 MHz: plenty for mp3, tolerant of wiring
constexpr uint32_t kDecodeGraceMs = 2000;     // a track that runs this long is fine

} // namespace

Player *Player::instance_ = nullptr;

Player::Player() : playlist_(config::MAX_TRACKS, config::MAX_NAME_LEN) {}

void Player::begin(uint8_t volume, bool shuffle) {
    volume_ = volume < config::VOLUME_MIN   ? config::VOLUME_MIN
              : volume > config::VOLUME_MAX ? config::VOLUME_MAX
                                            : volume;
    SPI.begin(config::SD_SCK_PIN, config::SD_MISO_PIN, config::SD_MOSI_PIN,
              config::SD_CS_PIN);
    sdReady_ = SD.begin(config::SD_CS_PIN, SPI, kSdFrequencyHz);
    if (!sdReady_) {
        Serial.println("[player] SD mount failed");
    }

    audio_.setPinout(config::I2S_BCLK_PIN, config::I2S_LRC_PIN, config::I2S_DOUT_PIN);
    // Volume 0-21 linear in dB (lib/volume): 21 is the stock maximum (0 dB, gain
    // 1.0), 1 is config::VOLUME_MIN_DB. setVolume's `curve` argument is obsolete.
    audio_.setVolumeSteps(config::VOLUME_MAX);
    audio_.setVolumeCurve([](float t) {
        return volume::curveDb(t, config::VOLUME_MIN_DB, config::VOLUME_MAX_DB);
    });
    audio_.setVolume(volume_);
    instance_ = this;
    Audio::audio_info_callback = &Player::onAudioInfo;

    rescan();
    if (shuffle) {
        playlist_.setShuffle(true, esp_random());
    }
    if (trackCount() > 0) {
        // SPEC: with shuffle saved on, boot starts on a random track.
        const size_t start =
            playlist_.shuffle() ? static_cast<size_t>(esp_random() % trackCount()) : 0;
        playlist_.select(start);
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
    if (!playing_ || !loaded_) {
        return;
    }
    if (audio_.isRunning()) {
        if (startPending_ && millis() - startedMs_ >= kDecodeGraceMs) {
            // The track kept running well past the start: the list works again.
            startPending_ = false;
            consecutiveFailures_ = 0;
            error_ = nullptr;
        }
        return;
    }
    // Decoder stopped without an EOF event (corrupt file, read error).
    // A paused player has playing_ == false, so pause does not land here.
    Serial.println("[player] decoder stopped unexpectedly");
    ++consecutiveFailures_;
    if (playlist_.empty() || consecutiveFailures_ >= playlist_.size()) {
        stopWithDecodeError();
        return;
    }
    next();
}

void Player::rescan() {
    const std::string previous = trackName();
    if (loaded_ || playing_ || audio_.isRunning()) {
        audio_.stopSong();
    }
    loaded_ = false;
    playing_ = false;
    error_ = nullptr;
    consecutiveFailures_ = 0;
    startPending_ = false;
    startedMs_ = 0;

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
    error_ = nullptr;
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
    error_ = nullptr;
    playlist_.next();
    startCurrentWithRetries();
    return playlist_.current();
}

int Player::prev() {
    if (playlist_.empty()) {
        return -1;
    }
    error_ = nullptr;
    playlist_.prev();
    startCurrentWithRetries();
    return playlist_.current();
}

bool Player::playIndex(size_t index) {
    if (!playlist_.select(index)) {
        return false;
    }
    error_ = nullptr;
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
    if (!changed_.exchange(false)) {
        return false;
    }
    logState();
    return true;
}

const char *Player::takeError() {
    const char *error = error_;
    error_ = nullptr;
    return error;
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
            startedMs_ = millis();
            startPending_ = true;
            markChanged();
            return true;
        }
        ++consecutiveFailures_;
        playlist_.next(); // skip the unplayable file
    }
    loaded_ = false;
    playing_ = false;
    error_ = "decode";
    markChanged();
    return false;
}

void Player::stopWithDecodeError() {
    if (playing_ || loaded_ || audio_.isRunning()) {
        audio_.stopSong();
    }
    loaded_ = false;
    playing_ = false;
    startPending_ = false;
    error_ = "decode";
    Serial.println("[player] no playable track, stopped");
    markChanged();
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

void Player::adjustFreeBytes(int64_t delta) {
    uint64_t current = freeBytes_.load();
    uint64_t next = current;
    do {
        if (delta < 0) {
            const uint64_t used = static_cast<uint64_t>(-delta);
            next = used > current ? 0 : current - used;
        } else {
            next = current + static_cast<uint64_t>(delta);
        }
    } while (!freeBytes_.compare_exchange_weak(current, next));
    // Runs on the HTTP task: atomics only, no Serial and no playlist access.
    changed_.store(true);
}

void Player::refreshFreeSpace() {
    freeBytes_.store(sdReady_ ? SD.totalBytes() - SD.usedBytes() : 0);
}

void Player::markChanged() { changed_.store(true); }

void Player::logState() const {
    Serial.printf("[player] idx=%d \"%s\" playing=%d vol=%u sh=%d free=%llu\n",
                  index(), trackName().c_str(), playing_ ? 1 : 0,
                  static_cast<unsigned>(volume_), shuffle() ? 1 : 0,
                  static_cast<unsigned long long>(freeBytes_.load()));
}

std::string Player::baseName(const char *path) {
    if (path == nullptr) {
        return std::string();
    }
    const std::string full(path);
    const size_t slash = full.find_last_of('/');
    return slash == std::string::npos ? full : full.substr(slash + 1);
}
