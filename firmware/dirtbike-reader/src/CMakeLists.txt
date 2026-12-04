idf_component_register(SRCS main.c ble.c epd.c display.c power.c store.c setup.c
                       INCLUDE_DIRS .
                       REQUIRES core bt nvs_flash esp_wifi esp_netif esp_http_server esp_adc
                                esp_driver_gpio esp_driver_spi esp_driver_tsens esp_pm esp_timer)
