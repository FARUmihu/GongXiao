#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "sdkconfig.h"
#include "wifi_manager.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_LOGI(TAG, "smart cone WiFi smoke test starting");

    if (!wifi_manager_is_configured()) {
        ESP_LOGW(TAG,
                 "WiFi is not configured. Set CONFIG_SMARTCONE_WIFI_SSID and "
                 "CONFIG_SMARTCONE_WIFI_PASSWORD in menuconfig or sdkconfig.");
    } else {
        ESP_LOGI(TAG, "starting WiFi, ssid=%s", wifi_manager_get_ssid());
        ESP_ERROR_CHECK(wifi_manager_start());

        esp_err_t err = wifi_manager_wait_connected(CONFIG_SMARTCONE_WIFI_CONNECT_TIMEOUT_MS);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "WiFi connected");
        } else if (err == ESP_ERR_TIMEOUT) {
            ESP_LOGW(TAG,
                     "WiFi connect timeout, state=%s",
                     wifi_manager_state_to_string(wifi_manager_get_state()));
        } else {
            ESP_LOGE(TAG,
                     "WiFi connect failed, state=%s err=%s",
                     wifi_manager_state_to_string(wifi_manager_get_state()),
                     esp_err_to_name(err));
        }
    }

    bool last_connected = wifi_manager_is_connected();

    while (1) {
        bool connected = wifi_manager_is_connected();
        if (connected != last_connected) {
            ESP_LOGI(TAG,
                     "WiFi state changed: %s",
                     wifi_manager_state_to_string(wifi_manager_get_state()));
            last_connected = connected;
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
