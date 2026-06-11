#include "smartcone_mqtt.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "mqtt_client.h"
#include "sdkconfig.h"

#define SMARTCONE_MQTT_TOPIC_MAX_LEN 96

static const char *TAG = "smartcone_mqtt";

static esp_mqtt_client_handle_t s_client;
static smartcone_mqtt_config_t s_config;
static device_protocol_seq_tracker_t s_seq_tracker;
static bool s_initialized;
static bool s_started;
static bool s_connected;

static char s_cmd_topic[SMARTCONE_MQTT_TOPIC_MAX_LEN];
static char s_ack_topic[SMARTCONE_MQTT_TOPIC_MAX_LEN];
static char s_payload_buffer[CONFIG_SMARTCONE_MQTT_COMMAND_PAYLOAD_MAX_LEN + 1];
static int s_payload_expected_len;
static int s_payload_received_len;
static bool s_payload_too_large;

static esp_err_t build_topic(char *buffer, size_t buffer_len, const char *kind)
{
    int written = snprintf(buffer,
                           buffer_len,
                           "%s/%s/%s",
                           CONFIG_SMARTCONE_MQTT_TOPIC_PREFIX,
                           kind,
                           CONFIG_SMARTCONE_DEVICE_ID);
    if (written < 0 || (size_t)written >= buffer_len) {
        return ESP_ERR_INVALID_SIZE;
    }

    return ESP_OK;
}

static bool event_topic_matches(const esp_mqtt_event_handle_t event, const char *topic)
{
    size_t topic_len = strlen(topic);
    return event->topic != NULL &&
           event->topic_len == (int)topic_len &&
           strncmp(event->topic, topic, topic_len) == 0;
}

static void reset_payload_buffer(void)
{
    s_payload_expected_len = 0;
    s_payload_received_len = 0;
    s_payload_too_large = false;
    s_payload_buffer[0] = '\0';
}

static void handle_complete_payload(const char *payload, size_t payload_len)
{
    device_protocol_command_t command;
    esp_err_t err = device_protocol_parse_command(payload, payload_len, &command);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "invalid command JSON");
        smartcone_mqtt_publish_ack(0, SMARTCONE_MQTT_ACK_INVALID_COMMAND);
        return;
    }

    err = device_protocol_accept_command_seq(&s_seq_tracker, &command);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "rejected duplicate or stale seq=%lu", (unsigned long)command.seq);
        smartcone_mqtt_publish_ack(command.seq, SMARTCONE_MQTT_ACK_INVALID_COMMAND);
        return;
    }

    ESP_LOGI(TAG,
             "command accepted: seq=%lu mode=%s ttlMs=%lu",
             (unsigned long)command.seq,
             device_protocol_mode_to_string(command.mode),
             (unsigned long)command.ttl_ms);

    err = ESP_OK;
    if (s_config.command_handler != NULL) {
        err = s_config.command_handler(&command, s_config.user_ctx);
    }

    smartcone_mqtt_publish_ack(command.seq,
                               err == ESP_OK ? SMARTCONE_MQTT_ACK_OK : SMARTCONE_MQTT_ACK_FAIL);
}

