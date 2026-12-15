idf_component_register(
    SRCS "portal.c" "macro.c" "hid_keys.c" "main.c" "hid_keyboard.c"
    INCLUDE_DIRS "."
    REQUIRES nvs_flash bt esp_wifi esp_event esp_netif esp_http_server
)
