#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "motion_control.h"

static const char *TAG = "main";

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

static void run_velocity_step(const char *label, float linear_mps, float angular_radps, uint32_t duration_ms)
{
    ESP_LOGI(TAG,
             "%s: linear=%.3f m/s angular=%.3f rad/s duration=%lu ms",
             label,
             (double)linear_mps,
             (double)angular_radps,
             (unsigned long)duration_ms);

    ESP_ERROR_CHECK(motion_control_start_velocity(linear_mps, angular_radps, duration_ms));
    log_motion_state("after start");
    vTaskDelay(pdMS_TO_TICKS(duration_ms + 250));
    log_motion_state("after timeout window");
    vTaskDelay(pdMS_TO_TICKS(500));
}

void app_main(void)
{
    motion_control_config_t motion_config;
    motion_control_get_default_config(&motion_config);

    ESP_LOGI(TAG, "motion_control hardware test starting");
    ESP_ERROR_CHECK(motion_control_init(&motion_config));
    vTaskDelay(pdMS_TO_TICKS(1000));

    run_velocity_step("slow forward", 0.10f, 0.00f, 1000);
    run_velocity_step("medium forward", 0.22f, 0.00f, 1000);
    run_velocity_step("reverse", -0.15f, 0.00f, 1000);
    run_velocity_step("spin left", 0.00f, 1.50f, 900);
    run_velocity_step("spin right", 0.00f, -1.50f, 900);
    run_velocity_step("forward arc left", 0.20f, 1.20f, 1200);
    run_velocity_step("forward arc right", 0.20f, -1.20f, 1200);

    ESP_ERROR_CHECK(motion_control_stop(CHASSIS_STOP_COAST));
    log_motion_state("after explicit stop");
    ESP_LOGI(TAG, "motion_control hardware test finished, motors stopped");

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
