# 运动解算模块

## 模块作用

本模块负责把上位机或上层控制模块给出的车体速度指令转换成左右轮输出。

输入：

- `linear_mps`：车体线速度，单位 m/s
- `angular_radps`：车体角速度，单位 rad/s

输出：

- 左轮目标线速度
- 右轮目标线速度
- 左轮 PWM 百分比
- 右轮 PWM 百分比

本模块不直接控制电机，也不依赖 TB6612。它只做数学解算。

## 差速底盘模型

当前底盘为两轮差速结构：

- 左右两个 TT 马达
- 一个万向球支撑

解算公式：

```text
left_speed  = linear_speed - angular_speed * wheel_base / 2
right_speed = linear_speed + angular_speed * wheel_base / 2
```

其中：

- `linear_speed` 为车体前进速度
- `angular_speed` 为车体旋转角速度
- `wheel_base` 为左右轮中心距

## 默认参数

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `wheel_base_m` | `0.16` | 左右轮中心距，单位 m |
| `max_wheel_speed_mps` | `0.50` | 轮子最大线速度估计值，单位 m/s |
| `min_moving_pwm_percent` | `0` | 最小启动 PWM，默认不补偿 |

这些参数只是开发初值，需要根据实际底盘测试校准。

## 对外接口

头文件：

```c
#include "motion_solver.h"
```

主要函数：

```c
void motion_solver_get_default_config(motion_solver_config_t *config);

esp_err_t motion_solver_solve_velocity(const motion_solver_config_t *config,
                                       const motion_solver_velocity_t *velocity,
                                       motion_solver_output_t *output);
```

## 使用示例

```c
motion_solver_config_t config;
motion_solver_velocity_t velocity = {
    .linear_mps = 0.20f,
    .angular_radps = 0.0f,
};
motion_solver_output_t output;

motion_solver_get_default_config(&config);
ESP_ERROR_CHECK(motion_solver_solve_velocity(&config, &velocity, &output));
```

## 当前限制

- 当前只做开环 PWM 映射
- 没有编码器速度反馈
- 没有 PID 控制
- 没有里程计和位置估计

后续如果增加编码器，应保留本模块的差速运动学解算，把闭环控制放到 `motion_control` 或更底层的速度控制模块中。
