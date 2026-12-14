#include <unity.h>
#include <cstdint>

#include "AppAudioUtils.hpp"

using namespace app::audio_utils;

struct classification_t
{
    float value;
};

void setUp(void)
{
}

void tearDown(void)
{
}

/* -------------------------------------------------------------------------- */
/* Audio Sample Conversion                                                    */
/* -------------------------------------------------------------------------- */

void test_convert_positive_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(
        1,
        convert_sample(65536)
    );
}

void test_convert_negative_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(
        -1,
        convert_sample(-65536)
    );
}

void test_convert_zero_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(
        0,
        convert_sample(0)
    );
}

void test_convert_maximum_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(
        INT16_MAX,
        convert_sample(INT32_MAX)
    );
}

void test_convert_minimum_sample(void)
{
    TEST_ASSERT_EQUAL_INT16(
        INT16_MIN,
        convert_sample(INT32_MIN)
    );
}

/* -------------------------------------------------------------------------- */
/* Audio Buffer                                                               */
/* -------------------------------------------------------------------------- */

void test_buffer_not_ready(void)
{
    TEST_ASSERT_FALSE(
        buffer_ready(3, 4)
    );
}

void test_buffer_ready(void)
{
    TEST_ASSERT_TRUE(
        buffer_ready(4, 4)
    );
}

void test_buffer_overwrite(void)
{
    constexpr int BUFFER_SIZE = 4;

    float buffer[BUFFER_SIZE] = {};

    int buffer_ptr = 0;
    int samples_filled = 0;

    for (int i = 1; i <= 5; ++i)
    {
        append_sample(
            buffer,
            BUFFER_SIZE,
            buffer_ptr,
            samples_filled,
            static_cast<float>(i)
        );
    }

    TEST_ASSERT_EQUAL_INT(
        BUFFER_SIZE,
        samples_filled
    );

    TEST_ASSERT_EQUAL_FLOAT(
        5.0f,
        buffer[0]
    );

    TEST_ASSERT_EQUAL_INT(
        1,
        buffer_ptr
    );
}

void test_buffer_sample_order(void)
{
    constexpr int BUFFER_SIZE = 4;

    float buffer[BUFFER_SIZE] = {};
    float destination[BUFFER_SIZE] = {};

    int buffer_ptr = 0;
    int samples_filled = 0;

    for (int i = 1; i <= 6; ++i)
    {
        append_sample(
            buffer,
            BUFFER_SIZE,
            buffer_ptr,
            samples_filled,
            static_cast<float>(i)
        );
    }

    copy_ordered_samples(
        buffer,
        destination,
        BUFFER_SIZE,
        buffer_ptr
    );

    const float expected[BUFFER_SIZE] = {
        3.0f, 4.0f, 5.0f, 6.0f
    };

    TEST_ASSERT_EQUAL_FLOAT_ARRAY(
        expected,
        destination,
        BUFFER_SIZE
    );
}

/* -------------------------------------------------------------------------- */
/* Classification                                                             */
/* -------------------------------------------------------------------------- */

void test_crying_classification(void)
{
    const classification_t classification[] = {
        {0.8f},
        {0.2f}
    };

    TEST_ASSERT_EQUAL_INT(
        0,
        select_classification(classification, 2)
    );
}

void test_noise_classification(void)
{
    const classification_t classification[] = {
        {0.2f},
        {0.8f}
    };

    TEST_ASSERT_EQUAL_INT(
        1,
        select_classification(classification, 2)
    );
}

void test_equal_classification_scores(void)
{
    const classification_t classification[] = {
        {0.5f},
        {0.5f}
    };

    TEST_ASSERT_EQUAL_INT(
        0,
        select_classification(classification, 2)
    );
}

void test_crying_above_threshold(void)
{
    const classification_t classification[] = {
        {0.8f},
        {0.2f}
    };

    TEST_ASSERT_TRUE(
        is_crying(
            classification,
            2,
            0,
            0.6f
        )
    );
}

