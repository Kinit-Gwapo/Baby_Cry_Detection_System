#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <memory>
#include <new>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "driver/i2s_std.h"
#include "esp_attr.h"

namespace app {
class AppAudio {
    static constexpr size_t N = EI_CLASSIFIER_RAW_SAMPLE_COUNT;
    // Segment the single PCM window to avoid requiring one 32 KiB heap block.
    static constexpr size_t ChunkSamples = 2000;
    static constexpr size_t Chunks = (N + ChunkSamples - 1) / ChunkSamples;
    static constexpr size_t Frames = 256;
    static constexpr size_t Channels = 2;
    static constexpr size_t Block = Frames * Channels;
    static constexpr size_t MicBytes = Block * sizeof(int32_t);
    static constexpr size_t LeftSlot = 0;
    static constexpr unsigned SampleRate = 16000;
    static_assert(N == SampleRate && EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME == 1);
    static_assert(EI_CLASSIFIER_FREQUENCY == SampleRate);
    static_assert(EI_CLASSIFIER_LABEL_COUNT == 2);
    std::unique_ptr<int16_t[]> pcm[Chunks];
    std::unique_ptr<int32_t[]> mic;
    std::function<void(bool)> notify;
    bool crying = false;
    i2s_chan_handle_t rx = nullptr;
    portMUX_TYPE overflow_mux = portMUX_INITIALIZER_UNLOCKED;
    uint32_t overflows = 0;

    static bool IRAM_ATTR on_overflow(i2s_chan_handle_t,
                                     i2s_event_data_t *, void *arg) {
        auto &a = *static_cast<AppAudio *>(arg);
        portENTER_CRITICAL_ISR(&a.overflow_mux);
        ++a.overflows;
        portEXIT_CRITICAL_ISR(&a.overflow_mux);
        return false;
    }

    uint32_t overflow_count() {
        portENTER_CRITICAL(&overflow_mux);
        const auto count = overflows;
        portEXIT_CRITICAL(&overflow_mux);
        return count;
    }

    // Only used before capture starts or after disabling the channel.
    void release() {
        if (rx) {
            i2s_del_channel(rx);
            rx = nullptr;
        }
        for (auto &p : pcm) p.reset();
        mic.reset();
    }

    // Read and discard startup samples, then capture exactly one model window.
    // I2S is disabled during DSP/inference; the next window is independent.
    bool capture(bool cold_start) {
        const uint32_t initial_overflow = overflow_count();
        auto err = i2s_channel_enable(rx);
        if (err != ESP_OK) {
            ESP_LOGE("audio", "I2S enable failed: %d", int(err));
            return false;
        }
        // At 16 kHz with 64 BCLKs/frame: initial microphone startup
        // requires 4096 frames; standby restart requires 256 frames.
        // Add one block of margin in both cases.
        size_t discard = cold_start ? 17 : 2;
        size_t used = 0;
        bool valid = true;
        while (used < N) {
            size_t bytes_read = 0;
            err = i2s_channel_read(rx, mic.get(), MicBytes, &bytes_read, 1000);
            if (err != ESP_OK || bytes_read != MicBytes ||
                overflow_count() != initial_overflow) {
                ESP_LOGW("audio", "Discarded audio window: err=%d, bytes=%u",
                         int(err), unsigned(bytes_read));
                valid = false;
                break;
            }
            if (discard) {
                --discard;
                continue;
            }
            for (size_t i = 0; i < Frames && used < N; ++i) {
                pcm[used / ChunkSamples][used % ChunkSamples] =
                    static_cast<int16_t>(mic[i * Channels + LeftSlot] >> 16);
                ++used;
            }
        }
        const auto stop = i2s_channel_disable(rx);
        if (stop != ESP_OK) {
            ESP_LOGE("audio", "I2S disable failed: %d", int(stop));
            valid = false;
        }
        return valid && used == N;
    }

