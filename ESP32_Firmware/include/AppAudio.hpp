#pragma once

#include <cstring>
#include <functional>
#include <mutex>
#include <new>
#include <cstdint>

#include "esp_log.h"
#include "sdkconfig.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "esp_afe_config.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "inmp441.hpp"

namespace app
{
    class AppAudio
    {
    private:
        static constexpr int CRYING_IDX = 0;

        static constexpr size_t MIC_BLOCK_SIZE = CONFIG_INMP441_BLOCK_SIZE;
        int32_t *m_mic_buffer = nullptr;

        static constexpr int AUDIO_BUFFER_SIZE = 16000;

        float *m_audio_buffer = nullptr;
        float *m_features = nullptr;

        int m_audio_buffer_ptr = 0;
        int m_samples_filled = 0;

        std::mutex m_features_mutex;

        const esp_afe_sr_iface_t *m_afe_handle = nullptr;
        esp_afe_sr_data_t *m_afe_data = nullptr;

        std::function<void(bool)> m_crying_fn;
        bool m_crying = false;

        static void feedTask(void *arg);
        static void detectTask(void *arg);
        static void actionTask(void *arg);

    public:
        bool init(std::function<void(bool)> f)
        {
            m_crying_fn = f;
            m_crying = false;

            m_audio_buffer = new (std::nothrow) float[AUDIO_BUFFER_SIZE]();
            m_features = new (std::nothrow) float[AUDIO_BUFFER_SIZE]();
            m_mic_buffer = new (std::nothrow) int32_t[MIC_BLOCK_SIZE];

            if (m_audio_buffer == nullptr ||
                m_features == nullptr ||
                m_mic_buffer == nullptr)
            {
                ESP_LOGE("AppAudio", "Audio buffer allocation failed.");
                return false;
            }

            afe_config_t *afe_config = afe_config_init(
                "M", nullptr, AFE_TYPE_VC, AFE_MODE_LOW_COST
            );

            if (afe_config == nullptr)
            {
                ESP_LOGE("AppAudio", "AFE configuration creation failed.");
                return false;
            }

            m_afe_handle = esp_afe_handle_from_config(afe_config);

            if (m_afe_handle == nullptr)
            {
                ESP_LOGE("AppAudio", "AFE interface selection failed.");
                afe_config_free(afe_config);
                return false;
            }

            m_afe_data = m_afe_handle->create_from_config(afe_config);

            afe_config_free(afe_config);

            if (m_afe_data == nullptr)
            {
                ESP_LOGE("AppAudio", "AFE instance creation failed.");
                return false;
            }

            if (inmp441::init() != ESP_OK)
            {
                ESP_LOGE("AppAudio", "INMP441 initialization failed.");
                return false;
            }

            return true;
        }

        void start()
        {
            if (m_afe_handle == nullptr || m_afe_data == nullptr)
            {
                ESP_LOGE("AppAudio", "Cannot start: AFE is not initialized.");
                return;
            }

            if (xTaskCreatePinnedToCore(feedTask, "feed", 8192, this, 5, nullptr, 0) != pdPASS)
            {
                ESP_LOGE("AppAudio", "Failed to create feed task.");
                return;
            }

            if (xTaskCreatePinnedToCore(detectTask, "detect", 4096, this, 5, nullptr, 1) != pdPASS)
            {
                ESP_LOGE("AppAudio", "Failed to create detect task.");
                return;
            }

            if (xTaskCreatePinnedToCore(actionTask, "action", 4096, this, 5, nullptr, 1) != pdPASS)
            {
                ESP_LOGE("AppAudio", "Failed to create action task.");
                return;
            }
        }
    };

    void AppAudio::feedTask(void *arg)
    {
        AppAudio *obj = static_cast<AppAudio *>(arg);

        const int audio_chunksize =
            obj->m_afe_handle->get_feed_chunksize(obj->m_afe_data);

        const int feed_channel =
            obj->m_afe_handle->get_feed_channel_num(obj->m_afe_data);

        if (audio_chunksize <= 0 || feed_channel != 1)
        {
            ESP_LOGE("AppAudio", "Invalid AFE feed configuration.");
            vTaskDelete(nullptr);
            return;
        }

        int16_t *afe_buffer = new (std::nothrow) int16_t[audio_chunksize]();

        if (afe_buffer == nullptr)
        {
            ESP_LOGE("AppAudio", "AFE buffer allocation failed.");
            vTaskDelete(nullptr);
            return;
        }

        int buffer_index = 0;

        while (true)
        {
            if (inmp441::read_samples(obj->m_mic_buffer) != ESP_OK)
            {
                ESP_LOGE("AppAudio", "Microphone sample read failed.");
                continue;
            }

            for (size_t i = 0; i < MIC_BLOCK_SIZE; ++i)
            {
                afe_buffer[buffer_index++] =
                    static_cast<int16_t>(obj->m_mic_buffer[i] >> 16);

                if (buffer_index == audio_chunksize)
                {
                    obj->m_afe_handle->feed(obj->m_afe_data, afe_buffer);
                    buffer_index = 0;
                }
            }
        }
    }

