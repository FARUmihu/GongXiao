#include "device_protocol.h"

#include <string.h>

#include "cJSON.h"

typedef struct {
    const char *name;
    int value;
} enum_map_t;

static const enum_map_t s_mode_map[] = {
    {"STANDBY_DIM", DEVICE_PROTOCOL_MODE_STANDBY_DIM},
    {"BLOCK_RED", DEVICE_PROTOCOL_MODE_BLOCK_RED},
    {"GUIDE_LEFT_ARROW", DEVICE_PROTOCOL_MODE_GUIDE_LEFT_ARROW},
    {"GUIDE_RIGHT_ARROW", DEVICE_PROTOCOL_MODE_GUIDE_RIGHT_ARROW},
    {"WARN_CROWD_ORANGE", DEVICE_PROTOCOL_MODE_WARN_CROWD_ORANGE},
    {"ALARM_HELP_RED", DEVICE_PROTOCOL_MODE_ALARM_HELP_RED},
    {"ALARM_FALLEN_RED", DEVICE_PROTOCOL_MODE_ALARM_FALLEN_RED},
    {"OFFLINE", DEVICE_PROTOCOL_MODE_OFFLINE},
};

static const enum_map_t s_audio_map[] = {
    {"off", DEVICE_PROTOCOL_AUDIO_OFF},
    {"soft", DEVICE_PROTOCOL_AUDIO_SOFT},
    {"urgent", DEVICE_PROTOCOL_AUDIO_URGENT},
    {"none", DEVICE_PROTOCOL_AUDIO_NONE},
};

static const enum_map_t s_arrow_map[] = {
    {"none", DEVICE_PROTOCOL_ARROW_NONE},
    {"left", DEVICE_PROTOCOL_ARROW_LEFT},
    {"right", DEVICE_PROTOCOL_ARROW_RIGHT},
};

static bool parse_enum(const cJSON *item, const enum_map_t *map, size_t map_len, int *out)
{
    if (!cJSON_IsString(item) || item->valuestring == NULL || out == NULL) {
        return false;
    }

    for (size_t i = 0; i < map_len; ++i) {
        if (strcmp(item->valuestring, map[i].name) == 0) {
            *out = map[i].value;
            return true;
        }
    }

    return false;
}

static const char *enum_to_string(int value, const enum_map_t *map, size_t map_len)
{
    for (size_t i = 0; i < map_len; ++i) {
        if (map[i].value == value) {
            return map[i].name;
        }
    }

    return "unknown";
}

static bool parse_u32(const cJSON *item, uint32_t *out)
{
    if (!cJSON_IsNumber(item) || out == NULL) {
        return false;
    }

    double value = item->valuedouble;
    if (value < 0.0 || value > 4294967295.0) {
        return false;
    }

    uint32_t parsed = (uint32_t)value;
    if ((double)parsed != value) {
        return false;
    }

    *out = parsed;
    return true;
}

