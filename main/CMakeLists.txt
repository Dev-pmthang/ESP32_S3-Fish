idf_component_register(
    SRCS "main.cpp" "display.cpp" "gfx.cpp" "aquarium.cpp" "jellyfish.cpp" "manta.cpp" "solar.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_lcd esp_driver_spi esp_driver_gpio esp_driver_ledc esp_timer
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -fno-math-errno -Wno-missing-field-initializers)
