#include "motion_solver.h"

#include <math.h>
#include <stdlib.h>

#define MOTION_SOLVER_DEFAULT_WHEEL_BASE_M 0.16f
#define MOTION_SOLVER_DEFAULT_MAX_WHEEL_SPEED_MPS 0.50f
#define MOTION_SOLVER_DEFAULT_MIN_MOVING_PWM_PERCENT 0

static int clamp_pwm(int pwm_percent)
{
    if (pwm_percent > 100) {
        return 100;
    }
    if (pwm_percent < -100) {
        return -100;
    }
    return pwm_percent;
}

static int float_to_pwm_percent(float value)
{
    if (value >= 0.0f) {
        return (int)(value + 0.5f);
    }
    return (int)(value - 0.5f);
}

static int wheel_speed_to_pwm(float wheel_speed_mps, const motion_solver_config_t *config)
{
    int pwm = float_to_pwm_percent((wheel_speed_mps / config->max_wheel_speed_mps) * 100.0f);
    int abs_pwm = abs(pwm);

    if (abs_pwm > 0 && abs_pwm < config->min_moving_pwm_percent) {
        pwm = (pwm > 0) ? config->min_moving_pwm_percent : -config->min_moving_pwm_percent;
    }

    return clamp_pwm(pwm);
}

void motion_solver_get_default_config(motion_solver_config_t *config)
{
    if (config == NULL) {
        return;
    }

    config->wheel_base_m = MOTION_SOLVER_DEFAULT_WHEEL_BASE_M;
    config->max_wheel_speed_mps = MOTION_SOLVER_DEFAULT_MAX_WHEEL_SPEED_MPS;
    config->min_moving_pwm_percent = MOTION_SOLVER_DEFAULT_MIN_MOVING_PWM_PERCENT;
}

esp_err_t motion_solver_solve_velocity(const motion_solver_config_t *config,
                                       const motion_solver_velocity_t *velocity,
                                       motion_solver_output_t *output)
{
    if (config == NULL || velocity == NULL || output == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (config->wheel_base_m <= 0.0f || config->max_wheel_speed_mps <= 0.0f) {
        return ESP_ERR_INVALID_ARG;
    }
    if (config->min_moving_pwm_percent < 0 || config->min_moving_pwm_percent > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!isfinite(velocity->linear_mps) || !isfinite(velocity->angular_radps)) {
        return ESP_ERR_INVALID_ARG;
    }

    float half_base = config->wheel_base_m * 0.5f;
    output->left_wheel_mps = velocity->linear_mps - velocity->angular_radps * half_base;
    output->right_wheel_mps = velocity->linear_mps + velocity->angular_radps * half_base;
    output->left_pwm_percent = wheel_speed_to_pwm(output->left_wheel_mps, config);
    output->right_pwm_percent = wheel_speed_to_pwm(output->right_wheel_mps, config);

    return ESP_OK;
}
