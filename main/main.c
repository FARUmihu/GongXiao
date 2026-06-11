#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "chassis.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_ERROR_CHECK(chassis_init());
    ESP_ERROR_CHECK(chassis_stop(CHASSIS_STOP_COAST));

    ESP_LOGI(TAG, "ESP32-S3 chassis app started");

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
