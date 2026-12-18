#include <unity.h>
#include <cstdint>
#include <limits>
#include "AppAudioUtils.hpp"

using namespace app::audio_utils;

void setUp(void) {}
void tearDown(void) {}

/* Audio sample conversion */

void test_convert_positive_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(1, convert_sample(65536));
}

void test_convert_negative_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(-1, convert_sample(-65536));
}

void test_convert_zero_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(0, convert_sample(0));
}

void test_convert_maximum_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(INT16_MAX, convert_sample(INT32_MAX));
}

void test_convert_minimum_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(INT16_MIN, convert_sample(INT32_MIN));
}

void test_convert_negative_fraction(void)
{
    TEST_ASSERT_EQUAL_INT16(-1, convert_sample(-1));
}

/* Segmented audio window */

void test_append_left_channel(void)
{
    int16_t pcm[2][3] = {};
    const int32_t mic[] = {65536, 999 * 65536, -65536, 888 * 65536};
    const size_t used = append_frames<3, 6>(pcm, 0, mic, 2);
    TEST_ASSERT_EQUAL_UINT(2, used);
    TEST_ASSERT_EQUAL_INT16(1, pcm[0][0]);
    TEST_ASSERT_EQUAL_INT16(-1, pcm[0][1]);
    TEST_ASSERT_EQUAL_INT16(0, pcm[0][2]);
}

void test_append_across_chunks(void)
{
    int16_t pcm[2][3] = {{1, 2, 0}, {}};
    const int32_t mic[] = {3 * 65536, 0, 4 * 65536, 0};
    const size_t used = append_frames<3, 6>(pcm, 2, mic, 2);
    TEST_ASSERT_EQUAL_UINT(4, used);
    TEST_ASSERT_EQUAL_INT16(3, pcm[0][2]);
    TEST_ASSERT_EQUAL_INT16(4, pcm[1][0]);
}

void test_append_stops_at_window_end(void)
{
    int16_t pcm[2][3] = {{1, 2, 3}, {4, 5, 0}};
    const int32_t mic[] = {6 * 65536, 0, 7 * 65536, 0};
    const size_t used = append_frames<3, 6>(pcm, 5, mic, 2);
    TEST_ASSERT_EQUAL_UINT(6, used);
    TEST_ASSERT_EQUAL_INT16(6, pcm[1][2]);
    TEST_ASSERT_EQUAL_INT16(1, pcm[0][0]);
}

void test_full_window_no_overwrite(void)
{
    int16_t pcm[2][3] = {{1, 2, 3}, {4, 5, 6}};
    const int32_t mic[] = {99 * 65536, 0};
    const size_t used = append_frames<3, 6>(pcm, 6, mic, 1);
    TEST_ASSERT_EQUAL_UINT(6, used);
    TEST_ASSERT_EQUAL_INT16(1, pcm[0][0]);
    TEST_ASSERT_EQUAL_INT16(6, pcm[1][2]);
}

void test_one_second_window(void)
{
    static int16_t pcm[8][2000];
    int32_t mic[512] = {};
    size_t used = 0;
    for (size_t block = 0; block < 63; ++block)
    {
        for (size_t i = 0; i < 256; ++i)
            mic[2 * i] = static_cast<int32_t>(block * 256 + i) * 65536;

        used = append_frames<2000, 16000>(pcm, used, mic, 256);
        if (block == 61)
            TEST_ASSERT_EQUAL_UINT(15872, used);
    }
    TEST_ASSERT_EQUAL_UINT(16000, used);
    TEST_ASSERT_EQUAL_INT16(1999, pcm[0][1999]);
    TEST_ASSERT_EQUAL_INT16(2000, pcm[1][0]);
    TEST_ASSERT_EQUAL_INT16(15999, pcm[7][1999]);
}

void test_read_samples_in_order(void)
{
    const int16_t pcm[2][3] = {{1, 2, 3}, {4, 5, 6}};
    float output[6] = {};
    const float expected[] = {1, 2, 3, 4, 5, 6};
    const int status = read_samples<3, 6>(pcm, 0, 6, output);
    TEST_ASSERT_EQUAL_INT(0, status);
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(expected, output, 6);
}

void test_read_across_chunks(void)
{
    const int16_t pcm[2][3] = {{1, 2, 3}, {4, 5, 6}};
    float output[3] = {};
    const float expected[] = {3, 4, 5};
    const int status = read_samples<3, 6>(pcm, 2, 3, output);
    TEST_ASSERT_EQUAL_INT(0, status);
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(expected, output, 3);
}

void test_read_invalid_offset(void)
{
    const int16_t pcm[2][3] = {};
    float output = 99;
    const int status = read_samples<3, 6>(pcm, 7, 1, &output);
    TEST_ASSERT_EQUAL_INT(-1, status);
    TEST_ASSERT_EQUAL_FLOAT(99, output);
}

void test_read_invalid_length(void)
{
    const int16_t pcm[2][3] = {};
    float output = 99;
    const int status = read_samples<3, 6>(pcm, 5, 2, &output);
    TEST_ASSERT_EQUAL_INT(-1, status);
    TEST_ASSERT_EQUAL_FLOAT(99, output);
}

void test_read_oversized_length(void)
{
    const int16_t pcm[2][3] = {};
    float output = 99;
    const int status = read_samples<3, 6>(
        pcm, 1, std::numeric_limits<size_t>::max(), &output);
    TEST_ASSERT_EQUAL_INT(-1, status);
    TEST_ASSERT_EQUAL_FLOAT(99, output);
}

void test_read_empty_at_end(void)
{
    const int16_t pcm[2][3] = {};
    const int status = read_samples<3, 6>(pcm, 6, 0, nullptr);
    TEST_ASSERT_EQUAL_INT(0, status);
}

