#pragma once
#include <stdint.h>

// Thư viện vẽ tối giản trên framebuffer RGB565 (byte đã đảo sẵn cho ST7789)
class Gfx {
public:
  enum Align : uint8_t { TL, TC, TR, BL, BC, BR };

  static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    const uint16_t c = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    return (uint16_t)((c >> 8) | (c << 8));   // ST7789 nhận big-endian
  }
  static constexpr uint16_t WHITE = 0xFFFF;
  static constexpr uint16_t BLACK = 0x0000;

  Gfx(int w, int h) : w_(w), h_(h) {}
  void      setBuffer(uint16_t* b) { buf_ = b; }
  uint16_t* buffer() const { return buf_; }
  int width() const { return w_; }
  int height() const { return h_; }

  void fill(uint16_t c);
  void pixel(int x, int y, uint16_t c) {
    if ((unsigned)x < (unsigned)w_ && (unsigned)y < (unsigned)h_) buf_[y * w_ + x] = c;
  }
  void hline(int x, int y, int w, uint16_t c);
  void vline(int x, int y, int h, uint16_t c);
  void fillRect(int x, int y, int w, int h, uint16_t c);
  void rect(int x, int y, int w, int h, uint16_t c);
  void line(int x0, int y0, int x1, int y1, uint16_t c);
  void wideLine(float x0, float y0, float x1, float y1, float r, uint16_t c);
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c);
  void circle(int cx, int cy, int r, uint16_t c);
  void fillCircle(int cx, int cy, int r, uint16_t c);

  // Font 5x7 (ô 6x8), size = hệ số phóng
  void text(const char* s, int x, int y, uint16_t c, Align a = TL, int size = 1);
  static int textWidth(const char* s, int size = 1);

private:
  uint16_t* buf_ = nullptr;
  int w_, h_;
};
