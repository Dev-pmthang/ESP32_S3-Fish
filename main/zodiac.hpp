#pragma once
#include <stdint.h>
#include "board_config.h"
#include "gfx.h"

// Cảnh 12 cung hoàng đạo: mỗi cung hiện linh vật, tên, khoảng ngày và chòm sao như biển đèn neon
// (bật chập chờn rồi sáng đều), tự chuyển cung sau vài giây.
// Ảnh cường độ sáng nằm trong zodiac_art.bin (tạo bằng tools/make_zodiac_art.py).
namespace zodiac {

constexpr int W = LCD_H_RES;
constexpr int H = LCD_V_RES;

constexpr int N_SIGN = 12;
constexpr int MW = 128, MH = 128;      // linh vật
constexpr int NW = 208, NH = 36;       // tên cung
constexpr int DW = 208, DH = 24;       // khoảng ngày
constexpr int SIGN_BYTES = MW * MH + NW * NH + DW * DH;
constexpr float SHOW_S = 8.0f;         // thời gian hiện mỗi cung

class Zodiac {
public:
  explicit Zodiac(Gfx& g) : g_(g) {}
  void begin(const uint8_t* art);       // art: N_SIGN * SIGN_BYTES byte
  void update(float dt);
  // rs < 0: vẽ cả khung; rs = 0/1: chỉ vẽ hàng chẵn/lẻ (gọi đồng thời từ hai nhân CPU)
  void draw(int rs = -1);
  void poke();                          // sang cung kế tiếp

private:
  void blit(const uint8_t* src, int w, int h, int x0, float yf, const uint8_t* col, float bright, int rs);
  void splatAdd(float x, float y, int r, int g, int b, int rs);
  float power(float on, float len, int salt) const;

  Gfx&           g_;
  uint16_t*      fb_ = nullptr;
  const uint8_t* art_ = nullptr;
  float t_ = 0, st_ = 0;                // thời gian chung, thời gian của cung đang hiện
  int   sign_ = 0;
};

} // namespace zodiac
