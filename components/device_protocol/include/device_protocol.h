#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DEVICE_PROTOCOL_LED_COLOR_LEN 8

typedef enum {
    DEVICE_PROTOCOL_MODE_STANDBY_DIM = 0,
    DEVICE_PROTOCOL_MODE_BLOCK_RED,
    DEVICE_PROTOCOL_MODE_GUIDE_LEFT_ARROW,
    DEVICE_PROTOCOL_MODE_GUIDE_RIGHT_ARROW,
    DEVICE_PROTOCOL_MODE_WARN_CROWD_ORANGE,
    DEVICE_PROTOCOL_MODE_ALARM_HELP_RED,
    DEVICE_PROTOCOL_MODE_ALARM_FALLEN_RED,
    DEVICE_PROTOCOL_MODE_OFFLINE,
} device_protocol_mode_t;

typedef enum {
    DEVICE_PROTOCOL_AUDIO_OFF = 0,
    DEVICE_PROTOCOL_AUDIO_SOFT,
    DEVICE_PROTOCOL_AUDIO_URGENT,
    DEVICE_PROTOCOL_AUDIO_NONE,
} device_protocol_audio_t;

typedef enum {
    DEVICE_PROTOCOL_ARROW_NONE = 0,
    DEVICE_PROTOCOL_ARROW_LEFT,
    DEVICE_PROTOCOL_ARROW_RIGHT,
} device_protocol_arrow_t;

typedef struct {
    uint32_t seq;
    device_protocol_mode_t mode;
    char led_color[DEVICE_PROTOCOL_LED_COLOR_LEN];
    bool blink;
    device_protocol_audio_t audio;
    device_protocol_arrow_t arrow;
    uint32_t ttl_ms;
} device_protocol_command_t;

typedef struct {
    bool has_last_seq;
    uint32_t last_seq;
} device_protocol_seq_tracker_t;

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

const char *device_protocol_mode_to_string(device_protocol_mode_t mode);
const char *device_protocol_audio_to_string(device_protocol_audio_t audio);
const char *device_protocol_arrow_to_string(device_protocol_arrow_t arrow);

#ifdef __cplusplus
}
#endif
