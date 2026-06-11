#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "device_protocol.h"
#include "esp_err.h"
#include "esp_log.h"
#include "motion_control.h"

static const char *TAG = "main";

typedef struct {
    const char *label;
    const char *json;
} simulated_payload_t;

static void log_motion_state(const char *label)
{
    motion_control_state_t state;
    ESP_ERROR_CHECK(motion_control_get_state(&state));

    ESP_LOGI(TAG,
             "%s: active=%d linear=%.3f angular=%.3f left_pwm=%d right_pwm=%d remaining=%lu ms",
             label,
             state.active,
             (double)state.linear_mps,
             (double)state.angular_radps,
             state.left_pwm_percent,
             state.right_pwm_percent,
             (unsigned long)state.remaining_ms);
}

static void log_parsed_command(const device_protocol_command_t *command)
{
    ESP_LOGI(TAG,
             "parsed: seq=%lu mode=%s ledColor=%s blink=%d audio=%s arrow=%s ttlMs=%lu",
             (unsigned long)command->seq,
             device_protocol_mode_to_string(command->mode),
             command->led_color,
             command->blink,
             device_protocol_audio_to_string(command->audio),
             device_protocol_arrow_to_string(command->arrow),
             (unsigned long)command->ttl_ms);
}

static void wait_action_window(uint32_t ttl_ms)
{
    vTaskDelay(pdMS_TO_TICKS(ttl_ms + 250));
    log_motion_state("after action window");
    vTaskDelay(pdMS_TO_TICKS(500));
}

static void apply_command_to_motion(const device_protocol_command_t *command)
{
    switch (command->mode) {
    case DEVICE_PROTOCOL_MODE_GUIDE_LEFT_ARROW:
        ESP_LOGI(TAG, "motion action: guide left arc");
        ESP_ERROR_CHECK(motion_control_start_velocity(0.18f, 1.10f, command->ttl_ms));
        log_motion_state("after action start");
        wait_action_window(command->ttl_ms);
        break;
    case DEVICE_PROTOCOL_MODE_GUIDE_RIGHT_ARROW:
        ESP_LOGI(TAG, "motion action: guide right arc");
        ESP_ERROR_CHECK(motion_control_start_velocity(0.18f, -1.10f, command->ttl_ms));
        log_motion_state("after action start");
        wait_action_window(command->ttl_ms);
        break;
    case DEVICE_PROTOCOL_MODE_BLOCK_RED:
    case DEVICE_PROTOCOL_MODE_STANDBY_DIM:
        ESP_LOGI(TAG, "motion action: stop");
        ESP_ERROR_CHECK(motion_control_stop(CHASSIS_STOP_COAST));
        log_motion_state("after stop command");
        vTaskDelay(pdMS_TO_TICKS(500));
        break;
    default:
        ESP_LOGI(TAG, "motion action: no chassis movement for this mode");
        vTaskDelay(pdMS_TO_TICKS(500));
        break;
    }
}

static void run_simulated_payload(const simulated_payload_t *payload,
                                  device_protocol_seq_tracker_t *seq_tracker)
{
    device_protocol_command_t command;

    ESP_LOGI(TAG, "payload: %s", payload->label);
    ESP_LOGI(TAG, "json: %s", payload->json);

    esp_err_t err = device_protocol_parse_and_accept_command(payload->json,
                                                             0,
                                                             seq_tracker,
                                                             &command);
    if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "payload rejected by seq dedupe");
        vTaskDelay(pdMS_TO_TICKS(500));
        return;
    }
    ESP_ERROR_CHECK(err);

    log_parsed_command(&command);
    apply_command_to_motion(&command);
}

void app_main(void)
{
    motion_control_config_t motion_config;
    motion_control_get_default_config(&motion_config);

    static const simulated_payload_t payloads[] = {
        {
            .label = "guide left command",
            .json = "{\"seq\":1,\"mode\":\"GUIDE_LEFT_ARROW\",\"ledColor\":\"#facc15\",\"blink\":false,\"audio\":\"off\",\"arrow\":\"left\",\"ttlMs\":1000}",
        },
        {
            .label = "duplicate seq should be rejected",
            .json = "{\"seq\":1,\"mode\":\"GUIDE_RIGHT_ARROW\",\"ledColor\":\"#facc15\",\"blink\":false,\"audio\":\"off\",\"arrow\":\"right\",\"ttlMs\":1000}",
        },
        {
            .label = "guide right command",
            .json = "{\"seq\":2,\"mode\":\"GUIDE_RIGHT_ARROW\",\"ledColor\":\"#facc15\",\"blink\":false,\"audio\":\"off\",\"arrow\":\"right\",\"ttlMs\":1000}",
        },
        {
            .label = "block red stop command",
            .json = "{\"seq\":3,\"mode\":\"BLOCK_RED\",\"ledColor\":\"#dc2626\",\"blink\":true,\"audio\":\"urgent\",\"arrow\":\"none\",\"ttlMs\":800}",
        },
        {
            .label = "standby stop command",
            .json = "{\"seq\":4,\"mode\":\"STANDBY_DIM\",\"ledColor\":\"#ffffff\",\"blink\":false,\"audio\":\"off\",\"arrow\":\"none\",\"ttlMs\":800}",
        },
    };

    ESP_LOGI(TAG, "device_protocol simulated JSON test starting");
    ESP_ERROR_CHECK(motion_control_init(&motion_config));
    vTaskDelay(pdMS_TO_TICKS(1000));

    device_protocol_seq_tracker_t seq_tracker;
    device_protocol_seq_tracker_init(&seq_tracker);

    for (size_t i = 0; i < sizeof(payloads) / sizeof(payloads[0]); ++i) {
        run_simulated_payload(&payloads[i], &seq_tracker);
    }

    ESP_ERROR_CHECK(motion_control_stop(CHASSIS_STOP_COAST));
    log_motion_state("after explicit stop");
    ESP_LOGI(TAG, "device_protocol simulated JSON test finished, motors stopped");

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
