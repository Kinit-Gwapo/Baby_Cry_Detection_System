#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace app::audio_utils
{
    inline int16_t convert_sample(int32_t sample)
    {
        return static_cast<int16_t>(sample >> 16);
    }

    inline bool valid_audio_read(
        bool succeeded,
        size_t bytes_read,
        size_t expected_bytes,
        uint32_t initial_overflow,
        uint32_t current_overflow)
    {
        return succeeded &&
               bytes_read == expected_bytes &&
               initial_overflow == current_overflow;
    }

    template <size_t ChunkSamples, size_t TotalSamples,
              size_t Channels = 2, size_t Slot = 0, typename Storage>
    inline size_t append_frames(
        Storage &pcm,
        size_t used,
        const int32_t *mic,
        size_t frames)
    {
        static_assert(ChunkSamples > 0 && TotalSamples > 0);
        static_assert(Slot < Channels);

        for (size_t i = 0; i < frames && used < TotalSamples; ++i)
        {
            pcm[used / ChunkSamples][used % ChunkSamples] =
                convert_sample(mic[i * Channels + Slot]);
            ++used;
        }

        return used;
    }

    template <size_t ChunkSamples, size_t TotalSamples, typename Storage>
    inline int read_samples(
        const Storage &pcm,
        size_t offset,
        size_t length,
        float *destination)
    {
        static_assert(ChunkSamples > 0 && TotalSamples > 0);
        if (offset > TotalSamples || length > TotalSamples - offset)
            return -1;

        for (size_t i = 0; i < length; ++i)
        {
            const size_t index = offset + i;
            destination[i] = pcm[index / ChunkSamples][index % ChunkSamples];
        }

        return 0;
    }

    inline bool is_crying(float cry, float noise, float threshold)
    {
        return cry >= threshold && cry > noise;
    }

    inline void update_crying_state(
        bool crying_detected,
        bool &crying,
        const std::function<void(bool)> &callback)
    {
        if (crying_detected != crying)
        {
            crying = crying_detected;
            if (callback)
                callback(crying_detected);
        }
    }
}
