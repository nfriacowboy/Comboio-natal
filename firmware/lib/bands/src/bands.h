// Band-energy analysis and LED level normalisation (pure C++17, host-testable).
//
// Fixed-size: kBlock mono samples per analysis, 512-point radix-2 FFT with
// precomputed tables. Nothing here allocates: the analyser uses only fixed
// arrays (window/twiddle tables built once on first use) and stack scratch.
#pragma once

#include <cstddef>
#include <cstdint>

namespace bands {

// Mono int16 samples consumed by one analyse() call.
constexpr size_t kBlock = 512;

// Raw band energies (sum of magnitude squared over the band's FFT bins).
struct Energies {
    float bass = 0.0f;   // 20-250 Hz
    float mid = 0.0f;    // 250-2000 Hz
    float treble = 0.0f; // 2000-8000 Hz
    float beat = 0.0f;   // 40-500 Hz: kick, bass line, low toms, piano left hand
};

// Hann-windowed 512-point FFT of one block; bin centre frequency is
// k * sampleRate / kBlock. Bins above Nyquist are ignored. Works for any
// sample rate in 8000-48000 Hz (22050/44100/48000 in particular).
Energies analyse(const int16_t *block, uint32_t sampleRate);

// 8-bit levels relative to each band's recent level, 0-255.
struct Levels {
    uint8_t bass = 0;
    uint8_t mid = 0;
    uint8_t treble = 0;
    bool onset = false; // bass jumped clearly above its average
};

// Per-band moving average with decay: avg = max(value, avg * kDecay), i.e.
// peak-hold that falls back slowly. A steady tone therefore settles at a
// stable level below 255; after a loud passage the average decays so a quiet
// passage recovers its level instead of staying low. A band below the noise
// floor reads 0.
class Normaliser {
  public:
    Normaliser();
    Levels update(const Energies &energies);
    void reset();

  private:
    float avg_[3];
    uint8_t level_[3];
    uint16_t sinceOnset_;
};

// Beat detection over the low band (Energies::beat), separate from the three
// LED levels so the peak LED does not depend on the peak-hold normaliser: a
// true EMA of the beat energy, a rising edge and a refractory window.
class BeatDetector {
  public:
    BeatDetector();
    void reset();

    // Feeds one analysis block; blockSeconds is kBlock / sampleRate, so the
    // time constants hold at 22050, 44100 and 48000 Hz. Returns true on a beat.
    bool update(const Energies &energies, float blockSeconds);

    // EMA of the beat energy in the same units as Energies::beat (diagnostics).
    float mean() const { return mean_; }

  private:
    float mean_;
    float previous_;
    float sinceOnset_;
};

// Inverts the PWM duty for common-anode LEDs.
uint8_t applyPolarity(uint8_t duty, bool commonAnode);

// Saturating fade step towards off: returns max(current - step, 0).
uint8_t fade(uint8_t current, uint8_t step);

} // namespace bands
