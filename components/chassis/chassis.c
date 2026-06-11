#include "chassis.h"

#include <stdbool.h>
#include <stdlib.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_log.h"

#define CHASSIS_AIN1_GPIO GPIO_NUM_4
#define CHASSIS_AIN2_GPIO GPIO_NUM_5
#define CHASSIS_PWMA_GPIO GPIO_NUM_6

#define CHASSIS_BIN1_GPIO GPIO_NUM_16
#define CHASSIS_BIN2_GPIO GPIO_NUM_17
#define CHASSIS_PWMB_GPIO GPIO_NUM_18

#define CHASSIS_PWM_MODE LEDC_LOW_SPEED_MODE
#define CHASSIS_PWM_TIMER LEDC_TIMER_0
#define CHASSIS_PWM_RESOLUTION LEDC_TIMER_10_BIT
#define CHASSIS_PWM_FREQ_HZ 20000
#define CHASSIS_PWM_MAX_DUTY ((1U << CHASSIS_PWM_RESOLUTION) - 1U)

typedef struct {
    gpio_num_t in1_gpio;
    gpio_num_t in2_gpio;
    gpio_num_t pwm_gpio;
    ledc_channel_t pwm_channel;
} motor_hw_t;

static const char *TAG = "chassis";

static const motor_hw_t s_left_motor = {
    .in1_gpio = CHASSIS_AIN1_GPIO,
    .in2_gpio = CHASSIS_AIN2_GPIO,
    .pwm_gpio = CHASSIS_PWMA_GPIO,
    .pwm_channel = LEDC_CHANNEL_0,
};

static const motor_hw_t s_right_motor = {
    .in1_gpio = CHASSIS_BIN1_GPIO,
    .in2_gpio = CHASSIS_BIN2_GPIO,
    .pwm_gpio = CHASSIS_PWMB_GPIO,
    .pwm_channel = LEDC_CHANNEL_1,
};

static bool s_initialized;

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

static uint32_t pwm_to_duty(int pwm_percent)
{
    int abs_pwm = abs(clamp_pwm(pwm_percent));
    return (uint32_t)((abs_pwm * CHASSIS_PWM_MAX_DUTY) / 100);
}

static const motor_hw_t *get_motor(chassis_motor_t motor)
{
    switch (motor) {
    case CHASSIS_MOTOR_LEFT:
        return &s_left_motor;
    case CHASSIS_MOTOR_RIGHT:
        return &s_right_motor;
    default:
        return NULL;
    }
}

static esp_err_t set_motor_output(const motor_hw_t *motor, int pwm_percent)
{
    int pwm = clamp_pwm(pwm_percent);
    uint32_t duty = pwm_to_duty(pwm);
    esp_err_t err;

    if (pwm > 0) {
        err = gpio_set_level(motor->in1_gpio, 1);
        if (err != ESP_OK) {
            return err;
        }
        err = gpio_set_level(motor->in2_gpio, 0);
        if (err != ESP_OK) {
            return err;
        }
    } else if (pwm < 0) {
        err = gpio_set_level(motor->in1_gpio, 0);
        if (err != ESP_OK) {
            return err;
        }
        err = gpio_set_level(motor->in2_gpio, 1);
        if (err != ESP_OK) {
            return err;
        }
    } else {
        err = gpio_set_level(motor->in1_gpio, 0);
        if (err != ESP_OK) {
            return err;
        }
        err = gpio_set_level(motor->in2_gpio, 0);
        if (err != ESP_OK) {
            return err;
        }
    }

    err = ledc_set_duty(CHASSIS_PWM_MODE, motor->pwm_channel, duty);
    if (err != ESP_OK) {
        return err;
    }

    return ledc_update_duty(CHASSIS_PWM_MODE, motor->pwm_channel);
}