/* I2S read validation */

void test_valid_audio_read(void)
{
    TEST_ASSERT_TRUE(valid_audio_read(true, 2048, 2048, 2, 2));
}

void test_short_audio_read(void)
{
    TEST_ASSERT_FALSE(valid_audio_read(true, 1024, 2048, 0, 0));
}

void test_failed_audio_read(void)
{
    TEST_ASSERT_FALSE(valid_audio_read(false, 2048, 2048, 0, 0));
}

void test_audio_overflow(void)
{
    TEST_ASSERT_FALSE(valid_audio_read(true, 2048, 2048, 2, 3));
}

/* Classification */

constexpr float threshold = 0.6f;

void test_crying_above_threshold(void)
{
    TEST_ASSERT_TRUE(is_crying(0.8f, 0.2f, threshold));
}

void test_crying_at_threshold(void)
{
    TEST_ASSERT_TRUE(is_crying(0.6f, 0.4f, threshold));
}

void test_crying_below_threshold(void)
{
    TEST_ASSERT_FALSE(is_crying(0.59f, 0.41f, threshold));
}

void test_crying_highest_but_below_threshold(void)
{
    TEST_ASSERT_FALSE(is_crying(0.55f, 0.45f, threshold));
}

void test_noise_above_threshold(void)
{
    TEST_ASSERT_FALSE(is_crying(0.2f, 0.8f, threshold));
}

void test_equal_classification_scores(void)
{
    TEST_ASSERT_FALSE(is_crying(0.5f, 0.5f, threshold));
}

void test_tie_at_threshold(void)
{
    TEST_ASSERT_FALSE(is_crying(0.6f, 0.6f, threshold));
}

void test_noise_higher_than_cry_at_threshold(void)
{
    TEST_ASSERT_FALSE(is_crying(0.6f, 0.7f, threshold));
}

/* Crying state and callback */

void test_crying_started(void)
{
    bool crying = false;
    bool reported_state = false;
    int callback_count = 0;
    update_crying_state(true, crying, [&](bool state)
    {
        TEST_ASSERT_TRUE(crying);
        reported_state = state;
        ++callback_count;
    });
    TEST_ASSERT_TRUE(crying);
    TEST_ASSERT_TRUE(reported_state);
    TEST_ASSERT_EQUAL_INT(1, callback_count);
}

void test_crying_continued(void)
{
    bool crying = true;
    int callback_count = 0;
    update_crying_state(true, crying, [&](bool) { ++callback_count; });
    TEST_ASSERT_TRUE(crying);
    TEST_ASSERT_EQUAL_INT(0, callback_count);
}

void test_crying_stopped(void)
{
    bool crying = true;
    bool reported_state = true;
    int callback_count = 0;
    update_crying_state(false, crying, [&](bool state)
    {
        TEST_ASSERT_FALSE(crying);
        reported_state = state;
        ++callback_count;
    });
    TEST_ASSERT_FALSE(crying);
    TEST_ASSERT_FALSE(reported_state);
    TEST_ASSERT_EQUAL_INT(1, callback_count);
}

void test_no_crying_continued(void)
{
    bool crying = false;
    int callback_count = 0;
    update_crying_state(false, crying, [&](bool) { ++callback_count; });
    TEST_ASSERT_FALSE(crying);
    TEST_ASSERT_EQUAL_INT(0, callback_count);
}

void test_empty_callback(void)
{
    bool crying = false;
    update_crying_state(true, crying, nullptr);
    TEST_ASSERT_TRUE(crying);
    update_crying_state(false, crying, nullptr);
    TEST_ASSERT_FALSE(crying);
}

/* Test runner */

static int run_tests(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_convert_positive_sample);
    RUN_TEST(test_convert_negative_sample);
    RUN_TEST(test_convert_zero_sample);
    RUN_TEST(test_convert_maximum_sample);
    RUN_TEST(test_convert_minimum_sample);
    RUN_TEST(test_convert_negative_fraction);
    RUN_TEST(test_append_left_channel);
    RUN_TEST(test_append_across_chunks);
    RUN_TEST(test_append_stops_at_window_end);
    RUN_TEST(test_full_window_no_overwrite);
    RUN_TEST(test_one_second_window);
    RUN_TEST(test_read_samples_in_order);
    RUN_TEST(test_read_across_chunks);
    RUN_TEST(test_read_invalid_offset);
    RUN_TEST(test_read_invalid_length);
    RUN_TEST(test_read_oversized_length);
    RUN_TEST(test_read_empty_at_end);
    RUN_TEST(test_valid_audio_read);
    RUN_TEST(test_short_audio_read);
    RUN_TEST(test_failed_audio_read);
    RUN_TEST(test_audio_overflow);
    RUN_TEST(test_crying_above_threshold);
    RUN_TEST(test_crying_at_threshold);
    RUN_TEST(test_crying_below_threshold);
    RUN_TEST(test_crying_highest_but_below_threshold);
    RUN_TEST(test_noise_above_threshold);
    RUN_TEST(test_equal_classification_scores);
    RUN_TEST(test_tie_at_threshold);
    RUN_TEST(test_noise_higher_than_cry_at_threshold);
    RUN_TEST(test_crying_started);
    RUN_TEST(test_crying_continued);
    RUN_TEST(test_crying_stopped);
    RUN_TEST(test_no_crying_continued);
    RUN_TEST(test_empty_callback);

    return UNITY_END();
}

#ifdef ESP_PLATFORM
extern "C" void app_main(void)
{
    run_tests();
}
#else
int main(void)
{
    return run_tests();
}
#endif
