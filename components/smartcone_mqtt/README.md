# Smart Cone MQTT Component

## Purpose

`smartcone_mqtt` connects the ESP-IDF MQTT client with the existing
`device_protocol` parser.

It provides:

- MQTT client initialization and start/stop APIs.
- Subscription to `smartcone/cmd/{deviceId}`.
- JSON command parsing through `device_protocol_parse_command()`.
- Per-device `seq` duplicate and stale command filtering.
- ACK publishing to `smartcone/ack/{deviceId}`.
- Optional command callback for application code.

Runtime MQTT testing is intentionally left for the WiFi/network integration
stage.

## Configuration

Set these values through `idf.py menuconfig` or `sdkconfig`:

```text
Smart Cone MQTT Configuration
  Smart cone device ID
  MQTT broker URI
  MQTT topic prefix
  MQTT username
  MQTT password
  MQTT QoS
  Maximum MQTT command payload length
  MQTT client buffer size
  MQTT keepalive in seconds
  MQTT reconnect timeout in milliseconds
```

Default topics with `CONFIG_SMARTCONE_DEVICE_ID="cone_01"` are:

```text
smartcone/cmd/cone_01
smartcone/ack/cone_01
```

## API

```c
#include "smartcone_mqtt.h"
```

Main APIs:

```c
bool smartcone_mqtt_is_configured(void);
esp_err_t smartcone_mqtt_init(const smartcone_mqtt_config_t *config);
esp_err_t smartcone_mqtt_start(void);
esp_err_t smartcone_mqtt_stop(void);
bool smartcone_mqtt_is_connected(void);
esp_err_t smartcone_mqtt_publish_ack(uint32_t seq, smartcone_mqtt_ack_status_t status);
```

Example callback registration:

```c
static esp_err_t handle_command(const device_protocol_command_t *command, void *ctx)
{
    (void)ctx;
    return ESP_OK;
}

void app_main(void)
{
    smartcone_mqtt_config_t mqtt_config = {
        .command_handler = handle_command,
    };

    ESP_ERROR_CHECK(smartcone_mqtt_init(&mqtt_config));
    ESP_ERROR_CHECK(smartcone_mqtt_start());
}
```
