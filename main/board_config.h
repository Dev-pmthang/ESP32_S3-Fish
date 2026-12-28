#pragma once
// ============================================================
//  Cấu hình chân - ESP32-S3  <->  ST7789 1.54" 240x240 SPI
// ============================================================
//  Module ST7789      ESP32-S3
//  GND            ->  GND
//  VCC            ->  3V3
//  SCL / SCK      ->  GPIO12  (FSPI CLK)
//  SDA / MOSI     ->  GPIO11  (FSPI MOSI)
//  RES / RST      ->  GPIO5
//  DC             ->  GPIO6
//  CS             ->  GPIO7   (module không có chân CS -> đặt -1)
//  BLK / BL       ->  GPIO15  (nối thẳng 3V3 -> đặt -1)
//  Nút cho ăn     ->  GPIO0   (nút BOOT trên board)
// ============================================================

#define PIN_TFT_SCLK   12
#define PIN_TFT_MOSI   11
#define PIN_TFT_CS      7
#define PIN_TFT_DC      6
#define PIN_TFT_RST     5
#define PIN_TFT_BL     15

#define PIN_BTN_FEED    0

#define LCD_H_RES     240
#define LCD_V_RES     240

// Tần số SPI. 40MHz chạy ổn với hầu hết module, có thể thử 80MHz.
#define TFT_SPI_FREQ_HZ   (40 * 1000 * 1000)

// Module 1.54" không có chân CS thường phải dùng SPI mode 3.
#if PIN_TFT_CS < 0
  #define TFT_SPI_MODE 3
#else
  #define TFT_SPI_MODE 0
#endif

#define TFT_ROTATION    0      // 0..3
#define TFT_INVERT      1      // Phần lớn panel ST7789 IPS cần invert = 1
#define TFT_BRIGHTNESS  200    // 0..255

// Tự động cho ăn (ms), 0 = tắt
#define AUTO_FEED_MS   90000
