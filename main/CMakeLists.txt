idf_component_register(
    SRCS
    	"main.cpp"
    	"events.cpp"
    	"task.cpp"
    	"scheduler.cpp"
    	"wifi.cpp"
    	"application.cpp"
		"http_server.cpp"
    	"http_client.cpp"
    	"configuration.cpp"
    	"filesystem.cpp"
    	"nvs.cpp"
		"internet_config.cpp"
		"mdns.cpp"
		"peripherals.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_wifi nvs_flash esp_http_server esp_http_client esp_https_server esp_netif esp_driver_gpio esp_timer)