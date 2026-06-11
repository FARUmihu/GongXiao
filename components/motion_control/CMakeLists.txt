idf_component_register(
    SRCS "motion_control.c"
    INCLUDE_DIRS "include"
    REQUIRES chassis motion_solver freertos log
)
