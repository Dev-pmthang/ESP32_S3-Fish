idf_component_register(
    SRCS "main.cpp" "display.cpp" "gfx.cpp" "aquarium.cpp" "jellyfish.cpp" "manta.cpp" "solar.cpp" "zodiac.cpp"
    INCLUDE_DIRS "."
                       EMBED_FILES "zodiac_art.bin"
    REQUIRES esp_lcd esp_driver_spi esp_driver_gpio esp_driver_ledc esp_timer
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -fno-math-errno -Wno-missing-field-initializers)

# Chọn board khi build: idf.py -B build_kit -DBOARD_S3_MINI=0 build  (mặc định 1 = ESP32-S3 Super Mini)
if(DEFINED BOARD_S3_MINI)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE BOARD_S3_MINI=${BOARD_S3_MINI})
endif()
