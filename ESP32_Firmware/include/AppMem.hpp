#pragma once

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

namespace app
{
    class AppMem
    {
    private:
        constexpr static const char *TAG = "app-mem";
        esp_timer_handle_t m_periodic_timer = nullptr;

        static void periodic_timer_callback(void *)
        {
            constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

            ESP_LOGI(TAG, "------- mem stats -------");

            ESP_LOGI(TAG, "internal\t: %10zu (free) / %10zu (total)",
                     heap_caps_get_free_size(caps),
                     heap_caps_get_total_size(caps));

            ESP_LOGI(TAG, "largest\t: %10zu (bytes)",
                     heap_caps_get_largest_free_block(caps));

            ESP_LOGI(TAG, "minimum\t: %10zu (bytes)",
                     heap_caps_get_minimum_free_size(caps));
        }

    public:
        void monitor(void)
        {
            esp_timer_create_args_t periodic_timer_args{};
            periodic_timer_args.callback = periodic_timer_callback;
            periodic_timer_args.name = TAG;

            ESP_ERROR_CHECK(esp_timer_create(
                &periodic_timer_args, &m_periodic_timer));

            ESP_ERROR_CHECK(esp_timer_start_periodic(
                m_periodic_timer, 5000000u));
        }

        void print(void)
        {
            periodic_timer_callback(nullptr);
        }
    };
}