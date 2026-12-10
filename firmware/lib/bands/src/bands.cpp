#include "bands.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace bands {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr size_t kN = kBlock;

// Precomputed once, no allocation: Hann window and the N/2 twiddle factors
// used by the iterative radix-2 butterflies.
struct Tables {
    std::array<float, kN> window{};
    std::array<float, kN / 2> cos{};
    std::array<float, kN / 2> sin{};

    Tables() {
        for (size_t i = 0; i < kN; ++i) {
            window[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(i) /
                                               static_cast<float>(kN - 1));
        }
        for (size_t k = 0; k < kN / 2; ++k) {
            const float angle = -2.0f * kPi * static_cast<float>(k) / static_cast<float>(kN);
            cos[k] = std::cos(angle);
            sin[k] = std::sin(angle);
        }
    }
};

const Tables &tables() {
    static const Tables t;
    return t;
}

// In-place iterative radix-2 Cooley-Tukey FFT, bit-reversal then butterflies.
void fft(std::array<float, kN> &re, std::array<float, kN> &im) {
    const Tables &t = tables();

    for (size_t i = 1, j = 0; i < kN; ++i) {
        size_t bit = kN >> 1;
        for (; (j & bit) != 0; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }

    for (size_t len = 2; len <= kN; len <<= 1) {
        const size_t half = len >> 1;
        const size_t step = kN / len;
        for (size_t start = 0; start < kN; start += len) {
            for (size_t k = 0; k < half; ++k) {
                const float wr = t.cos[k * step];
                const float wi = t.sin[k * step];
                const size_t a = start + k;
                const size_t b = a + half;
                const float tr = re[b] * wr - im[b] * wi;
                const float ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
    }
}

// Adds the magnitude squared of every bin whose centre frequency falls in
// [loHz, hiHz) to the given band. Bins of kN/2 and above (Nyquist and above)
// are never visited.
void addBand(const std::array<float, kN> &re, const std::array<float, kN> &im,
             uint32_t sampleRate, uint32_t loHz, uint32_t hiHz, float &out) {
    // 1 / N^2 keeps the magnitudes independent of the FFT size.
    constexpr float kScale = 1.0f / (static_cast<float>(kN) * static_cast<float>(kN));
    for (size_t k = 1; k < kN / 2; ++k) {
        const uint32_t hz = static_cast<uint32_t>(k * sampleRate / kN);
        if (hz >= loHz && hz < hiHz) {
            out += (re[k] * re[k] + im[k] * im[k]) * kScale;
        }
    }
}

} // namespace

Energies analyse(const int16_t *block, uint32_t sampleRate) {
    Energies result;
    if (block == nullptr || sampleRate == 0) {
        return result;
    }

    const Tables &t = tables();
    std::array<float, kN> re{};
    std::array<float, kN> im{};

    for (size_t i = 0; i < kN; ++i) {
        re[i] = static_cast<float>(block[i]) * t.window[i];
    }

    fft(re, im);

    addBand(re, im, sampleRate, 20, 250, result.bass);
    addBand(re, im, sampleRate, 250, 2000, result.mid);
    addBand(re, im, sampleRate, 2000, 8000, result.treble);
    addBand(re, im, sampleRate, 40, 500, result.beat);
    return result;
}

namespace {

// Per-block decay of the peak-hold average (about 1.2 s time constant at
// 44.1 kHz, where a 512-sample block lasts ~11.6 ms).
constexpr float kDecay = 0.99f;
// A band holding its own average reads this level, so a steady tone settles
// below 255 and only a clear jump towards the top.
constexpr float kLevelScale = 180.0f;
// Below this energy a band is treated as silence (about -100 dBFS per bin).
constexpr float kNoiseFloor = 1.0f;
// Bass must exceed this multiple of its average to count as an onset.
constexpr float kOnsetFactor = 2.5f;
// Blocks to wait after an onset before another one can fire (~90 ms).
constexpr uint16_t kOnsetRefractory = 8;

uint8_t toLevel(float ratio) {
    const float scaled = ratio * kLevelScale;
    if (scaled <= 0.0f) {
        return 0;
    }
    if (scaled >= 255.0f) {
        return 255;
    }
    return static_cast<uint8_t>(scaled);
}

} // namespace

Normaliser::Normaliser() { reset(); }

void Normaliser::reset() {
    for (size_t i = 0; i < 3; ++i) {
        avg_[i] = 0.0f;
        level_[i] = 0;
    }
    sinceOnset_ = kOnsetRefractory;
}

Levels Normaliser::update(const Energies &energies) {
    const float values[3] = {energies.bass, energies.mid, energies.treble};
    const float previousBassAvg = avg_[0];

    Levels out;
    for (size_t i = 0; i < 3; ++i) {
        const float value = values[i] > 0.0f ? values[i] : 0.0f;
        avg_[i] = std::max(value, avg_[i] * kDecay);
        level_[i] = avg_[i] > kNoiseFloor ? toLevel(value / avg_[i]) : 0;
    }

    out.bass = level_[0];
    out.mid = level_[1];
    out.treble = level_[2];

    const bool loudBass = energies.bass > kNoiseFloor &&
                          energies.bass >= previousBassAvg * kOnsetFactor;
    if (loudBass && sinceOnset_ >= kOnsetRefractory) {
        out.onset = true;
        sinceOnset_ = 0;
    } else {
        if (sinceOnset_ < UINT16_MAX) {
            ++sinceOnset_;
        }
        out.onset = false;
    }

    return out;
}

namespace {

// A beat needs energy above this multiple of the EMA: a real jump, not the
// ripple of a steady tone (~5 dB above the running average).
constexpr float kBeatThreshold = 1.5f;
// EMA time constant of the beat energy: about one second, i.e. a few bars of a
// Christmas song at 120 BPM, so the threshold follows the song's level.
constexpr float kBeatTimeConstantS = 1.0f;
// Minimum spacing between two beats: ~170 ms, just above the 167 ms of 180 BPM,
// and longer than a drum hit, so one hit fires once.
constexpr float kBeatRefractoryS = 0.17f;
// Below this energy (about -80 dBFS summed over the 40-500 Hz bins) nothing is
// a beat: silence and background noise never flash the LED, even when the sum
// over ~5 bins fluctuates.
constexpr float kBeatNoiseFloor = 10.0f;

} // namespace

BeatDetector::BeatDetector() { reset(); }

void BeatDetector::reset() {
    mean_ = 0.0f;
    previous_ = 0.0f;
    sinceOnset_ = kBeatRefractoryS; // ready on the first loud block
}

bool BeatDetector::update(const Energies &energies, float blockSeconds) {
    if (blockSeconds <= 0.0f) {
        return false;
    }
    const float energy = energies.beat > 0.0f ? energies.beat : 0.0f;
    const bool beat = energy > kBeatNoiseFloor && energy > mean_ * kBeatThreshold &&
                      energy > previous_ && sinceOnset_ >= kBeatRefractoryS;

    const float alpha = std::min(1.0f, blockSeconds / kBeatTimeConstantS);
    mean_ += alpha * (energy - mean_);
    // Saturate: it only has to remember that the refractory window is over.
    sinceOnset_ = beat ? 0.0f : std::min(sinceOnset_ + blockSeconds, kBeatRefractoryS);
    previous_ = energy;
    return beat;
}

uint8_t applyPolarity(uint8_t duty, bool commonAnode) {
    return commonAnode ? static_cast<uint8_t>(255 - duty) : duty;
}

uint8_t fade(uint8_t current, uint8_t step) {
    return current > step ? static_cast<uint8_t>(current - step) : 0;
}

} // namespace bands
