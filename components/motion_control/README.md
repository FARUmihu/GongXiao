# 运动控制模块

## 模块作用

本模块负责管理底盘运动状态。

它位于 `motion_solver` 和 `chassis` 之间：

- 调用 `motion_solver` 把线速度/角速度解算成左右轮 PWM
- 调用 `chassis` 输出到 TB6612
- 维护当前运动状态
- 支持启动运动
- 支持主动停止
- 支持超时自动停车

## 分层关系

```text
上位机 / MQTT 指令
        |
        v
motion_control
        |
        +--> motion_solver：速度解算
        |
        +--> chassis：底层电机输出
```

`motion_control` 不解析 JSON，也不直接处理 MQTT。后续网络模块收到指令后，应调用本模块的接口。

## 默认参数

| 参数 | 默认值 | 说明 |
| --- | --- | --- |
| `control_period_ms` | `20` | 控制任务检查周期 |
| `default_timeout_ms` | `1000` | 未指定持续时间时的默认超时 |
| `timeout_stop_mode` | `CHASSIS_STOP_COAST` | 超时后的停车模式 |

`motion_solver` 的默认解算参数也会随默认配置一起填入。

## 对外接口

头文件：

```c
#include "motion_control.h"
```

主要函数：

```c
void motion_control_get_default_config(motion_control_config_t *config);
esp_err_t motion_control_init(const motion_control_config_t *config);
esp_err_t motion_control_start_velocity(float linear_mps, float angular_radps, uint32_t duration_ms);
esp_err_t motion_control_stop(chassis_stop_mode_t stop_mode);
esp_err_t motion_control_get_state(motion_control_state_t *state);
bool motion_control_is_active(void);
```

## 使用示例

初始化：

```c
motion_control_config_t config;
motion_control_get_default_config(&config);
ESP_ERROR_CHECK(motion_control_init(&config));
```

启动运动：

```c
ESP_ERROR_CHECK(motion_control_start_velocity(0.20f, 0.0f, 1000));
```

含义：

- 线速度 `0.20 m/s`
- 角速度 `0.0 rad/s`
- 持续 `1000 ms`
- 到时自动停车

主动停止：

```c
ESP_ERROR_CHECK(motion_control_stop(CHASSIS_STOP_COAST));
```

## 超时停车

每次调用 `motion_control_start_velocity()` 时都会设置一个截止时间。

- `duration_ms > 0`：使用传入的持续时间
- `duration_ms == 0`：使用默认超时 `default_timeout_ms`

控制任务会定期检查是否超时。超时后调用 `chassis_stop()` 停车。

## 当前限制

- 当前是开环 PWM 控制
- 暂无加减速斜坡
- 暂无编码器速度闭环
- 暂无位置控制
- 暂无避障和路径跟踪

后续如果需要更平滑的运动，可以在本模块中加入速度斜坡；如果需要精确运动，应先增加编码器或其他定位反馈。
