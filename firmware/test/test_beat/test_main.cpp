#include <unity.h>

#include <cmath>
#include <cstdint>

#include <bands.h>

// Beat detector on synthetic pulse trains, through analyse() + BeatDetector.
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kPulseS = 0.1f; // 100 ms hit, longer than one 11.6 ms block

struct Run {
    int onsets = 0; // beats counted in the segment
    int pulses = 0; // pulse starts in the segment
};

// Fills one block with the 80 Hz train at absolute time t0: amplitude inside a
// pulse, quietAmp between pulses. Phase follows absolute time, not the block.
void fillBlock(int16_t *block, float t0, float amp, float bpm, uint32_t sampleRate) {
    const float period = 60.0f / bpm;
    const bool inPulse = std::fmod(t0, period) < kPulseS;
    const float a = inPulse ? amp : 0.0f;
    for (size_t i = 0; i < bands::kBlock; ++i) {
        const float t = t0 + static_cast<float>(i) / static_cast<float>(sampleRate);
        block[i] = static_cast<int16_t>(a * std::sin(2.0f * kPi * 80.0f * t));
    }
}

// Feeds [startS, startS + seconds) to the detector and counts what happened.
Run feed(bands::BeatDetector &detector, float amp, float bpm, float startS,
         float seconds, uint32_t sampleRate = 44100) {
    const float blockS = static_cast<float>(bands::kBlock) / static_cast<float>(sampleRate);
    const float period = 60.0f / bpm;
    int16_t block[bands::kBlock];
    Run run;
    const int blocks = static_cast<int>(seconds / blockS);
    for (int b = 0; b < blocks; ++b) {
        const float t0 = startS + static_cast<float>(b) * blockS;
        fillBlock(block, t0, amp, bpm, sampleRate);
        if (detector.update(bands::analyse(block, sampleRate), blockS)) {
            ++run.onsets;
        }
        const float phase = std::fmod(t0, period);
        if (phase < blockS) {
            ++run.pulses;
        }
    }
    return run;
}

// A train from silence, first second excluded so the EMA has settled.
Run runTrain(float amp, float bpm, float seconds, uint32_t sampleRate = 44100) {
    bands::BeatDetector detector;
    feed(detector, amp, bpm, 0.0f, 1.2f, sampleRate); // settle
    return feed(detector, amp, bpm, 1.2f, seconds - 1.2f, sampleRate);
}

void feedTone(int16_t *block, float freq, uint32_t sampleRate, float amplitude) {
    for (size_t i = 0; i < bands::kBlock; ++i) {
        block[i] = static_cast<int16_t>(amplitude * std::sin(2.0f * kPi * freq *
                                                             static_cast<float>(i) /
                                                             static_cast<float>(sampleRate)));
    }
}

} // namespace

void test_beat_band_covers_40_to_500_hz() {
    int16_t block[bands::kBlock];
    feedTone(block, 80.0f, 44100, 8000.0f);
    const float low = bands::analyse(block, 44100).beat;
    TEST_ASSERT_TRUE(low > 100.0f);
    feedTone(block, 400.0f, 44100, 8000.0f);
    TEST_ASSERT_TRUE(bands::analyse(block, 44100).beat > 100.0f);
    feedTone(block, 1000.0f, 44100, 8000.0f);
    // A 1 kHz tone only leaks into the band through the window's sidelobes.
    TEST_ASSERT_TRUE(bands::analyse(block, 44100).beat < low / 100.0f);
}

void test_120_bpm_fires_on_every_pulse_44100() {
    const Run r = runTrain(8000.0f, 120.0f, 3.0f);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(3, r.pulses);
    TEST_ASSERT_EQUAL_INT(r.pulses, r.onsets);
}

void test_60_bpm_fires_on_every_pulse_44100() {
    const Run r = runTrain(8000.0f, 60.0f, 4.0f);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(2, r.pulses);
    TEST_ASSERT_EQUAL_INT(r.pulses, r.onsets);
}

void test_180_bpm_fires_on_every_pulse_44100() {
    const Run r = runTrain(8000.0f, 180.0f, 3.0f);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(4, r.pulses);
    TEST_ASSERT_EQUAL_INT(r.pulses, r.onsets);
}

void test_120_bpm_fires_on_every_pulse_22050() {
    const Run r = runTrain(8000.0f, 120.0f, 3.0f, 22050);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(3, r.pulses);
    TEST_ASSERT_EQUAL_INT(r.pulses, r.onsets);
}

void test_continuous_tone_fires_at_most_once() {
    bands::BeatDetector detector;
    const float blockS = static_cast<float>(bands::kBlock) / 44100.0f;
    int16_t block[bands::kBlock];
    int onsets = 0;
    const int blocks = static_cast<int>(3.0f / blockS);
    for (int b = 0; b < blocks; ++b) {
        feedTone(block, 80.0f, 44100, 8000.0f);
        if (detector.update(bands::analyse(block, 44100), blockS)) {
            ++onsets;
        }
    }
    TEST_ASSERT_LESS_OR_EQUAL_INT(1, onsets);
}

void test_silence_never_fires() {
    bands::BeatDetector detector;
    const float blockS = static_cast<float>(bands::kBlock) / 44100.0f;
    int16_t block[bands::kBlock] = {};
    int onsets = 0;
    const int blocks = static_cast<int>(3.0f / blockS);
    for (int b = 0; b < blocks; ++b) {
        if (detector.update(bands::analyse(block, 44100), blockS)) {
            ++onsets;
        }
    }
    TEST_ASSERT_EQUAL_INT(0, onsets);
}

void test_noise_below_the_floor_never_fires() {
    bands::BeatDetector detector;
    const float blockS = static_cast<float>(bands::kBlock) / 44100.0f;
    int16_t block[bands::kBlock];
    int onsets = 0;
    uint32_t seed = 12345;
    const int blocks = static_cast<int>(3.0f / blockS);
    for (int b = 0; b < blocks; ++b) {
        for (size_t i = 0; i < bands::kBlock; ++i) {
            seed = seed * 1664525u + 1013904223u; // LCG, uniform int16 noise
            block[i] = static_cast<int16_t>(static_cast<int>(seed >> 16) % 41 - 20);
        }
        if (detector.update(bands::analyse(block, 44100), blockS)) {
            ++onsets;
        }
    }
    TEST_ASSERT_EQUAL_INT(0, onsets);
}

void test_quiet_train_after_loud_train_fires_within_two_seconds() {
    const float bpm = 120.0f;
    bands::BeatDetector detector;
    feed(detector, 8000.0f, bpm, 0.0f, 3.0f);            // loud train
    const Run quiet = feed(detector, 4000.0f, bpm, 3.0f, 2.0f); // half amplitude
    TEST_ASSERT_GREATER_OR_EQUAL_INT(3, quiet.pulses);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(2, quiet.onsets);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_beat_band_covers_40_to_500_hz);
    RUN_TEST(test_120_bpm_fires_on_every_pulse_44100);
    RUN_TEST(test_60_bpm_fires_on_every_pulse_44100);
    RUN_TEST(test_180_bpm_fires_on_every_pulse_44100);
    RUN_TEST(test_120_bpm_fires_on_every_pulse_22050);
    RUN_TEST(test_continuous_tone_fires_at_most_once);
    RUN_TEST(test_silence_never_fires);
    RUN_TEST(test_noise_below_the_floor_never_fires);
    RUN_TEST(test_quiet_train_after_loud_train_fires_within_two_seconds);
    return UNITY_END();
}
