idf_component_register(
    SRCS "smartcone_mqtt.c"
    INCLUDE_DIRS "include"
    REQUIRES mqtt device_protocol esp_timer esp_event esp_common log
)
