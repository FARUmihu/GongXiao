# 智能路锥集群系统接口文档

版本：v1.0  
适用范围：前端演示系统、路径规划算法、本地网关、ESP32 智能路锥  
推荐协议：HTTP / WebSocket 用于前端与算法，MQTT 用于网关与 ESP32

## 1. 系统通信结构

```text
前端管理端 / 3D 数字孪生
        |
        | HTTP / WebSocket
        v
本地网关程序 Node.js / Python
        |
        | MQTT
        v
ESP32 智能路锥

路径规划算法服务
        |
        | HTTP / WebSocket
        v
本地网关 / 前端管理端
```

推荐拆分原则：

- 前端负责展示、人工控制、场景切换和指令预览。
- 路径规划算法负责根据障碍区、人群区、起终点输出路线和路锥任务。
- 本地网关负责把集群任务拆成单设备命令，并转发给 ESP32。
- ESP32 只执行单设备命令，并回传 ACK 与状态。

## 2. 坐标系约定

统一使用本地平面坐标：

```json
{
  "mapFrame": "cqu_huxi_local_v1",
  "unit": "m",
  "axis": {
    "x": "east",
    "y": "north"
  }
}
```

说明：

- `x`：向东为正。
- `y`：向北为正。
- 前端 2D 百分比坐标需要在网关或前端侧转换成本地米制坐标。
- 3D 页面内部使用 `x/z`，对外接口统一转换为 `x/y`。

## 3. 模式枚举

| mode | 含义 | LED | 声音 | 箭头 |
| --- | --- | --- | --- | --- |
| `STANDBY_DIM` | 待命 | 白色低亮 | 关闭 | 无 |
| `BLOCK_RED` | 禁行/封闭 | 红色 | 急促 | 无 |
| `GUIDE_LEFT_ARROW` | 左侧引导 | 黄色 | 关闭 | 左 |
| `GUIDE_RIGHT_ARROW` | 右侧引导 | 黄色 | 关闭 | 右 |
| `WARN_CROWD_ORANGE` | 拥挤预警 | 橙色 | 柔和提示 | 可选 |
| `ALARM_HELP_RED` | 紧急求助 | 红色快闪 | 急促 | 可选 |
| `ALARM_FALLEN_RED` | 倒伏报警 | 红色快闪 | 急促 | 无 |
| `OFFLINE` | 离线 | 关闭 | 关闭 | 无 |

## 4. 前端/算法到网关：集群指令

用途：前端场景切换或路径规划算法输出任务后，向本地网关提交一组路锥命令。

HTTP：

```text
POST /api/cluster/command
Content-Type: application/json
```

WebSocket：

```json
{
  "type": "cluster.command",
  "payload": {}
}
```

请求体：

```json
{
  "version": "1.0",
  "requestId": "cmd_20260610_0001",
  "scene": "东侧道路维护",
  "target": "cluster",
  "mapFrame": "cqu_huxi_local_v1",
  "issuedAt": "2026-06-10T14:30:00+08:00",
  "gateway": {
    "id": "huxi_gateway_01",
    "protocol": "MQTT",
    "links": 6
  },
  "commands": [
    {
      "id": "cone_04",
      "seq": 1024,
      "mode": "BLOCK_RED",
      "ledColor": "#dc2626",
      "blink": true,
      "audio": "urgent",
      "arrow": "none",
      "position": {
        "x": 3.6,
        "y": 0.3
      },
      "ttlMs": 5000
    }
  ]
}
```