static esp_err_t brake_motor(const motor_hw_t *motor)
{
    esp_err_t err = gpio_set_level(motor->in1_gpio, 1);
    if (err != ESP_OK) {
        return err;
    }
    err = gpio_set_level(motor->in2_gpio, 1);
    if (err != ESP_OK) {
        return err;
    }
    err = ledc_set_duty(CHASSIS_PWM_MODE, motor->pwm_channel, CHASSIS_PWM_MAX_DUTY);
    if (err != ESP_OK) {
        return err;
    }
    return ledc_update_duty(CHASSIS_PWM_MODE, motor->pwm_channel);
}

esp_err_t chassis_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << CHASSIS_AIN1_GPIO) |
                        (1ULL << CHASSIS_AIN2_GPIO) |
                        (1ULL << CHASSIS_BIN1_GPIO) |
                        (1ULL << CHASSIS_BIN2_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    esp_err_t err = gpio_config(&io_conf);
    if (err != ESP_OK) {
        return err;
    }

    ledc_timer_config_t timer_conf = {
        .speed_mode = CHASSIS_PWM_MODE,
        .duty_resolution = CHASSIS_PWM_RESOLUTION,
        .timer_num = CHASSIS_PWM_TIMER,
        .freq_hz = CHASSIS_PWM_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };

    err = ledc_timer_config(&timer_conf);
    if (err != ESP_OK) {
        return err;
    }

    ledc_channel_config_t left_channel = {
        .gpio_num = s_left_motor.pwm_gpio,
        .speed_mode = CHASSIS_PWM_MODE,
        .channel = s_left_motor.pwm_channel,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = CHASSIS_PWM_TIMER,
        .duty = 0,
        .hpoint = 0,
    };

    err = ledc_channel_config(&left_channel);
    if (err != ESP_OK) {
        return err;
    }

    ledc_channel_config_t right_channel = {
        .gpio_num = s_right_motor.pwm_gpio,
        .speed_mode = CHASSIS_PWM_MODE,
        .channel = s_right_motor.pwm_channel,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = CHASSIS_PWM_TIMER,
        .duty = 0,
        .hpoint = 0,
    };

    err = ledc_channel_config(&right_channel);
    if (err != ESP_OK) {
        return err;
    }

    s_initialized = true;
    err = chassis_stop(CHASSIS_STOP_COAST);
    if (err != ESP_OK) {
        s_initialized = false;
        return err;
    }

    ESP_LOGI(TAG, "TB6612 chassis initialized: A(left)=GPIO %d/%d/%d, B(right)=GPIO %d/%d/%d",
             CHASSIS_AIN1_GPIO, CHASSIS_AIN2_GPIO, CHASSIS_PWMA_GPIO,
             CHASSIS_BIN1_GPIO, CHASSIS_BIN2_GPIO, CHASSIS_PWMB_GPIO);
    return ESP_OK;
}

esp_err_t chassis_set_motor_pwm(chassis_motor_t motor, int pwm_percent)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    const motor_hw_t *motor_hw = get_motor(motor);
    if (motor_hw == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return set_motor_output(motor_hw, pwm_percent);
}

esp_err_t chassis_set_wheel_pwm(int left_pwm_percent, int right_pwm_percent)
{
    esp_err_t err = chassis_set_motor_pwm(CHASSIS_MOTOR_LEFT, left_pwm_percent);
    if (err != ESP_OK) {
        return err;
    }

    return chassis_set_motor_pwm(CHASSIS_MOTOR_RIGHT, right_pwm_percent);
}

esp_err_t chassis_stop(chassis_stop_mode_t mode)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    switch (mode) {
    case CHASSIS_STOP_COAST:
        return chassis_set_wheel_pwm(0, 0);
    case CHASSIS_STOP_BRAKE: {
        esp_err_t err = brake_motor(&s_left_motor);
        if (err != ESP_OK) {
            return err;
        }
        return brake_motor(&s_right_motor);
    }
    default:
        return ESP_ERR_INVALID_ARG;
    }
}
