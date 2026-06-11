#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "device_protocol.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SMARTCONE_MQTT_ACK_OK = 0,
    SMARTCONE_MQTT_ACK_FAIL,
    SMARTCONE_MQTT_ACK_BUSY,
    SMARTCONE_MQTT_ACK_INVALID_COMMAND,
    SMARTCONE_MQTT_ACK_LOW_BATTERY,
} smartcone_mqtt_ack_status_t;

typedef esp_err_t (*smartcone_mqtt_command_handler_t)(const device_protocol_command_t *command,
                                                      void *user_ctx);

typedef struct {
    smartcone_mqtt_command_handler_t command_handler;
    void *user_ctx;
} smartcone_mqtt_config_t;

bool smartcone_mqtt_is_configured(void);
const char *smartcone_mqtt_get_device_id(void);
const char *smartcone_mqtt_get_broker_uri(void);

esp_err_t smartcone_mqtt_init(const smartcone_mqtt_config_t *config);
esp_err_t smartcone_mqtt_start(void);
esp_err_t smartcone_mqtt_stop(void);

bool smartcone_mqtt_is_connected(void);

esp_err_t smartcone_mqtt_publish_ack(uint32_t seq, smartcone_mqtt_ack_status_t status);
const char *smartcone_mqtt_ack_status_to_string(smartcone_mqtt_ack_status_t status);

#ifdef __cplusplus
}
#endif
