#pragma once
#include <stdint.h>
#include "board_config.h"
#include "gfx.h"

// Cảnh hệ mặt trời: Mặt Trời + 8 hành tinh quay trên mặt phẳng quỹ đạo nghiêng (nhìn 3D),
// hành tinh là khối cầu tô bóng theo hướng nắng, có vành đai Sao Thổ, Mặt Trăng,
// vành đai tiểu hành tinh và sao chổi. Nền đen.
namespace solar {

constexpr int W = LCD_H_RES;
constexpr int H = LCD_V_RES;

constexpr int N_PLANET = 8;
constexpr int N_BODY   = N_PLANET + 2;   // + Mặt Trăng + Mặt Trời
constexpr int N_AST    = 64;
constexpr int N_STAR   = 34;

struct Body { float r, period, th, R, spin, x, y, z, Rs; };
struct Ast  { float r, th, w, lum; };
struct Star { float x, y, ph, lum; };

class System {
public:
  explicit System(Gfx& g) : g_(g) {}
  void begin();
  void update(float dt);
  // rs < 0: vẽ cả khung; rs = 0/1: chỉ vẽ hàng chẵn/lẻ (gọi đồng thời từ hai nhân CPU)
  void draw(int rs = -1);
  void poke();                  // tua nhanh thời gian + Mặt Trời bùng sáng

private:
  void place(float X, float Yp, float h, float& sx, float& sy, float& sz) const;
  void splatAdd(float x, float y, int r, int g, int b, int rs);
  void drawSphere(const Body& b, int tex, int rs);
  void drawRing(const Body& b, bool front, int rs);
  void drawSun(int rs);

  Gfx&      g_;
  uint16_t* fb_ = nullptr;

  float t_ = 0, warp_ = 0, flash_ = 0;
  float ct_ = 0.42f, st_ = 0.9f, cr_ = 1, sr_ = 0;     // nghiêng và xoay của mặt phẳng quỹ đạo
  Body  b_[N_BODY];                                    // 0..7 hành tinh, 8 Mặt Trăng, 9 Mặt Trời
  int   order_[N_BODY];                                // thứ tự vẽ: xa -> gần
  Ast   ast_[N_AST];
  Star  star_[N_STAR];
  float cometM_ = 2.6f, cx_ = 0, cy_ = 0, cdist_ = 100;
};

} // namespace solar
