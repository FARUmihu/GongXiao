# WiFi 管理模块

## 模块作用

本模块负责 ESP32-S3 的 WiFi STA 连接管理：

- 初始化 NVS、`esp_netif`、默认事件循环和 WiFi 驱动
- 使用 `sdkconfig` 中配置的 SSID/密码连接 2.4 GHz WiFi
- 断线后自动重连
- 提供连接状态查询和等待连接接口

本模块不处理 MQTT，也不解析业务 JSON。

## 配置项

通过 `idf.py menuconfig` 设置：

```text
Smart Cone WiFi Configuration
  WiFi SSID
  WiFi password
  Maximum WiFi reconnect attempts
  WiFi connect timeout in milliseconds
```

对应 Kconfig 符号：

```text
CONFIG_SMARTCONE_WIFI_SSID
CONFIG_SMARTCONE_WIFI_PASSWORD
CONFIG_SMARTCONE_WIFI_MAX_RETRY
CONFIG_SMARTCONE_WIFI_CONNECT_TIMEOUT_MS
```

## 对外接口

```c
#include "wifi_manager.h"
```

主要函数：

```c
bool wifi_manager_is_configured(void);
esp_err_t wifi_manager_start(void);
esp_err_t wifi_manager_wait_connected(uint32_t timeout_ms);
bool wifi_manager_is_connected(void);
wifi_manager_state_t wifi_manager_get_state(void);
```

## 注意事项

- ESP32-S3 只能连接 2.4 GHz WiFi。
- 当前密码来自本地 `sdkconfig`，不要把包含真实密码的配置提交到公共仓库。
- `CONFIG_SMARTCONE_WIFI_MAX_RETRY=0` 表示持续重连。
