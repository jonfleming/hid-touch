idf_component_register(
    SRCS "main.c" "hid_keyboard.c"
    INCLUDE_DIRS "."
    REQUIRES nvs_flash bt
)
