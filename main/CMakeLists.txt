idf_component_register(
    SRCS "main.c" "storage.c" "ds1302.c" "web.c" "socket.c" "usb.c"
    INCLUDE_DIRS "."
    REQUIRES nvs_flash esp_wifi esp_netif esp_driver_usb_serial_jtag
)
