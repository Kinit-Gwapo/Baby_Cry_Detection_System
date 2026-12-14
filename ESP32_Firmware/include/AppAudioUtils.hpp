#pragma once

#include <cstdint>
#include <cstddef>
#include <functional>

namespace app::audio_utils
{
    inline int16_t convert_sample(int32_t sample)
    {
        return static_cast<int16_t>(sample >> 16);
    }

    inline void append_sample(
        float *buffer,
        int buffer_size,
        int &buffer_ptr,
        int &samples_filled,
        float sample)
    {
        buffer_ptr %= buffer_size;

        buffer[buffer_ptr++] = sample;

        if (samples_filled < buffer_size)
        {
            samples_filled++;
        }
    }

    inline bool buffer_ready(
        int samples_filled,
        int buffer_size)
    {
        return samples_filled >= buffer_size;
    }

    inline void copy_ordered_samples(
        const float *buffer,
        float *destination,
        int buffer_size,
        int buffer_ptr)
    {
        for (int i = 0; i < buffer_size; ++i)
        {
            destination[i] =
                buffer[(buffer_ptr + i) % buffer_size];
        }
    }

    template <typename Classification>
    inline int select_classification(
        const Classification *classification,
        size_t label_count)
    {
        int result_idx = 0;

        for (size_t i = 1; i < label_count; ++i)
        {
            if (classification[i].value >
                classification[result_idx].value)
            {
                result_idx = i;
            }
        }

        return result_idx;
    }

    template <typename Classification>
    inline bool is_crying(
        const Classification *classification,
        size_t label_count,
        int crying_idx,
        float threshold)
    {
        const int result_idx =
            select_classification(classification, label_count);

        return result_idx == crying_idx &&
               classification[crying_idx].value >= threshold;
    }

    inline void update_crying_state(
        bool crying_detected,
        bool &crying,
        const std::function<void(bool)> &callback)
    {
        if (crying_detected != crying)
        {
            if (callback)
            {
                callback(crying_detected);
            }

            crying = crying_detected;
        }
    }
}