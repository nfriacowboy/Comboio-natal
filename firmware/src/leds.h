// Band LEDs: decoded-PCM tap -> core-0 analysis task -> PWM (slice 3.2).
//
// The weak hook audio_process_raw_samples() (defined in leds.cpp) only
// downmixes and copies: no work, logging, locks or allocation in it. The
// analysis runs in a task on core 0, below the audio task on the same core.
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <cstdint>

#include "bands.h"

class Leds {
  public:
    Leds();

    // Attaches the four PWM channels and starts the analysis task.
    void begin();

    // LEDS:ON|OFF. Disabled: every output off (for the configured polarity)
    // and no analysis until it is enabled again.
    void setEnabled(bool on);
    bool enabled() const { return enabled_.load(std::memory_order_relaxed); }

    // Paused, stopped or Wi-Fi mode: fade all channels to 0 and reset the
    // normaliser; playing again starts from a clean average.
    void setPlaying(bool playing);
    bool playing() const { return playing_.load(std::memory_order_relaxed); }

    // Sample rate of the current stream, cached by Player::loop(). The audio
    // hook never calls into Audio, it reads this atomic.
    void setSampleRate(uint32_t rate) {
        if (sampleRate_.load(std::memory_order_relaxed) != rate) {
            sampleRate_.store(rate, std::memory_order_relaxed);
        }
    }
    uint32_t sampleRate() const {
        return sampleRate_.load(std::memory_order_relaxed);
    }

    // Blocks the audio hook dropped because the queue was full.
    uint32_t droppedBlocks() const;

  private:
    static constexpr uint32_t kTaskStackBytes = 8192; // bands::analyse ~4 KB
    static constexpr UBaseType_t kTaskPriority = 1;   // below the audio task (2)
    static constexpr BaseType_t kTaskCore = 0;
    static constexpr uint32_t kTickMs = 20;           // fade/timer granularity
    static constexpr uint8_t kFadeStep = 10;          // 255 -> 0 in ~26 ticks
    static constexpr UBaseType_t kQueueDepth = 2;

    static void taskEntry(void *arg);
    void run();
    void fadeTick();
    // Peak: config::LED_PEAK_HOLD_MS at full after a beat, then a fade of about
    // config::LED_PEAK_FADE_MS with bands::fade (no hard cut).
    void updatePeak(uint32_t nowMs);
    // One line every kDiagMs from this task only (never from the audio hook).
    void logDiagnostics(uint32_t nowMs, uint32_t sampleRate);
    void writeChannel(uint8_t pin, uint8_t level);
    void writePeakLevel(uint8_t level);
    void writeAllOff();

    QueueHandle_t queue_ = nullptr;
    TaskHandle_t task_ = nullptr;
    bands::Normaliser normaliser_;
    bands::BeatDetector beatDetector_;
    std::atomic<bool> enabled_{false}; // main loop feeds the persisted flag
    std::atomic<bool> playing_{false};
    std::atomic<uint32_t> sampleRate_{44100};

    // Task-only state (the analysis runs here; the audio hook only enqueues).
    uint8_t level_[3] = {};
    uint8_t peakLevel_ = 0;
    bool peakHolding_ = false;
    uint32_t peakStartMs_ = 0;
    uint32_t peakFadeMs_ = 0;
    uint32_t onsetCount_ = 0;
    float lastBeat_ = 0.0f;
    uint32_t diagStartMs_ = 0;
};