    static void worker(void *arg) {
        auto &a = *static_cast<AppAudio *>(arg);
        bool cold_start = true;
        bool reported = false;
        constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

        signal_t signal{};
        signal.total_length = N;
        signal.get_data = [&a](size_t offset, size_t length, float *out) -> int {
            if (offset > N || length > N - offset) return -1;
            for (size_t i = 0; i < length; ++i) {
                const size_t index = offset + i;
                out[i] = a.pcm[index / ChunkSamples][index % ChunkSamples];
            }
            return 0;
        };

        for (;;) {
            if (!a.capture(cold_start)) {
                cold_start = true;
                vTaskDelay(pdMS_TO_TICKS(100) + 1);
                continue;
            }
            cold_start = false;

            ei_impulse_result_t result{};
            const auto t = esp_timer_get_time();
            const auto status = run_classifier(&signal, &result, false);
            const long elapsed = long((esp_timer_get_time() - t) / 1000);

            if (status != EI_IMPULSE_OK) {
                ESP_LOGE("audio", "Inference error %d: free=%u largest=%u",
                         int(status), unsigned(heap_caps_get_free_size(caps)),
                         unsigned(heap_caps_get_largest_free_block(caps)));
                vTaskDelay(pdMS_TO_TICKS(500) + 1);
                continue;
            }

            if (!reported) {
                ESP_LOGI("audio", "Inference %ld ms; free=%u largest=%u",
                         elapsed, unsigned(heap_caps_get_free_size(caps)),
                         unsigned(heap_caps_get_largest_free_block(caps)));
                reported = true;
            }

            ESP_LOGI("audio", "Crying: %.2f%% | Noise: %.2f%%",
                    result.classification[0].value * 100.0f,
                    result.classification[1].value * 100.0f);

            const float score = result.classification[0].value;
            const bool next = score >= float(EI_CLASSIFIER_THRESHOLD) &&
                              score > result.classification[1].value;
            if (next != a.crying) {
                a.crying = next;
                if (a.notify) a.notify(next);
            }

            // Give idle and network tasks a scheduling opportunity.
            vTaskDelay(1);
        }
    }

public:
    bool init(std::function<void(bool)> callback) {
        if (rx || started) return false;
        notify = callback;
        mic.reset(new (std::nothrow) int32_t[Block]);
        if (!mic) { release(); return false; }
        for (auto &p : pcm) {
            p.reset(new (std::nothrow) int16_t[ChunkSamples]);
            if (!p) { release(); return false; }
        }
        overflows = 0;
        // RX-only I2S master: 32-bit Philips stereo slots.
        i2s_chan_config_t channel_config =
            I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        channel_config.dma_desc_num = 4;
        channel_config.dma_frame_num = Frames;
        auto err = i2s_new_channel(&channel_config, nullptr, &rx);
        if (err == ESP_OK) {
            i2s_std_config_t config{};
            config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SampleRate);
            config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
            config.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
            config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
            config.gpio_cfg.bclk = GPIO_NUM_4;
            config.gpio_cfg.ws   = GPIO_NUM_16;
            config.gpio_cfg.dout = I2S_GPIO_UNUSED;
            config.gpio_cfg.din  = GPIO_NUM_2;
            err = i2s_channel_init_std_mode(rx, &config);
        }
        if (err == ESP_OK) {
            i2s_event_callbacks_t callbacks{};
            callbacks.on_recv_q_ovf = on_overflow;
            err = i2s_channel_register_event_callback(rx, &callbacks, this);
        }
        if (err != ESP_OK) {
            ESP_LOGE("audio", "I2S microphone init failed: %d", int(err));
            release();
            return false;
        }
        return true;
    }

    bool start() {
        if (!rx || started) return false;
        if (xTaskCreatePinnedToCore(worker, "audio", 12288, this, 4,
                                   nullptr, 1) != pdPASS) {
            release();
            return false;
        }
        started = true;
        return true;
    }
private:
    bool started = false;
};
}