字段说明：

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `version` | string | 是 | 接口版本 |
| `requestId` | string | 是 | 指令批次 ID |
| `scene` | string | 是 | 当前场景名称 |
| `target` | string | 是 | 固定为 `cluster` |
| `mapFrame` | string | 是 | 坐标系 |
| `issuedAt` | string | 是 | ISO 时间 |
| `gateway.id` | string | 是 | 网关 ID |
| `commands` | array | 是 | 单设备命令列表 |
| `commands[].id` | string | 是 | 路锥 ID |
| `commands[].seq` | number | 是 | 单设备递增指令序号 |
| `commands[].mode` | string | 是 | 工作模式 |
| `commands[].ledColor` | string | 是 | `#RRGGBB` |
| `commands[].blink` | boolean | 是 | 是否闪烁 |
| `commands[].audio` | string | 是 | `off` / `soft` / `urgent` / `none` |
| `commands[].arrow` | string | 是 | `left` / `right` / `none` |
| `commands[].position` | object | 否 | 目标摆放位置 |
| `commands[].ttlMs` | number | 是 | 指令有效时间 |

响应：

```json
{
  "requestId": "cmd_20260610_0001",
  "status": "accepted",
  "accepted": 6,
  "rejected": 0,
  "message": "cluster command accepted"
}
```

## 5. 网关到 ESP32：单设备命令

推荐使用 MQTT。

Topic：

```text
smartcone/cmd/{deviceId}
```

示例：

```text
smartcone/cmd/cone_04
```

Payload：

```json
{
  "seq": 1024,
  "mode": "BLOCK_RED",
  "ledColor": "#dc2626",
  "blink": true,
  "audio": "urgent",
  "arrow": "none",
  "ttlMs": 5000
}
```

ESP32 必须处理字段：

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `seq` | number | 指令序号，避免重复执行 |
| `mode` | string | 工作模式 |
| `ledColor` | string | LED 颜色 |
| `blink` | boolean | 是否闪烁 |
| `audio` | string | 声音策略 |
| `arrow` | string | 箭头方向 |
| `ttlMs` | number | 有效时间 |

ESP32 执行建议：

1. 收到命令后比较 `seq`，小于或等于上次执行序号则丢弃。
2. 立即切换 LED、蜂鸣器、箭头显示。
3. 发布 ACK。
4. 超过 `ttlMs` 且没有新命令时回到 `STANDBY_DIM`。

## 6. ESP32 到网关：ACK 回执

Topic：

```text
smartcone/ack/{deviceId}
```

Payload：

```json
{
  "id": "cone_04",
  "seq": 1024,
  "status": "ok",
  "latencyMs": 48,
  "timestamp": 1781073000000
}
```

`status` 枚举：

| status | 含义 |
| --- | --- |
| `ok` | 已执行 |
| `fail` | 执行失败 |
| `busy` | 设备忙 |
| `invalid_command` | 命令不合法 |
| `low_battery` | 电量过低 |

## 7. ESP32 到网关：状态上报

Topic：

```text
smartcone/status/{deviceId}
```

Payload：

```json
{
  "id": "cone_04",
  "online": true,
  "battery": 74,
  "rssi": -61,
  "mode": "BLOCK_RED",
  "fallen": false,
  "crowdLevel": 0,
  "position": {
    "x": 3.6,
    "y": 0.3
  },
  "timestamp": 1781073000000
}
```

建议频率：

- 普通状态：每 3-5 秒上报一次。
- 倒伏、低电量、离线恢复：立即上报。
- 人流检测变化：变化超过阈值时上报。

## 8. 路径规划算法输入

HTTP：

```text
POST /api/planner/route
Content-Type: application/json
```

请求体：

```json
{
  "requestId": "plan_20260610_0001",
  "mapFrame": "cqu_huxi_local_v1",
  "scene": "活动散场分流",
  "origin": {
    "x": -1.2,
    "y": 2.7
  },
  "destination": {
    "x": 6.3,
    "y": 3.6
  },
  "cones": [
    {
      "id": "cone_01",
      "position": {
        "x": -4.6,
        "y": 0.8
      },
      "battery": 86,
      "online": true,
      "mode": "STANDBY_DIM"
    }
  ],
  "blockedZones": [
    {
      "id": "maintenance_zone_01",
      "type": "polygon",
      "points": [
        { "x": 3.0, "y": -0.8 },
        { "x": 5.2, "y": -0.8 },
        { "x": 5.2, "y": 1.4 },
        { "x": 3.0, "y": 1.4 }
      ]
    }
  ],
  "crowdZones": [
    {
      "id": "bus_stop_crowd",
      "center": {
        "x": 5.0,
        "y": 2.8
      },
      "radius": 2.0,
      "level": 3
    }
  ]
}
```

