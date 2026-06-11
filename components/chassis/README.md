# 底盘控制模块

## 模块作用

本模块负责控制由 TB6612 驱动的双轮差速底盘。

当前底盘硬件结构为：

- 两个 TT 马达
- 一个万向球
- ESP32-S3 输出 GPIO 和 PWM
- TB6612 A 通道控制左电机
- TB6612 B 通道控制右电机

## 引脚分配

| TB6612 引脚 | ESP32-S3 GPIO | 说明 |
| --- | --- | --- |
| AIN1 | GPIO4 | 左电机方向控制输入 1 |
| AIN2 | GPIO5 | 左电机方向控制输入 2 |
| PWMA | GPIO6 | 左电机 PWM |
| BIN1 | GPIO16 | 右电机方向控制输入 1 |
| BIN2 | GPIO17 | 右电机方向控制输入 2 |
| PWMB | GPIO18 | 右电机 PWM |

当前假设：TB6612 的 `STBY` 已经在硬件上拉高。如果后续 `STBY` 接到 ESP32-S3 的某个 GPIO，需要在本模块中补充使能控制。

## 对外接口

头文件：

```c
#include "chassis.h"
```

主要函数：

```c
esp_err_t chassis_init(void);
esp_err_t chassis_set_motor_pwm(chassis_motor_t motor, int pwm_percent);
esp_err_t chassis_set_wheel_pwm(int left_pwm_percent, int right_pwm_percent);
esp_err_t chassis_stop(chassis_stop_mode_t mode);
```

PWM 指令范围：

- `100`：最大正转
- `0`：停止
- `-100`：最大反转

超过该范围的输入会被自动限制到 `-100` 到 `100` 之间。

## 停车模式

| 模式 | 行为 |
| --- | --- |
| `CHASSIS_STOP_COAST` | 滑行停车，IN1=0，IN2=0，PWM=0 |
| `CHASSIS_STOP_BRAKE` | 短刹停车，IN1=1，IN2=1，PWM=最大值 |

默认待机状态建议使用 `CHASSIS_STOP_COAST`。

## 快速测试

测试前请确认底盘已经架空，或者周围有足够安全空间。

```c
ESP_ERROR_CHECK(chassis_set_wheel_pwm(30, 30));
vTaskDelay(pdMS_TO_TICKS(1000));

ESP_ERROR_CHECK(chassis_set_wheel_pwm(-30, -30));
vTaskDelay(pdMS_TO_TICKS(1000));

ESP_ERROR_CHECK(chassis_set_wheel_pwm(-30, 30));
vTaskDelay(pdMS_TO_TICKS(1000));

ESP_ERROR_CHECK(chassis_stop(CHASSIS_STOP_COAST));
```

如果实际前进方向反了，优先在本模块里调整电机方向逻辑，不要让上层运动解算模块去适配硬件接线问题。

## 当前限制

- 目前只支持开环 PWM 控制
- 暂无编码器反馈
- 暂无速度 PID 控制
- 暂无里程计
- 暂无运动指令超时停车逻辑

闭环控制、高层运动指令、速度解算等逻辑应放在后续的 `motion_control` 或 `motion_solver` 模块中，不应直接写进这个底层硬件驱动模块。
