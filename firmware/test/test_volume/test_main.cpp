#include <unity.h>

#include <cmath>

#include <volume.h>

// config::VOLUME_MIN_DB / VOLUME_MAX_DB, mirrored here so the library's tests
// stay free of config.h: the mapping must work for any dB range.
namespace {

constexpr float kMinDb = -20.0f;
constexpr float kMaxDb = 0.0f;

void assertClose(float expected, float actual, float tolerance = 1e-4f) {
    TEST_ASSERT_FLOAT_WITHIN(tolerance, expected, actual);
}

float gainOf(float db) { return std::pow(10.0f, db / 20.0f); }

} // namespace

void test_zero_is_mute() {
    TEST_ASSERT_TRUE(std::isinf(volume::levelToDb(0.0f, kMinDb, kMaxDb)));
    TEST_ASSERT_TRUE(volume::levelToDb(0.0f, kMinDb, kMaxDb) < 0.0f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, volume::levelToGain(0.0f, kMinDb, kMaxDb));
}

void test_level_one_is_volume_min_db() {
    assertClose(kMinDb, volume::levelToDb(1.0f, kMinDb, kMaxDb));
    assertClose(gainOf(kMinDb), volume::levelToGain(1.0f, kMinDb, kMaxDb));
}

void test_level_21_is_volume_max_db() {
    // The stock ESP32-audioI2S curve is also 0 dB at t = 1, gain powf(10, 0) = 1.
    TEST_ASSERT_EQUAL_FLOAT(kMaxDb, volume::levelToDb(21.0f, kMinDb, kMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, volume::levelToGain(21.0f, kMinDb, kMaxDb));
}

void test_linear_in_db_between_1_and_21() {
    for (int level = 1; level <= 21; ++level) {
        const float expected =
            kMinDb + (kMaxDb - kMinDb) * (static_cast<float>(level) - 1.0f) / 20.0f;
        assertClose(expected, volume::levelToDb(static_cast<float>(level), kMinDb, kMaxDb));
        assertClose(gainOf(expected),
                    volume::levelToGain(static_cast<float>(level), kMinDb, kMaxDb));
    }
}

void test_strictly_monotonic_1_to_21() {
    for (int level = 1; level < 21; ++level) {
        const float low = static_cast<float>(level);
        const float high = static_cast<float>(level + 1);
        TEST_ASSERT_TRUE(volume::levelToDb(low, kMinDb, kMaxDb) <
                         volume::levelToDb(high, kMinDb, kMaxDb));
        TEST_ASSERT_TRUE(volume::levelToGain(low, kMinDb, kMaxDb) <
                         volume::levelToGain(high, kMinDb, kMaxDb));
    }
}

void test_out_of_range_clamps() {
    TEST_ASSERT_EQUAL_FLOAT(kMaxDb, volume::levelToDb(22.0f, kMinDb, kMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, volume::levelToGain(200.0f, kMinDb, kMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, volume::levelToGain(-3.0f, kMinDb, kMaxDb));
}

void test_below_level_one_falls_from_silence_to_min_db() {
    const float db = volume::levelToDb(0.5f, kMinDb, kMaxDb);
    TEST_ASSERT_TRUE(db > volume::kSilenceDb);
    TEST_ASSERT_TRUE(db < kMinDb);
    assertClose((volume::kSilenceDb + kMinDb) / 2.0f, db);
}

void test_curve_matches_the_levels() {
    TEST_ASSERT_EQUAL_FLOAT(kMaxDb, volume::curveDb(1.0f, kMinDb, kMaxDb));
    assertClose(kMinDb, volume::curveDb(1.0f / volume::kMaxLevel, kMinDb, kMaxDb), 1e-3f);
    assertClose(-11.0f, volume::curveDb(10.0f / volume::kMaxLevel, kMinDb, kMaxDb), 1e-3f);
    assertClose(-16.0f, volume::curveDb(5.0f / volume::kMaxLevel, kMinDb, kMaxDb), 1e-3f);
    TEST_ASSERT_EQUAL_FLOAT(volume::kSilenceDb, volume::curveDb(0.0f, kMinDb, kMaxDb));
}

void test_curve_stays_in_the_library_range_and_rises() {
    float previous = volume::kSilenceDb - 1.0f;
    for (int i = 0; i <= 100; ++i) {
        const float db = volume::curveDb(static_cast<float>(i) / 100.0f, kMinDb, kMaxDb);
        TEST_ASSERT_TRUE(db <= 0.0f);
        TEST_ASSERT_TRUE(db >= volume::kSilenceDb);
        TEST_ASSERT_TRUE(db >= previous);
        previous = db;
    }
}

void test_max_db_other_than_zero() {
    constexpr float kQuietMaxDb = -3.0f;
    assertClose(kMinDb, volume::levelToDb(1.0f, kMinDb, kQuietMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(kQuietMaxDb, volume::levelToDb(21.0f, kMinDb, kQuietMaxDb));
    assertClose(-16.5f, volume::levelToDb(11.0f, -30.0f, kQuietMaxDb));
    assertClose(gainOf(kQuietMaxDb),
                volume::levelToGain(21.0f, kMinDb, kQuietMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(kQuietMaxDb,
                            volume::curveDb(1.0f, kMinDb, kQuietMaxDb));
    for (int level = 1; level < 21; ++level) {
        TEST_ASSERT_TRUE(volume::levelToDb(static_cast<float>(level), kMinDb, kQuietMaxDb) <
                         volume::levelToDb(static_cast<float>(level + 1), kMinDb, kQuietMaxDb));
    }
}

void test_curve_clamps_to_the_library_range_even_above_zero_max_db() {
    constexpr float kHotMaxDb = 6.0f; // can never be applied: the library clamps to 0 dB
    TEST_ASSERT_EQUAL_FLOAT(0.0f, volume::curveDb(1.0f, -20.0f, kHotMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, volume::curveDb(0.9f, -20.0f, kHotMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(volume::kSilenceDb,
                            volume::curveDb(1.0f / volume::kMaxLevel, -70.0f, kHotMaxDb));
    for (int i = 0; i <= 100; ++i) {
        const float db = volume::curveDb(static_cast<float>(i) / 100.0f, -20.0f, kHotMaxDb);
        TEST_ASSERT_TRUE(db <= 0.0f);
        TEST_ASSERT_TRUE(db >= volume::kSilenceDb);
    }
}

void test_another_min_db_is_honoured() {
    assertClose(-30.0f, volume::levelToDb(1.0f, -30.0f, kMaxDb));
    assertClose(-15.0f, volume::levelToDb(11.0f, -30.0f, kMaxDb));
    TEST_ASSERT_EQUAL_FLOAT(kMaxDb, volume::levelToDb(21.0f, -30.0f, kMaxDb));
    assertClose(-30.0f, volume::curveDb(1.0f / volume::kMaxLevel, -30.0f, kMaxDb), 1e-3f);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_zero_is_mute);
    RUN_TEST(test_level_one_is_volume_min_db);
    RUN_TEST(test_level_21_is_volume_max_db);
    RUN_TEST(test_linear_in_db_between_1_and_21);
    RUN_TEST(test_strictly_monotonic_1_to_21);
    RUN_TEST(test_out_of_range_clamps);
    RUN_TEST(test_below_level_one_falls_from_silence_to_min_db);
    RUN_TEST(test_curve_matches_the_levels);
    RUN_TEST(test_curve_stays_in_the_library_range_and_rises);
    RUN_TEST(test_max_db_other_than_zero);
    RUN_TEST(test_curve_clamps_to_the_library_range_even_above_zero_max_db);
    RUN_TEST(test_another_min_db_is_honoured);
    return UNITY_END();
}
