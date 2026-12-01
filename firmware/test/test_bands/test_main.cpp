#include <unity.h>

#include <cmath>
#include <cstdint>
#include <initializer_list>

#include <bands.h>

namespace {

constexpr float kPi = 3.14159265358979323846f;

// Fills one block with a sine of the given frequency and amplitude.
void sine(int16_t *block, float freq, uint32_t sampleRate, float amplitude = 8000.0f) {
    for (size_t i = 0; i < bands::kBlock; ++i) {
        const float sample = amplitude * std::sin(2.0f * kPi * freq *
                                                  static_cast<float>(i) /
                                                  static_cast<float>(sampleRate));
        block[i] = static_cast<int16_t>(sample);
    }
}

void silence(int16_t *block) {
    for (size_t i = 0; i < bands::kBlock; ++i) {
        block[i] = 0;
    }
}

enum class Band { Bass, Mid, Treble };

// The expected band must carry at least ten times the energy of the other two.
void verifyTone(float freq, uint32_t sampleRate, Band expected) {
    int16_t block[bands::kBlock];
    sine(block, freq, sampleRate);
    const bands::Energies e = bands::analyse(block, sampleRate);

    const float wanted = expected == Band::Bass   ? e.bass
                         : expected == Band::Mid  ? e.mid
                                                  : e.treble;
    TEST_ASSERT_TRUE(wanted > 0.0f);
    if (expected != Band::Bass) {
        TEST_ASSERT_GREATER_THAN_FLOAT(10.0f * e.bass, wanted);
    }
    if (expected != Band::Mid) {
        TEST_ASSERT_GREATER_THAN_FLOAT(10.0f * e.mid, wanted);
    }
    if (expected != Band::Treble) {
        TEST_ASSERT_GREATER_THAN_FLOAT(10.0f * e.treble, wanted);
    }
}

} // namespace

void test_100hz_bass_22050() { verifyTone(100.0f, 22050, Band::Bass); }
void test_1khz_mid_22050() { verifyTone(1000.0f, 22050, Band::Mid); }
void test_5khz_treble_22050() { verifyTone(5000.0f, 22050, Band::Treble); }

void test_100hz_bass_44100() { verifyTone(100.0f, 44100, Band::Bass); }
void test_1khz_mid_44100() { verifyTone(1000.0f, 44100, Band::Mid); }
void test_5khz_treble_44100() { verifyTone(5000.0f, 44100, Band::Treble); }

void test_100hz_bass_48000() { verifyTone(100.0f, 48000, Band::Bass); }
void test_1khz_mid_48000() { verifyTone(1000.0f, 48000, Band::Mid); }
void test_5khz_treble_48000() { verifyTone(5000.0f, 48000, Band::Treble); }

// The low end of the supported range: 8 kHz has a 15.6 Hz bin spacing, so the
// 20 Hz bass edge falls inside the first bin and most bass bins stay below
// 250 Hz.
void test_100hz_bass_8000() { verifyTone(100.0f, 8000, Band::Bass); }

void test_silence_is_zero() {
    int16_t block[bands::kBlock];
    silence(block);
    for (uint32_t rate : {22050u, 44100u, 48000u}) {
        const bands::Energies e = bands::analyse(block, rate);
        TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, e.bass);
        TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, e.mid);
        TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, e.treble);
    }

    bands::Normaliser n;
    for (int i = 0; i < 10; ++i) {
        const bands::Levels l = n.update(bands::analyse(block, 44100));
        TEST_ASSERT_EQUAL_UINT8(0, l.bass);
        TEST_ASSERT_EQUAL_UINT8(0, l.mid);
        TEST_ASSERT_EQUAL_UINT8(0, l.treble);
        TEST_ASSERT_FALSE(l.onset);
    }
}

void test_steady_tone_level_stable() {
    int16_t block[bands::kBlock];
    sine(block, 100.0f, 44100);
    const bands::Energies e = bands::analyse(block, 44100);

    bands::Normaliser n;
    bands::Levels l;
    for (int i = 0; i < 50; ++i) {
        l = n.update(e);
    }
    const uint8_t settled = l.bass;
    TEST_ASSERT_TRUE(settled > 100);
    TEST_ASSERT_TRUE(settled < 255);

    for (int i = 0; i < 50; ++i) {
        l = n.update(e);
    }
    TEST_ASSERT_UINT8_WITHIN(2, settled, l.bass);
}

void test_quiet_after_loud_recovers() {
    int16_t loudBlock[bands::kBlock];
    int16_t quietBlock[bands::kBlock];
    sine(loudBlock, 100.0f, 44100, 8000.0f);
    sine(quietBlock, 100.0f, 44100, 1000.0f);
    const bands::Energies loud = bands::analyse(loudBlock, 44100);
    const bands::Energies quiet = bands::analyse(quietBlock, 44100);

    bands::Normaliser n;
    bands::Levels l;
    for (int i = 0; i < 50; ++i) {
        l = n.update(loud);
    }
    const uint8_t loudLevel = l.bass;
    TEST_ASSERT_TRUE(loudLevel > 100);

    l = n.update(quiet);
    TEST_ASSERT_TRUE(l.bass < loudLevel / 4);

    for (int i = 0; i < 500; ++i) {
        l = n.update(quiet);
    }
    TEST_ASSERT_TRUE(l.bass > 150); // decayed average, not stuck low
}