static bool is_hex_digit(char ch)
{
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

static bool parse_led_color(const cJSON *item, char led_color[DEVICE_PROTOCOL_LED_COLOR_LEN])
{
    if (!cJSON_IsString(item) || item->valuestring == NULL || led_color == NULL) {
        return false;
    }

    const char *value = item->valuestring;
    if (strlen(value) != DEVICE_PROTOCOL_LED_COLOR_LEN - 1 || value[0] != '#') {
        return false;
    }

    for (size_t i = 1; i < DEVICE_PROTOCOL_LED_COLOR_LEN - 1; ++i) {
        if (!is_hex_digit(value[i])) {
            return false;
        }
    }

    memcpy(led_color, value, DEVICE_PROTOCOL_LED_COLOR_LEN);
    return true;
}

void device_protocol_seq_tracker_init(device_protocol_seq_tracker_t *tracker)
{
    if (tracker == NULL) {
        return;
    }

    tracker->has_last_seq = false;
    tracker->last_seq = 0;
}

esp_err_t device_protocol_parse_command(const char *json,
                                        size_t json_len,
                                        device_protocol_command_t *command)
{
    if (json == NULL || command == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t parse_len = json_len == 0 ? strlen(json) : json_len;
    if (parse_len == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    cJSON *root = cJSON_ParseWithLength(json, parse_len);
    if (root == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t result = ESP_ERR_INVALID_ARG;
    device_protocol_command_t parsed = {0};
    int enum_value = 0;

    if (!cJSON_IsObject(root)) {
        goto cleanup;
    }

    if (!parse_u32(cJSON_GetObjectItemCaseSensitive(root, "seq"), &parsed.seq)) {
        goto cleanup;
    }

    if (!parse_enum(cJSON_GetObjectItemCaseSensitive(root, "mode"),
                    s_mode_map,
                    sizeof(s_mode_map) / sizeof(s_mode_map[0]),
                    &enum_value)) {
        goto cleanup;
    }
    parsed.mode = (device_protocol_mode_t)enum_value;

    if (!parse_led_color(cJSON_GetObjectItemCaseSensitive(root, "ledColor"), parsed.led_color)) {
        goto cleanup;
    }

    const cJSON *blink = cJSON_GetObjectItemCaseSensitive(root, "blink");
    if (!cJSON_IsBool(blink)) {
        goto cleanup;
    }
    parsed.blink = cJSON_IsTrue(blink);

    if (!parse_enum(cJSON_GetObjectItemCaseSensitive(root, "audio"),
                    s_audio_map,
                    sizeof(s_audio_map) / sizeof(s_audio_map[0]),
                    &enum_value)) {
        goto cleanup;
    }
    parsed.audio = (device_protocol_audio_t)enum_value;

    if (!parse_enum(cJSON_GetObjectItemCaseSensitive(root, "arrow"),
                    s_arrow_map,
                    sizeof(s_arrow_map) / sizeof(s_arrow_map[0]),
                    &enum_value)) {
        goto cleanup;
    }
    parsed.arrow = (device_protocol_arrow_t)enum_value;

    if (!parse_u32(cJSON_GetObjectItemCaseSensitive(root, "ttlMs"), &parsed.ttl_ms) ||
        parsed.ttl_ms == 0) {
        goto cleanup;
    }

    *command = parsed;
    result = ESP_OK;

cleanup:
    cJSON_Delete(root);
    return result;
}

esp_err_t device_protocol_accept_command_seq(device_protocol_seq_tracker_t *tracker,
                                             const device_protocol_command_t *command)
{
    if (tracker == NULL || command == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (tracker->has_last_seq && command->seq <= tracker->last_seq) {
        return ESP_ERR_INVALID_STATE;
    }

    tracker->last_seq = command->seq;
    tracker->has_last_seq = true;
    return ESP_OK;
}

esp_err_t device_protocol_parse_and_accept_command(const char *json,
                                                   size_t json_len,
                                                   device_protocol_seq_tracker_t *tracker,
                                                   device_protocol_command_t *command)
{
    esp_err_t err = device_protocol_parse_command(json, json_len, command);
    if (err != ESP_OK) {
        return err;
    }

    return device_protocol_accept_command_seq(tracker, command);
}

const char *device_protocol_mode_to_string(device_protocol_mode_t mode)
{
    return enum_to_string(mode, s_mode_map, sizeof(s_mode_map) / sizeof(s_mode_map[0]));
}

const char *device_protocol_audio_to_string(device_protocol_audio_t audio)
{
    return enum_to_string(audio, s_audio_map, sizeof(s_audio_map) / sizeof(s_audio_map[0]));
}

const char *device_protocol_arrow_to_string(device_protocol_arrow_t arrow)
{
    return enum_to_string(arrow, s_arrow_map, sizeof(s_arrow_map) / sizeof(s_arrow_map[0]));
}
