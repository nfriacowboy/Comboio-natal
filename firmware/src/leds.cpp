#include "leds.h"

#include <esp_log.h>

#include <cstddef>

#include "config.h"

// ESP32-audioI2S 4.0.1 declares this hook at Audio.h:38 as
//   void audio_process_raw_samples(int32_t* outBuff, int16_t validSamples)
// with __attribute__((weak)) and an empty stub in Audio.cpp:47. Audio.h is
// deliberately NOT included here: its weak attribute would attach to this
// definition and the linker could keep the library's stub instead.
void audio_process_raw_samples(int32_t *outBuff, int16_t validSamples);

namespace {

constexpr const char *kTag = "leds";

// One analysis block: the mono samples plus the rate they were captured at.
// Kept here (not in leds.h) so the queue item type stays private.
struct Block {
    int16_t samples[bands::kBlock];
    uint32_t sampleRate;
};

// Hook state. The audio task writes these; only begin() sets the pointers.
Block gBlock;
std::size_t gFill = 0;
QueueHandle_t gQueue = nullptr;
std::atomic<uint32_t> *gSampleRate = nullptr;
std::atomic<uint32_t> gDropped{0};

} // namespace

// ESP32-audioI2S weak hook: interleaved L/R int32 words, pre-volume. The
// decoder stores 16-bit PCM shifted left by 16 (mp3_decoder.cpp: "outbuf[i] =
// ((int32_t)pcm16[i]) << 16"), so the high half is the sample.
//
// Bounded, non-blocking copy only: no logging, no locks, no allocation, no
// floating point and the buffer is never written.
void audio_process_raw_samples(int32_t *outBuff, int16_t validSamples) {
    if (gQueue == nullptr || outBuff == nullptr || validSamples < 2) {
        return;
    }
    const std::size_t words = static_cast<std::size_t>(validSamples);
    for (std::size_t i = 0; i + 1 < words; i += 2) {
        const int64_t left = static_cast<int64_t>(outBuff[i]);
        const int64_t right = static_cast<int64_t>(outBuff[i + 1]);
        // (left + right) / 2, then >> 16: int64 keeps the sum from overflowing.
        gBlock.samples[gFill++] = static_cast<int16_t>((left + right) >> 17);
        if (gFill < bands::kBlock) {
            continue;
        }
        gBlock.sampleRate = gSampleRate->load(std::memory_order_relaxed);
        if (xQueueSend(gQueue, &gBlock, 0) != pdTRUE) {
            gDropped.fetch_add(1, std::memory_order_relaxed);
        }
        gFill = 0;
    }
}

Leds::Leds() = default;

void Leds::begin() {
    if (queue_ != nullptr) {
        return;
    }
    ledcAttach(config::LED_BASS_PIN, config::LED_PWM_FREQ_HZ,
               config::LED_PWM_RESOLUTION_BITS);
    ledcAttach(config::LED_MID_PIN, config::LED_PWM_FREQ_HZ,
               config::LED_PWM_RESOLUTION_BITS);
    ledcAttach(config::LED_TREBLE_PIN, config::LED_PWM_FREQ_HZ,
               config::LED_PWM_RESOLUTION_BITS);
    ledcAttach(config::LED_PEAK_PIN, config::LED_PWM_FREQ_HZ,
               config::LED_PWM_RESOLUTION_BITS);
    writeAllOff();

    queue_ = xQueueCreate(kQueueDepth, sizeof(Block));
    if (queue_ == nullptr) {
        ESP_LOGE(kTag, "block queue allocation failed");
        return;
    }
    gSampleRate = &sampleRate_;
    gQueue = queue_;

    if (xTaskCreatePinnedToCore(&Leds::taskEntry, "leds", kTaskStackBytes, this,
                                kTaskPriority, &task_, kTaskCore) != pdPASS) {
        ESP_LOGE(kTag, "analysis task creation failed");
        gQueue = nullptr;
        vQueueDelete(queue_);
        queue_ = nullptr;
    }
}

void Leds::taskEntry(void *arg) {
    static_cast<Leds *>(arg)->run();
    vTaskDelete(nullptr);
}

void Leds::run() {
    Block block;
    uint32_t analysed = 0;

    for (;;) {
        const bool got =
            xQueueReceive(queue_, &block, pdMS_TO_TICKS(kTickMs)) == pdTRUE;

        if (!enabled_.load(std::memory_order_relaxed)) {
            writeAllOff();
            normaliser_.reset();
            peakOn_ = false;
            for (uint8_t &level : level_) {
                level = 0;
            }
            continue;
        }

        if (!playing_.load(std::memory_order_relaxed)) {
            fadeTick();
            normaliser_.reset();
            if (peakOn_) {
                peakOn_ = false;
                writePeak(false);
            }
            continue;
        }

        if (got) {
            const bands::Energies energies =
                bands::analyse(block.samples, block.sampleRate);
            const bands::Levels levels = normaliser_.update(energies);
            level_[0] = levels.bass;
            level_[1] = levels.mid;
            level_[2] = levels.treble;
            writeChannel(config::LED_BASS_PIN, level_[0]);
            writeChannel(config::LED_MID_PIN, level_[1]);
            writeChannel(config::LED_TREBLE_PIN, level_[2]);

            if (levels.onset) {
                peakOn_ = true;
                peakStartMs_ = millis();
                writePeak(true);
            }
            if (++analysed == 100) {
                const UBaseType_t freeWords = uxTaskGetStackHighWaterMark(nullptr);
                ESP_LOGD(kTag, "stack high-water mark: %u bytes free",
                         static_cast<unsigned>(freeWords * sizeof(StackType_t)));
            }
        }

        if (peakOn_ && millis() - peakStartMs_ >= kPeakMs) {
            peakOn_ = false;
            writePeak(false);
        }
    }
}

void Leds::fadeTick() {
    const uint8_t pins[3] = {config::LED_BASS_PIN, config::LED_MID_PIN,
                             config::LED_TREBLE_PIN};
    for (std::size_t i = 0; i < 3; ++i) {
        if (level_[i] == 0) {
            continue; // already dark: no need to touch the PWM channel
        }
        level_[i] = bands::fade(level_[i], kFadeStep);
        writeChannel(pins[i], level_[i]);
    }
}

void Leds::writeChannel(uint8_t pin, uint8_t level) {
    ledcWrite(pin, bands::applyPolarity(level, config::LED_COMMON_ANODE != 0));
}

void Leds::writePeak(bool on) {
    ledcWrite(config::LED_PEAK_PIN,
              bands::applyPolarity(on ? 255 : 0, config::LED_COMMON_ANODE != 0));
}

void Leds::writeAllOff() {
    writeChannel(config::LED_BASS_PIN, 0);
    writeChannel(config::LED_MID_PIN, 0);
    writeChannel(config::LED_TREBLE_PIN, 0);
    writePeak(false);
}

void Leds::setEnabled(bool on) {
    if (enabled_.exchange(on, std::memory_order_relaxed) == on) {
        return; // unchanged: nothing to do
    }
    if (!on) {
        // Off now, not on the next task tick.
        writeAllOff();
    }
}

void Leds::setPlaying(bool playing) {
    playing_.store(playing, std::memory_order_relaxed);
}

uint32_t Leds::droppedBlocks() const {
    return gDropped.load(std::memory_order_relaxed);
}