说明：

- `blockedZones` 是不可通行区域。
- `crowdZones.level` 建议范围为 `0-3`。
- 算法可基于 `blockedZones`、`crowdZones` 和起终点生成避让路线。

## 9. 路径规划算法输出

响应：

```json
{
  "requestId": "plan_20260610_0001",
  "status": "ok",
  "route": {
    "distanceM": 86.5,
    "etaSec": 72,
    "polyline": [
      { "x": -1.2, "y": 2.7 },
      { "x": 1.4, "y": 3.0 },
      { "x": 4.9, "y": 3.6 },
      { "x": 6.3, "y": 3.6 }
    ]
  },
  "assignments": [
    {
      "coneId": "cone_01",
      "mode": "GUIDE_RIGHT_ARROW",
      "arrow": "right",
      "ledColor": "#facc15",
      "audio": "off"
    },
    {
      "coneId": "cone_04",
      "mode": "BLOCK_RED",
      "arrow": "none",
      "ledColor": "#dc2626",
      "audio": "urgent"
    }
  ]
}
```

网关收到 `assignments` 后，应转换为第 4 节的 `commands`，再拆成第 5 节的 ESP32 单设备命令。

## 10. WebSocket 事件格式

前端连接：

```text
ws://localhost:8080/ws
```

通用包格式：

```json
{
  "type": "event.name",
  "requestId": "optional",
  "payload": {}
}
```

事件类型：

| type | 方向 | 说明 |
| --- | --- | --- |
| `cluster.command` | 前端 -> 网关 | 下发集群命令 |
| `cluster.ack` | 网关 -> 前端 | 返回批量 ACK |
| `cone.status` | 网关 -> 前端 | 推送设备状态 |
| `planner.request` | 前端 -> 算法 | 请求路径规划 |
| `planner.response` | 算法 -> 前端 | 返回规划结果 |
| `gateway.status` | 网关 -> 前端 | 网关在线、延迟、链路数 |

## 11. 错误响应

```json
{
  "requestId": "cmd_20260610_0001",
  "status": "error",
  "code": "INVALID_MODE",
  "message": "unknown mode: GUIDE_UP"
}
```

错误码：

| code | 说明 |
| --- | --- |
| `INVALID_JSON` | JSON 解析失败 |
| `INVALID_MODE` | 未知模式 |
| `DEVICE_OFFLINE` | 设备离线 |
| `GATEWAY_OFFLINE` | 网关离线 |
| `PLANNER_FAILED` | 路径规划失败 |
| `TIMEOUT` | 超时 |

## 12. ESP32 对接建议

ESP32 推荐依赖：

- WiFi
- PubSubClient 或 AsyncMqttClient
- ArduinoJson
- FastLED 或 NeoPixel LED 库

ESP32 端最小逻辑：

1. 连接 WiFi。
2. 连接 MQTT Broker。
3. 订阅 `smartcone/cmd/{deviceId}`。
4. 收到 JSON 后解析 `seq`、`mode`、`ledColor`、`blink`、`audio`、`arrow`。
5. 执行灯光、蜂鸣器、箭头显示。
6. 发布 `smartcone/ack/{deviceId}`。
7. 定时发布 `smartcone/status/{deviceId}`。

## 13. 最小联调顺序

1. 先让 ESP32 固定订阅 `smartcone/cmd/cone_01`。
2. 用 MQTTX 或 Mosquitto 手动发布单设备命令。
3. 确认 ESP32 LED / 蜂鸣器 / 箭头执行正确。
4. 让 ESP32 发布 ACK。
5. 写本地网关，把集群命令拆成多个 MQTT topic。
6. 接入前端 demo 的 JSON 指令。
7. 最后接入路径规划算法。

