#include "volume.h"

#include <cmath>
#include <limits>

namespace volume {

float levelToDb(float level, float minDb, float maxDb) {
    if (level <= 0.0f) {
        return -std::numeric_limits<float>::infinity();
    }
    // 0..1: the library's fade starts at volume 0, which it silences before the
    // curve is consulted; ramp from the silence floor up to minDb so it does not
    // jump to full level on the way.
    if (level < 1.0f) {
        return kSilenceDb + (minDb - kSilenceDb) * level;
    }
    if (level > kMaxLevel) {
        level = kMaxLevel;
    }
    return minDb + (maxDb - minDb) * (level - 1.0f) / (kMaxLevel - 1.0f);
}

float levelToGain(float level, float minDb, float maxDb) {
    if (level <= 0.0f) {
        return 0.0f;
    }
    return std::pow(10.0f, levelToDb(level, minDb, maxDb) / 20.0f);
}

float curveDb(float t, float minDb, float maxDb) {
    if (t <= 0.0f) {
        return kSilenceDb;
    }
    if (t >= 1.0f) {
        t = 1.0f;
    }
    // setVolumeCurve() promises -60..0 dB; the clamp also guards a maxDb above
    // 0 dB, which the library could not make louder anyway.
    float db = levelToDb(t * kMaxLevel, minDb, maxDb);
    if (db > 0.0f) {
        db = 0.0f;
    } else if (db < kSilenceDb) {
        db = kSilenceDb;
    }
    return db;
}

} // namespace volume
