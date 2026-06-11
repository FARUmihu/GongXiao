#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float wheel_base_m;
    float max_wheel_speed_mps;
    int min_moving_pwm_percent;
} motion_solver_config_t;

typedef struct {
    float linear_mps;
    float angular_radps;
} motion_solver_velocity_t;

typedef struct {
    float left_wheel_mps;
    float right_wheel_mps;
    int left_pwm_percent;
    int right_pwm_percent;
} motion_solver_output_t;

void motion_solver_get_default_config(motion_solver_config_t *config);
esp_err_t motion_solver_solve_velocity(const motion_solver_config_t *config,
                                       const motion_solver_velocity_t *velocity,
                                       motion_solver_output_t *output);

#ifdef __cplusplus
}
#endif
