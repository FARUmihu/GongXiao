# 设备协议模块

## 模块作用

本模块负责解析网关下发给单个 ESP32 路锥的 JSON 命令，并维护命令序号去重状态。

它只处理协议字段，不连接 WiFi，也不收发 MQTT。

## 输入 JSON

对应接口文档中 `smartcone/cmd/{deviceId}` 的 payload：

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

## 对外接口

```c
#include "device_protocol.h"
```

主要函数：

```c
void device_protocol_seq_tracker_init(device_protocol_seq_tracker_t *tracker);

esp_err_t device_protocol_parse_command(const char *json,
                                        size_t json_len,
                                        device_protocol_command_t *command);

esp_err_t device_protocol_accept_command_seq(device_protocol_seq_tracker_t *tracker,
                                             const device_protocol_command_t *command);

esp_err_t device_protocol_parse_and_accept_command(const char *json,
                                                   size_t json_len,
                                                   device_protocol_seq_tracker_t *tracker,
                                                   device_protocol_command_t *command);
```

## seq 去重规则

- 首条命令直接接受。
- 后续命令只有 `seq > last_seq` 才接受。
- `seq <= last_seq` 返回 `ESP_ERR_INVALID_STATE`。

## 字段校验

- `seq`：必填，非负整数。
- `mode`：必须是接口文档定义的模式枚举。
- `ledColor`：必须是 `#RRGGBB`。
- `blink`：必须是布尔值。
- `audio`：必须是 `off` / `soft` / `urgent` / `none`。
- `arrow`：必须是 `left` / `right` / `none`。
- `ttlMs`：必填，必须大于 0。
