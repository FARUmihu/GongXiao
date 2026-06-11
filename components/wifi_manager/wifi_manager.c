#include "wifi_manager.h"

#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define WIFI_MANAGER_CONNECTED_BIT BIT0
#define WIFI_MANAGER_FAIL_BIT BIT1

static const char *TAG = "wifi_manager";

static EventGroupHandle_t s_wifi_event_group;
static esp_netif_t *s_sta_netif;
static wifi_manager_state_t s_state = WIFI_MANAGER_STATE_IDLE;
static int s_retry_count;
static bool s_initialized;
static bool s_started;

static esp_err_t init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase();
        if (err != ESP_OK) {
            return err;
        }
        err = nvs_flash_init();
    }

    return err;
}

static esp_err_t create_default_event_loop(void)
{
    esp_err_t err = esp_event_loop_create_default();
    if (err == ESP_ERR_INVALID_STATE) {
        return ESP_OK;
    }

    return err;
}

static const char *disconnect_reason_to_string(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_BEACON_TIMEOUT:
        return "beacon_timeout";
    case WIFI_REASON_NO_AP_FOUND:
        return "no_ap_found";
    case WIFI_REASON_AUTH_FAIL:
        return "auth_fail";
    case WIFI_REASON_ASSOC_FAIL:
        return "assoc_fail";
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
        return "handshake_timeout";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        return "no_ap_found_with_compatible_security";
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        return "no_ap_found_in_authmode_threshold";
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
        return "no_ap_found_in_rssi_threshold";
    default:
        return "unknown";
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        s_state = WIFI_MANAGER_STATE_CONNECTING;
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)event_data;
        xEventGroupClearBits(s_wifi_event_group, WIFI_MANAGER_CONNECTED_BIT);

        if (!s_started) {
            s_state = WIFI_MANAGER_STATE_IDLE;
            return;
        }

        s_state = WIFI_MANAGER_STATE_DISCONNECTED;

        if (CONFIG_SMARTCONE_WIFI_MAX_RETRY == 0 ||
            s_retry_count < CONFIG_SMARTCONE_WIFI_MAX_RETRY) {
            ++s_retry_count;
            ESP_LOGW(TAG,
                     "WiFi disconnected, reason=%u(%s), retrying %d/%d",
                     event->reason,
                     disconnect_reason_to_string(event->reason),
                     s_retry_count,
                     CONFIG_SMARTCONE_WIFI_MAX_RETRY);
            esp_wifi_connect();
        } else {
            s_state = WIFI_MANAGER_STATE_FAILED;
            xEventGroupSetBits(s_wifi_event_group, WIFI_MANAGER_FAIL_BIT);
            ESP_LOGE(TAG,
                     "WiFi connect failed after %d retries, last_reason=%u(%s)",
                     s_retry_count,
                     event->reason,
                     disconnect_reason_to_string(event->reason));
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        s_retry_count = 0;
        s_state = WIFI_MANAGER_STATE_CONNECTED;
        xEventGroupClearBits(s_wifi_event_group, WIFI_MANAGER_FAIL_BIT);
        xEventGroupSetBits(s_wifi_event_group, WIFI_MANAGER_CONNECTED_BIT);
        ESP_LOGI(TAG, "WiFi connected, ip=" IPSTR, IP2STR(&event->ip_info.ip));
    }
}

bool wifi_manager_is_configured(void)
{
    return strlen(CONFIG_SMARTCONE_WIFI_SSID) > 0;
}

const char *wifi_manager_get_ssid(void)
{
    return CONFIG_SMARTCONE_WIFI_SSID;
}

esp_err_t wifi_manager_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    esp_err_t err = init_nvs();
    if (err != ESP_OK) {
        return err;
    }

    err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    err = create_default_event_loop();
    if (err != ESP_OK) {
        return err;
    }

    s_wifi_event_group = xEventGroupCreate();
    if (s_wifi_event_group == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_sta_netif = esp_netif_create_default_wifi_sta();
    if (s_sta_netif == NULL) {
        vEventGroupDelete(s_wifi_event_group);
        s_wifi_event_group = NULL;
        return ESP_ERR_NO_MEM;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_event_handler_instance_register(WIFI_EVENT,
                                              ESP_EVENT_ANY_ID,
                                              &wifi_event_handler,
                                              NULL,
                                              NULL);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_event_handler_instance_register(IP_EVENT,
                                              IP_EVENT_STA_GOT_IP,
                                              &wifi_event_handler,
                                              NULL,
                                              NULL);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        return err;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "WiFi manager initialized");
    return ESP_OK;
}

esp_err_t wifi_manager_start(void)
{
    if (!wifi_manager_is_configured()) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = wifi_manager_init();
    if (err != ESP_OK) {
        return err;
    }

    if (s_started) {
        return ESP_OK;
    }

    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid,
            CONFIG_SMARTCONE_WIFI_SSID,
            sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password,
            CONFIG_SMARTCONE_WIFI_PASSWORD,
            sizeof(wifi_config.sta.password) - 1);

    wifi_config.sta.threshold.authmode =
        strlen(CONFIG_SMARTCONE_WIFI_PASSWORD) == 0 ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

    xEventGroupClearBits(s_wifi_event_group, WIFI_MANAGER_CONNECTED_BIT | WIFI_MANAGER_FAIL_BIT);
    s_retry_count = 0;
    s_state = WIFI_MANAGER_STATE_CONNECTING;

    err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (err != ESP_OK) {
        return err;
    }

    s_started = true;
    err = esp_wifi_start();
    if (err != ESP_OK) {
        s_started = false;
        s_state = WIFI_MANAGER_STATE_IDLE;
        return err;
    }

    ESP_LOGI(TAG, "WiFi start requested, ssid=%s", CONFIG_SMARTCONE_WIFI_SSID);
    return ESP_OK;
}

esp_err_t wifi_manager_stop(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    if (!s_started) {
        return ESP_OK;
    }

    s_started = false;
    esp_wifi_disconnect();
    esp_err_t err = esp_wifi_stop();
    if (err != ESP_OK) {
        return err;
    }

    xEventGroupClearBits(s_wifi_event_group, WIFI_MANAGER_CONNECTED_BIT | WIFI_MANAGER_FAIL_BIT);
    s_state = WIFI_MANAGER_STATE_IDLE;
    return ESP_OK;
}

esp_err_t wifi_manager_wait_connected(uint32_t timeout_ms)
{
    if (!s_initialized || s_wifi_event_group == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           WIFI_MANAGER_CONNECTED_BIT | WIFI_MANAGER_FAIL_BIT,
                                           pdFALSE,
                                           pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));

    if ((bits & WIFI_MANAGER_CONNECTED_BIT) != 0) {
        return ESP_OK;
    }
    if ((bits & WIFI_MANAGER_FAIL_BIT) != 0) {
        return ESP_FAIL;
    }

    return ESP_ERR_TIMEOUT;
}

bool wifi_manager_is_connected(void)
{
    return s_state == WIFI_MANAGER_STATE_CONNECTED;
}

wifi_manager_state_t wifi_manager_get_state(void)
{
    return s_state;
}

const char *wifi_manager_state_to_string(wifi_manager_state_t state)
{
    switch (state) {
    case WIFI_MANAGER_STATE_IDLE:
        return "idle";
    case WIFI_MANAGER_STATE_CONNECTING:
        return "connecting";
    case WIFI_MANAGER_STATE_CONNECTED:
        return "connected";
    case WIFI_MANAGER_STATE_DISCONNECTED:
        return "disconnected";
    case WIFI_MANAGER_STATE_FAILED:
        return "failed";
    default:
        return "unknown";
    }
}