static void handle_mqtt_data(const esp_mqtt_event_handle_t event)
{
    if (event->current_data_offset == 0) {
        reset_payload_buffer();

        if (!event_topic_matches(event, s_cmd_topic)) {
            ESP_LOGW(TAG, "ignored message on unexpected topic");
            return;
        }

        s_payload_expected_len = event->total_data_len;

        if (s_payload_expected_len <= 0 ||
            s_payload_expected_len > CONFIG_SMARTCONE_MQTT_COMMAND_PAYLOAD_MAX_LEN) {
            s_payload_too_large = true;
            ESP_LOGW(TAG,
                     "command payload too large: %d bytes, max=%d",
                     s_payload_expected_len,
                     CONFIG_SMARTCONE_MQTT_COMMAND_PAYLOAD_MAX_LEN);
            smartcone_mqtt_publish_ack(0, SMARTCONE_MQTT_ACK_INVALID_COMMAND);
            return;
        }
    } else if (s_payload_expected_len == 0) {
        return;
    }

    if (s_payload_too_large) {
        return;
    }

    if (event->current_data_offset != s_payload_received_len ||
        event->current_data_offset + event->data_len > CONFIG_SMARTCONE_MQTT_COMMAND_PAYLOAD_MAX_LEN) {
        reset_payload_buffer();
        ESP_LOGW(TAG, "unexpected MQTT payload fragment");
        smartcone_mqtt_publish_ack(0, SMARTCONE_MQTT_ACK_INVALID_COMMAND);
        return;
    }

    memcpy(&s_payload_buffer[event->current_data_offset], event->data, event->data_len);
    s_payload_received_len += event->data_len;

    if (s_payload_received_len == s_payload_expected_len) {
        s_payload_buffer[s_payload_received_len] = '\0';
        handle_complete_payload(s_payload_buffer, (size_t)s_payload_received_len);
        reset_payload_buffer();
    }
}

static void mqtt_event_handler(void *handler_args,
                               esp_event_base_t base,
                               int32_t event_id,
                               void *event_data)
{
    (void)handler_args;
    (void)base;

    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        s_connected = true;
        reset_payload_buffer();
        ESP_LOGI(TAG, "MQTT connected");
        esp_mqtt_client_subscribe(s_client, s_cmd_topic, CONFIG_SMARTCONE_MQTT_QOS);
        ESP_LOGI(TAG, "subscribed: %s", s_cmd_topic);
        break;
    case MQTT_EVENT_DISCONNECTED:
        s_connected = false;
        reset_payload_buffer();
        ESP_LOGW(TAG, "MQTT disconnected");
        break;
    case MQTT_EVENT_DATA:
        handle_mqtt_data(event);
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGE(TAG, "MQTT event error");
        break;
    default:
        break;
    }
}

bool smartcone_mqtt_is_configured(void)
{
    return strlen(CONFIG_SMARTCONE_MQTT_BROKER_URI) > 0 &&
           strlen(CONFIG_SMARTCONE_DEVICE_ID) > 0 &&
           strlen(CONFIG_SMARTCONE_MQTT_TOPIC_PREFIX) > 0;
}

const char *smartcone_mqtt_get_device_id(void)
{
    return CONFIG_SMARTCONE_DEVICE_ID;
}

const char *smartcone_mqtt_get_broker_uri(void)
{
    return CONFIG_SMARTCONE_MQTT_BROKER_URI;
}

esp_err_t smartcone_mqtt_init(const smartcone_mqtt_config_t *config)
{
    if (s_initialized) {
        return ESP_OK;
    }
    if (!smartcone_mqtt_is_configured()) {
        return ESP_ERR_INVALID_STATE;
    }

    if (config != NULL) {
        s_config = *config;
    } else {
        memset(&s_config, 0, sizeof(s_config));
    }

    esp_err_t err = build_topic(s_cmd_topic, sizeof(s_cmd_topic), "cmd");
    if (err != ESP_OK) {
        return err;
    }
    err = build_topic(s_ack_topic, sizeof(s_ack_topic), "ack");
    if (err != ESP_OK) {
        return err;
    }

    const char *username = strlen(CONFIG_SMARTCONE_MQTT_USERNAME) > 0 ?
                           CONFIG_SMARTCONE_MQTT_USERNAME :
                           NULL;
    const char *password = strlen(CONFIG_SMARTCONE_MQTT_PASSWORD) > 0 ?
                           CONFIG_SMARTCONE_MQTT_PASSWORD :
                           NULL;

    esp_mqtt_client_config_t mqtt_config = {
        .broker.address.uri = CONFIG_SMARTCONE_MQTT_BROKER_URI,
        .credentials.client_id = CONFIG_SMARTCONE_DEVICE_ID,
        .credentials.username = username,
        .credentials.authentication.password = password,
        .session.keepalive = CONFIG_SMARTCONE_MQTT_KEEPALIVE_SEC,
        .network.reconnect_timeout_ms = CONFIG_SMARTCONE_MQTT_RECONNECT_TIMEOUT_MS,
        .buffer.size = CONFIG_SMARTCONE_MQTT_BUFFER_SIZE,
        .buffer.out_size = CONFIG_SMARTCONE_MQTT_BUFFER_SIZE,
    };

    s_client = esp_mqtt_client_init(&mqtt_config);
    if (s_client == NULL) {
        return ESP_ERR_NO_MEM;
    }

    err = esp_mqtt_client_register_event(s_client,
                                         ESP_EVENT_ANY_ID,
                                         mqtt_event_handler,
                                         NULL);
    if (err != ESP_OK) {
        esp_mqtt_client_destroy(s_client);
        s_client = NULL;
        return err;
    }

    device_protocol_seq_tracker_init(&s_seq_tracker);
    reset_payload_buffer();
    s_initialized = true;

    ESP_LOGI(TAG,
             "MQTT manager initialized: broker=%s cmd=%s ack=%s",
             CONFIG_SMARTCONE_MQTT_BROKER_URI,
             s_cmd_topic,
             s_ack_topic);
    return ESP_OK;
}

