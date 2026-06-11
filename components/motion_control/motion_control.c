#include "motion_control.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define MOTION_CONTROL_DEFAULT_PERIOD_MS 20
#define MOTION_CONTROL_DEFAULT_TIMEOUT_MS 1000
#define MOTION_CONTROL_TASK_STACK_SIZE 3072
#define MOTION_CONTROL_TASK_PRIORITY 5

static const char *TAG = "motion_control";

static motion_control_config_t s_config;
static motion_control_state_t s_state;
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task_handle;
static TickType_t s_deadline_tick;
static bool s_initialized;

static TickType_t ms_to_ticks(uint32_t ms)
{
    TickType_t ticks = pdMS_TO_TICKS(ms);
    return ticks == 0 ? 1 : ticks;
}

static uint32_t ticks_to_ms(TickType_t ticks)
{
    return (uint32_t)(ticks * portTICK_PERIOD_MS);
}

static bool config_is_valid(const motion_control_config_t *config)
{
    return config != NULL &&
           config->solver.wheel_base_m > 0.0f &&
           config->solver.max_wheel_speed_mps > 0.0f &&
           config->solver.min_moving_pwm_percent >= 0 &&
           config->solver.min_moving_pwm_percent <= 100 &&
           config->control_period_ms > 0 &&
           config->default_timeout_ms > 0;
}

static void clear_state_locked(void)
{
    s_state.active = false;
    s_state.linear_mps = 0.0f;
    s_state.angular_radps = 0.0f;
    s_state.left_pwm_percent = 0;
    s_state.right_pwm_percent = 0;
    s_state.remaining_ms = 0;
}

static void motion_control_task(void *arg)
{
    (void)arg;

    TickType_t period_ticks = ms_to_ticks(s_config.control_period_ms);

    while (1) {
        vTaskDelay(period_ticks);

        xSemaphoreTake(s_lock, portMAX_DELAY);
        TickType_t now = xTaskGetTickCount();

        if (s_state.active && now >= s_deadline_tick) {
            esp_err_t err = chassis_stop(s_config.timeout_stop_mode);
            clear_state_locked();

            if (err == ESP_OK) {
                ESP_LOGW(TAG, "motion command timeout, chassis stopped");
            } else {
                ESP_LOGE(TAG, "failed to stop chassis on timeout: %s", esp_err_to_name(err));
            }
        } else if (s_state.active) {
            s_state.remaining_ms = ticks_to_ms(s_deadline_tick - now);
        }

        xSemaphoreGive(s_lock);
    }
}

void motion_control_get_default_config(motion_control_config_t *config)
{
    if (config == NULL) {
        return;
    }

    motion_solver_get_default_config(&config->solver);
    config->control_period_ms = MOTION_CONTROL_DEFAULT_PERIOD_MS;
    config->default_timeout_ms = MOTION_CONTROL_DEFAULT_TIMEOUT_MS;
    config->timeout_stop_mode = CHASSIS_STOP_COAST;
}

esp_err_t motion_control_init(const motion_control_config_t *config)
{
    if (s_initialized) {
        return ESP_OK;
    }

    motion_control_config_t default_config;
    if (config == NULL) {
        motion_control_get_default_config(&default_config);
        config = &default_config;
    }

    if (!config_is_valid(config)) {
        return ESP_ERR_INVALID_ARG;
    }

    s_config = *config;
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = chassis_init();
    if (err != ESP_OK) {
        vSemaphoreDelete(s_lock);
        s_lock = NULL;
        return err;
    }

    err = chassis_stop(CHASSIS_STOP_COAST);
    if (err != ESP_OK) {
        vSemaphoreDelete(s_lock);
        s_lock = NULL;
        return err;
    }

    clear_state_locked();

    BaseType_t task_created = xTaskCreate(motion_control_task,
                                          "motion_control",
                                          MOTION_CONTROL_TASK_STACK_SIZE,
                                          NULL,
                                          MOTION_CONTROL_TASK_PRIORITY,
                                          &s_task_handle);
    if (task_created != pdPASS) {
        vSemaphoreDelete(s_lock);
        s_lock = NULL;
        s_task_handle = NULL;
        return ESP_ERR_NO_MEM;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "motion control initialized");
    return ESP_OK;
}

esp_err_t motion_control_start_velocity(float linear_mps, float angular_radps, uint32_t duration_ms)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    motion_solver_velocity_t velocity = {
        .linear_mps = linear_mps,
        .angular_radps = angular_radps,
    };
    motion_solver_output_t output;

    esp_err_t err = motion_solver_solve_velocity(&s_config.solver, &velocity, &output);
    if (err != ESP_OK) {
        return err;
    }

    uint32_t timeout_ms = duration_ms == 0 ? s_config.default_timeout_ms : duration_ms;

    xSemaphoreTake(s_lock, portMAX_DELAY);

    err = chassis_set_wheel_pwm(output.left_pwm_percent, output.right_pwm_percent);
    if (err == ESP_OK) {
        s_state.active = true;
        s_state.linear_mps = linear_mps;
        s_state.angular_radps = angular_radps;
        s_state.left_pwm_percent = output.left_pwm_percent;
        s_state.right_pwm_percent = output.right_pwm_percent;
        s_state.remaining_ms = timeout_ms;
        s_deadline_tick = xTaskGetTickCount() + ms_to_ticks(timeout_ms);
    }

    xSemaphoreGive(s_lock);

    if (err == ESP_OK) {
        ESP_LOGI(TAG,
                 "motion start: linear=%.3f m/s angular=%.3f rad/s left_pwm=%d right_pwm=%d timeout=%lu ms",
                 (double)linear_mps,
                 (double)angular_radps,
                 output.left_pwm_percent,
                 output.right_pwm_percent,
                 (unsigned long)timeout_ms);
    }

    return err;
}

esp_err_t motion_control_stop(chassis_stop_mode_t stop_mode)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = chassis_stop(stop_mode);
    if (err == ESP_OK) {
        clear_state_locked();
    }
    xSemaphoreGive(s_lock);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "motion stopped");
    }

    return err;
}

esp_err_t motion_control_get_state(motion_control_state_t *state)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    *state = s_state;

    if (state->active) {
        TickType_t now = xTaskGetTickCount();
        state->remaining_ms = now >= s_deadline_tick ? 0 : ticks_to_ms(s_deadline_tick - now);
    }

    xSemaphoreGive(s_lock);
    return ESP_OK;
}

bool motion_control_is_active(void)
{
    if (!s_initialized) {
        return false;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool active = s_state.active;
    xSemaphoreGive(s_lock);
    return active;
}
