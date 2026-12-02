// SD card playback of /natal with ESP32-audioI2S (slice 1.3).
#pragma once

#include <Arduino.h>
#include <Audio.h>
#include <SD.h>
#include <SPI.h>

#include <cstdint>
#include <atomic>
#include <string>

#include "config.h"
#include "playlist.h"

class Player {
  public:
    Player();

    // Applies the persisted settings before the first track starts.
    void begin(uint8_t volume = config::VOLUME_DEFAULT, bool shuffle = false);
    void loop();

    // Relists /natal (mp3 names, sorted) and refreshes the cached free space.
    void rescan();

    // Adjusts the cached free space after an upload (no FAT walk); the full
    // refresh happens on rescan.
    void adjustFreeBytes(int64_t delta);

    void play();
    void pause();
    void togglePause();
    // New index (or the one playback settled on); -1 when the list is empty.
    int next();
    int prev();
    // False when the index is out of range.
    bool playIndex(size_t index);

    void setVolume(uint8_t volume);
    void setShuffle(bool on);

    int index() const { return playlist_.current(); }
    std::string trackName() const;
    bool isPlaying() const { return playing_; }
    uint8_t volume() const { return volume_; }
    bool shuffle() const { return playlist_.shuffle(); }
    uint64_t freeBytes() const { return freeBytes_.load(); }
    // Current decoder sample rate; call from the main loop only.
    uint32_t sampleRate() { return audio_.getSampleRate(); }
    size_t trackCount() const { return playlist_.size(); }
    std::string trackName(size_t index) const { return playlist_.name(index); }

    // True once after any change of index, playing, volume, shuffle or count.
    bool takeChanged();

    // "decode" after one full pass of the list with no track that plays;
    // nullptr when there is none. Cleared once a track plays fine again.
    const char *takeError();

  private:
    static void onAudioInfo(Audio::msg_t msg);
    static Player *instance_;

    // Starts the current track, skipping forward while connecttoFS fails;
    // gives up after trackCount() attempts (stays paused).
    bool startCurrentWithRetries();
    bool startTrack(int index);
    void stopWithDecodeError();
    void refreshFreeSpace();
    void markChanged();
    void logState() const;
    static std::string baseName(const char *path);

    Audio audio_;
    Playlist playlist_;
    bool sdReady_ = false;
    bool loaded_ = false;
    bool playing_ = false;
    // Written from loop() and by the HTTP task (adjustFreeBytes), read by both.
    std::atomic<bool> changed_{false};
    uint8_t volume_ = config::VOLUME_DEFAULT;
    // 64-bit: not atomic on the ESP32, and the HTTP task updates it.
    std::atomic<uint64_t> freeBytes_{0};
    // Set by the audio info callback (evt_eof), acted on in loop().
    volatile bool eofPending_ = false;
    // Decode-failure bookkeeping (SPEC: stop paused after one failing pass).
    const char *error_ = nullptr;
    uint16_t consecutiveFailures_ = 0;
    // Timed grace: only a track that keeps running resets the failure count.
    uint32_t startedMs_ = 0;
    bool startPending_ = false;
};
