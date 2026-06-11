#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "chassis.h"
#include "esp_err.h"
#include "motion_solver.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    motion_solver_config_t solver;
    uint32_t control_period_ms;
    uint32_t default_timeout_ms;
    chassis_stop_mode_t timeout_stop_mode;
} motion_control_config_t;

typedef struct {
    bool active;
    float linear_mps;
    float angular_radps;
    int left_pwm_percent;
    int right_pwm_percent;
    uint32_t remaining_ms;
} motion_control_state_t;

void motion_control_get_default_config(motion_control_config_t *config);
esp_err_t motion_control_init(const motion_control_config_t *config);
esp_err_t motion_control_start_velocity(float linear_mps, float angular_radps, uint32_t duration_ms);
esp_err_t motion_control_stop(chassis_stop_mode_t stop_mode);
esp_err_t motion_control_get_state(motion_control_state_t *state);
bool motion_control_is_active(void);

#ifdef __cplusplus
}
#endif