    void AppAudio::detectTask(void *arg)
    {
        AppAudio *obj = static_cast<AppAudio *>(arg);

        const int afe_chunksize =
            obj->m_afe_handle->get_fetch_chunksize(obj->m_afe_data);

        if (afe_chunksize <= 0)
        {
            ESP_LOGE("AppAudio", "Invalid AFE fetch chunk size.");
            vTaskDelete(nullptr);
            return;
        }

        while (true)
        {
            afe_fetch_result_t *res =
                obj->m_afe_handle->fetch(obj->m_afe_data);

            if (res == nullptr)
            {
                ESP_LOGE("AppAudio", "AFE fetch returned nullptr.");
                continue;
            }

            if (res->ret_value != ESP_OK ||
                res->data == nullptr ||
                res->data_size < afe_chunksize * sizeof(int16_t))
            {
                ESP_LOGW(
                    "AppAudio",
                    "Invalid AFE result: ret=%d, data_size=%d, expected=%d",
                    res->ret_value,
                    res->data_size,
                    afe_chunksize * static_cast<int>(sizeof(int16_t))
                );
                continue;
            }

            {
                std::lock_guard<std::mutex> guard(obj->m_features_mutex);

                for (int i = 0; i < afe_chunksize; ++i)
                {
                    obj->m_audio_buffer_ptr %= AUDIO_BUFFER_SIZE;

                    obj->m_audio_buffer[obj->m_audio_buffer_ptr++] =
                        static_cast<float>(res->data[i]);

                    if (obj->m_samples_filled < AUDIO_BUFFER_SIZE)
                    {
                        obj->m_samples_filled++;
                    }
                }

                if (obj->m_samples_filled >= AUDIO_BUFFER_SIZE)
                {
                    for (int i = 0; i < AUDIO_BUFFER_SIZE; ++i)
                    {
                        obj->m_features[i] =
                            obj->m_audio_buffer[
                                (obj->m_audio_buffer_ptr + i) % AUDIO_BUFFER_SIZE
                            ];
                    }
                }
            }
        }
    }

    void AppAudio::actionTask(void *arg)
    {
        AppAudio *obj = static_cast<AppAudio *>(arg);

        constexpr size_t MODEL_SAMPLE_COUNT = EI_CLASSIFIER_RAW_SAMPLE_COUNT;

        ei_impulse_result_t result = {};

        float *features_snapshot = new (std::nothrow) float[MODEL_SAMPLE_COUNT];

        if (features_snapshot == nullptr)
        {
            ESP_LOGE("AppAudio", "Feature snapshot allocation failed.");
            vTaskDelete(nullptr);
            return;
        }

        if (MODEL_SAMPLE_COUNT != AUDIO_BUFFER_SIZE)
        {
            ESP_LOGE(
                "AppAudio",
                "Sample count mismatch: model=%u, buffer=%d",
                static_cast<unsigned>(MODEL_SAMPLE_COUNT),
                AUDIO_BUFFER_SIZE
            );

            delete[] features_snapshot;
            vTaskDelete(nullptr);
            return;
        }

        if (EI_CLASSIFIER_LABEL_COUNT < 2)
        {
            ESP_LOGE("AppAudio", "Model must have at least two labels.");

            delete[] features_snapshot;
            vTaskDelete(nullptr);
            return;
        }

        auto get_data_fn =
            [&features_snapshot](size_t offset, size_t length, float *out_ptr) -> int
        {
            memcpy(
                out_ptr,
                features_snapshot + offset,
                length * sizeof(float)
            );

            return 0;
        };

        while (true)
        {
            bool buffer_ready = false;

            {
                std::lock_guard<std::mutex> guard(obj->m_features_mutex);

                if (obj->m_samples_filled >= MODEL_SAMPLE_COUNT)
                {
                    memcpy(
                        features_snapshot,
                        obj->m_features,
                        MODEL_SAMPLE_COUNT * sizeof(float)
                    );

                    buffer_ready = true;
                }
            }

            if (buffer_ready)
            {
                signal_t features_signal = {
                    get_data_fn,
                    MODEL_SAMPLE_COUNT
                };

                EI_IMPULSE_ERROR status =
                    run_classifier(&features_signal, &result);

                if (status == EI_IMPULSE_OK)
                {
                    int result_idx = 0;

                    for (uint16_t i = 1; i < EI_CLASSIFIER_LABEL_COUNT; ++i)
                    {
                        if (result.classification[i].value >
                            result.classification[result_idx].value)
                        {
                            result_idx = i;
                        }
                    }

                    bool crying_detected = (result_idx == CRYING_IDX && result.classification[CRYING_IDX].value >= EI_CLASSIFIER_THRESHOLD);

                    if (crying_detected != obj->m_crying)
                    {
                        if (obj->m_crying_fn)
                        {
                            obj->m_crying_fn(crying_detected);
                        }

                        obj->m_crying = crying_detected;
                    }
                }
                else
                {
                    ESP_LOGE(
                        "AppAudio",
                        "Classifier failed: %d",
                        status
                    );
                }
            }

            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
}
