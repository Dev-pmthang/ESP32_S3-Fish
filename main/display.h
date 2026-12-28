#pragma once
#include <stdint.h>
#include "esp_err.h"

// Driver ST7789 qua esp_lcd (SPI2 + DMA). Truyền khung hình bất đồng bộ.
namespace display {

esp_err_t init();
void      setBrightness(uint8_t level);          // 0..255

// Bắt đầu gửi cả khung hình (W*H RGB565 big-endian) qua DMA.
// Hàm chờ khung trước gửi xong rồi mới bắt đầu, sau đó trả về ngay.
void      flush(const uint16_t* fb);

// Chờ lần gửi DMA hiện tại xong (dùng khi chỉ có 1 framebuffer).
void      waitDone();

} // namespace display