void test_onset_fires_on_step_from_silence() {
    int16_t sil[bands::kBlock];
    int16_t bassBlock[bands::kBlock];
    silence(sil);
    sine(bassBlock, 100.0f, 44100);
    const bands::Energies loud = bands::analyse(bassBlock, 44100);

    bands::Normaliser n;
    for (int i = 0; i < 20; ++i) {
        TEST_ASSERT_FALSE(n.update(bands::analyse(sil, 44100)).onset);
    }

    TEST_ASSERT_TRUE(n.update(loud).onset);
    for (int i = 0; i < 7; ++i) { // refractory period, counted in blocks
        TEST_ASSERT_FALSE(n.update(loud).onset);
    }
}

void test_onset_respects_refractory_on_repeated_jumps() {
    bands::Normaliser n;
    float energy = 1.0e6f;
    bands::Energies e{energy, 0.0f, 0.0f};
    TEST_ASSERT_TRUE(n.update(e).onset);

    for (int i = 0; i < 7; ++i) {
        energy *= 3.0f; // would jump 3x every block without a refractory
        e = {energy, 0.0f, 0.0f};
        TEST_ASSERT_FALSE(n.update(e).onset);
    }

    bool fired = false;
    for (int i = 0; i < 3; ++i) {
        energy *= 3.0f;
        e = {energy, 0.0f, 0.0f};
        fired = n.update(e).onset || fired;
    }
    TEST_ASSERT_TRUE(fired);
}

void test_onset_returns_after_decay() {
    bands::Normaliser n;
    const bands::Energies loud{4.0e6f, 0.0f, 0.0f};
    TEST_ASSERT_TRUE(n.update(loud).onset);

    const bands::Energies zero{0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 150; ++i) {
        TEST_ASSERT_FALSE(n.update(zero).onset);
    }
    TEST_ASSERT_TRUE(n.update(loud).onset);
}

void test_reset_clears_levels() {
    bands::Normaliser n;
    const bands::Energies loud{4.0e6f, 0.0f, 0.0f};
    n.update(loud);
    n.reset();

    const bands::Levels l = n.update({0.0f, 0.0f, 0.0f});
    TEST_ASSERT_EQUAL_UINT8(0, l.bass);
    TEST_ASSERT_EQUAL_UINT8(0, l.mid);
    TEST_ASSERT_EQUAL_UINT8(0, l.treble);
    TEST_ASSERT_FALSE(l.onset);
    TEST_ASSERT_TRUE(n.update(loud).onset);
}

void test_apply_polarity() {
    TEST_ASSERT_EQUAL_UINT8(0, bands::applyPolarity(0, false));
    TEST_ASSERT_EQUAL_UINT8(255, bands::applyPolarity(255, false));
    TEST_ASSERT_EQUAL_UINT8(100, bands::applyPolarity(100, false));
    TEST_ASSERT_EQUAL_UINT8(255, bands::applyPolarity(0, true));
    TEST_ASSERT_EQUAL_UINT8(0, bands::applyPolarity(255, true));
    TEST_ASSERT_EQUAL_UINT8(155, bands::applyPolarity(100, true));
}

void test_fade() {
    TEST_ASSERT_EQUAL_UINT8(0, bands::fade(0, 0));
    TEST_ASSERT_EQUAL_UINT8(0, bands::fade(0, 10));
    TEST_ASSERT_EQUAL_UINT8(0, bands::fade(10, 10));
    TEST_ASSERT_EQUAL_UINT8(0, bands::fade(10, 20)); // step larger than level
    TEST_ASSERT_EQUAL_UINT8(245, bands::fade(255, 10));
    TEST_ASSERT_EQUAL_UINT8(0, bands::fade(255, 255));
    TEST_ASSERT_EQUAL_UINT8(200, bands::fade(200, 0));
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_100hz_bass_22050);
    RUN_TEST(test_1khz_mid_22050);
    RUN_TEST(test_5khz_treble_22050);
    RUN_TEST(test_100hz_bass_44100);
    RUN_TEST(test_1khz_mid_44100);
    RUN_TEST(test_5khz_treble_44100);
    RUN_TEST(test_100hz_bass_48000);
    RUN_TEST(test_1khz_mid_48000);
    RUN_TEST(test_5khz_treble_48000);
    RUN_TEST(test_100hz_bass_8000);
    RUN_TEST(test_silence_is_zero);
    RUN_TEST(test_steady_tone_level_stable);
    RUN_TEST(test_quiet_after_loud_recovers);
    RUN_TEST(test_onset_fires_on_step_from_silence);
    RUN_TEST(test_onset_respects_refractory_on_repeated_jumps);
    RUN_TEST(test_onset_returns_after_decay);
    RUN_TEST(test_reset_clears_levels);
    RUN_TEST(test_apply_polarity);
    RUN_TEST(test_fade);
    return UNITY_END();
}
