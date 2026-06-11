#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "motion_control.h"

static const char *TAG = "main";

void app_main(void)
{
    motion_control_config_t motion_config;
    motion_control_get_default_config(&motion_config);
    ESP_ERROR_CHECK(motion_control_init(&motion_config));

    ESP_LOGI(TAG, "ESP32-S3 motion app started");

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