esp_err_t smartcone_mqtt_start(void)
{
    esp_err_t err = smartcone_mqtt_init(NULL);
    if (err != ESP_OK) {
        return err;
    }
    if (s_started) {
        return ESP_OK;
    }

    err = esp_mqtt_client_start(s_client);
    if (err == ESP_OK) {
        s_started = true;
    }

    return err;
}

esp_err_t smartcone_mqtt_stop(void)
{
    if (!s_initialized || s_client == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!s_started) {
        return ESP_OK;
    }

    esp_err_t err = esp_mqtt_client_stop(s_client);
    if (err == ESP_OK) {
        s_started = false;
        s_connected = false;
        reset_payload_buffer();
    }

    return err;
}

bool smartcone_mqtt_is_connected(void)
{
    return s_connected;
}

esp_err_t smartcone_mqtt_publish_ack(uint32_t seq, smartcone_mqtt_ack_status_t status)
{
    if (!s_initialized || s_client == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    char payload[160];
    int64_t timestamp_ms = esp_timer_get_time() / 1000;
    int written = snprintf(payload,
                           sizeof(payload),
                           "{\"id\":\"%s\",\"seq\":%lu,\"status\":\"%s\","
                           "\"latencyMs\":0,\"timestamp\":%lld}",
                           CONFIG_SMARTCONE_DEVICE_ID,
                           (unsigned long)seq,
                           smartcone_mqtt_ack_status_to_string(status),
                           (long long)timestamp_ms);
    if (written < 0 || (size_t)written >= sizeof(payload)) {
        return ESP_ERR_INVALID_SIZE;
    }

    int msg_id = esp_mqtt_client_publish(s_client,
                                         s_ack_topic,
                                         payload,
                                         written,
                                         CONFIG_SMARTCONE_MQTT_QOS,
                                         0);
    if (msg_id < 0) {
        return ESP_FAIL;
    }

    ESP_LOGI(TAG,
             "ack published: seq=%lu status=%s msg_id=%d",
             (unsigned long)seq,
             smartcone_mqtt_ack_status_to_string(status),
             msg_id);
    return ESP_OK;
}

const char *smartcone_mqtt_ack_status_to_string(smartcone_mqtt_ack_status_t status)
{
    switch (status) {
    case SMARTCONE_MQTT_ACK_OK:
        return "ok";
    case SMARTCONE_MQTT_ACK_FAIL:
        return "fail";
    case SMARTCONE_MQTT_ACK_BUSY:
        return "busy";
    case SMARTCONE_MQTT_ACK_INVALID_COMMAND:
        return "invalid_command";
    case SMARTCONE_MQTT_ACK_LOW_BATTERY:
        return "low_battery";
    default:
        return "fail";
    }
}
