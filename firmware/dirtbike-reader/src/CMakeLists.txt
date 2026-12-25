if(SIM) # env e290-sim: the host tests' fake pump in place of the BLE link (sim_pump.c)
    set(srcs main.c sim_pump.c ../host_test/fake_pump.c epd.c display.c power.c battflash.c store.c setup.c upload.c)
    set(incs . ../host_test)
else()
    set(srcs main.c ble.c epd.c display.c power.c battflash.c store.c setup.c upload.c)
    set(incs .)
endif()
if(BOARD_REVB) # env revb: hardware/rev-b (fuel gauge, charger, hardware watchdog)
    list(APPEND srcs fuelgauge.c revb.c)
endif()
idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${incs}
                       REQUIRES core bt nvs_flash esp_wifi esp_netif esp_http_server esp_adc
                                esp_driver_gpio esp_driver_i2c esp_driver_spi esp_driver_tsens esp_pm esp_timer
                                esp_http_client esp_app_format esp_partition app_update
                                esp_driver_usb_serial_jtag hal mbedtls)
if(SIM AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SIM)
endif()
if(LIGHT_SLEEP AND NOT CMAKE_BUILD_EARLY_EXPANSION) # env e290-lightsleep (POWER.md)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LIGHT_SLEEP)
endif()
if(BOARD_REVB AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BOARD_REVB)
endif()
