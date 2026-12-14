idf_component_register(SRCS "main.cpp" "pads.c" "speaker.c" "pcm.cpp" "../../games/console.cpp"
                       PRIV_REQUIRES linecore bluepad32 btstack nvs_flash esp_timer
                       esp_driver_gpio esp_driver_rmt esp_driver_spi esp_system)
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