void test_crying_at_threshold(void)
{
    const classification_t classification[] = {
        {0.6f},
        {0.4f}
    };

    TEST_ASSERT_TRUE(
        is_crying(
            classification,
            2,
            0,
            0.6f
        )
    );
}

void test_crying_below_threshold(void)
{
    const classification_t classification[] = {
        {0.59f},
        {0.41f}
    };

    TEST_ASSERT_FALSE(
        is_crying(
            classification,
            2,
            0,
            0.6f
        )
    );
}

void test_crying_highest_but_below_threshold(void)
{
    const classification_t classification[] = {
        {0.55f},
        {0.45f}
    };

    TEST_ASSERT_FALSE(
        is_crying(
            classification,
            2,
            0,
            0.6f
        )
    );
}

void test_noise_above_threshold(void)
{
    const classification_t classification[] = {
        {0.2f},
        {0.8f}
    };

    TEST_ASSERT_FALSE(
        is_crying(
            classification,
            2,
            0,
            0.6f
        )
    );
}

/* -------------------------------------------------------------------------- */
/* Crying State and Callback                                                  */
/* -------------------------------------------------------------------------- */

void test_crying_started(void)
{
    bool crying = false;
    bool reported_state = false;

    int callback_count = 0;

    update_crying_state(
        true,
        crying,
        [&](bool state)
        {
            reported_state = state;
            callback_count++;
        }
    );

    TEST_ASSERT_TRUE(crying);
    TEST_ASSERT_TRUE(reported_state);
    TEST_ASSERT_EQUAL_INT(1, callback_count);
}

void test_crying_continued(void)
{
    bool crying = true;

    int callback_count = 0;

    update_crying_state(
        true,
        crying,
        [&](bool)
        {
            callback_count++;
        }
    );

    TEST_ASSERT_TRUE(crying);
    TEST_ASSERT_EQUAL_INT(0, callback_count);
}

void test_crying_stopped(void)
{
    bool crying = true;
    bool reported_state = true;

    int callback_count = 0;

    update_crying_state(
        false,
        crying,
        [&](bool state)
        {
            reported_state = state;
            callback_count++;
        }
    );

    TEST_ASSERT_FALSE(crying);
    TEST_ASSERT_FALSE(reported_state);
    TEST_ASSERT_EQUAL_INT(1, callback_count);
}

void test_no_crying_continued(void)
{
    bool crying = false;

    int callback_count = 0;

    update_crying_state(
        false,
        crying,
        [&](bool)
        {
            callback_count++;
        }
    );

    TEST_ASSERT_FALSE(crying);
    TEST_ASSERT_EQUAL_INT(0, callback_count);
}

void test_empty_callback(void)
{
    bool crying = false;

    update_crying_state(
        true,
        crying,
        nullptr
    );

    TEST_ASSERT_TRUE(crying);
}

/* -------------------------------------------------------------------------- */
/* Test Runner                                                                */
/* -------------------------------------------------------------------------- */

static int run_tests(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_convert_positive_sample);
    RUN_TEST(test_convert_negative_sample);
    RUN_TEST(test_convert_zero_sample);
    RUN_TEST(test_convert_maximum_sample);
    RUN_TEST(test_convert_minimum_sample);

    RUN_TEST(test_buffer_not_ready);
    RUN_TEST(test_buffer_ready);
    RUN_TEST(test_buffer_overwrite);
    RUN_TEST(test_buffer_sample_order);

    RUN_TEST(test_crying_classification);
    RUN_TEST(test_noise_classification);
    RUN_TEST(test_equal_classification_scores);

    RUN_TEST(test_crying_above_threshold);
    RUN_TEST(test_crying_at_threshold);
    RUN_TEST(test_crying_below_threshold);
    RUN_TEST(test_crying_highest_but_below_threshold);
    RUN_TEST(test_noise_above_threshold);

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