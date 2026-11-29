idf_component_register(
    SRCS "main.c" "storage.c" "socket.c"
    INCLUDE_DIRS "."
    REQUIRES nvs_flash esp_wifi esp_netif
)
