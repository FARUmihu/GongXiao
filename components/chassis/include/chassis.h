#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CHASSIS_MOTOR_LEFT = 0,
    CHASSIS_MOTOR_RIGHT,
} chassis_motor_t;

typedef enum {
    CHASSIS_STOP_COAST = 0,
    CHASSIS_STOP_BRAKE,
} chassis_stop_mode_t;

esp_err_t chassis_init(void);
esp_err_t chassis_set_motor_pwm(chassis_motor_t motor, int pwm_percent);
esp_err_t chassis_set_wheel_pwm(int left_pwm_percent, int right_pwm_percent);
esp_err_t chassis_stop(chassis_stop_mode_t mode);

#ifdef __cplusplus
}
#endif
