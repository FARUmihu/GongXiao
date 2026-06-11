idf_component_register(
    SRCS "chassis.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_gpio esp_driver_ledc log
)
