#pragma once
#include <stdint.h>
#include "board_config.h"
#include "gfx.h"

// Cảnh sứa biển: một con sứa bơi giữa đại dương, vẽ từng điểm ảnh có khử răng cưa
// và dither, pha màu cộng sáng trực tiếp trên framebuffer RGB565.
namespace jelly {

constexpr int W = LCD_H_RES;
constexpr int H = LCD_V_RES;

constexpr int N_TENT     = 14;   // xúc tu mảnh quanh vành chuông
constexpr int N_ARM      = 4;    // tay miệng dạng dải xếp nếp
constexpr int MAX_NODES  = 12;
constexpr int TENT_NODES = 12;
constexpr int ARM_NODES  = 10;
constexpr int N_SNOW     = 72;   // "tuyết biển" trôi lơ lửng
constexpr int N_RAY      = 4;    // tia nắng xuyên từ mặt nước
constexpr int NS         = 64;   // số lát cắt biên dạng chuông

struct Chain {
  float x[MAX_NODES], y[MAX_NODES], vx[MAX_NODES], vy[MAX_NODES];
  float seg, seed;
};
struct Snow { float x, y, z, ph; };
struct Ray  { float x0, slope, w0, amp, freq, ph; };

class Jellyfish {
public:
  explicit Jellyfish(Gfx& g) : g_(g) {}
  void begin();
  void update(float dt);
  // rs < 0: vẽ cả khung; rs = 0/1: chỉ vẽ hàng chẵn/lẻ (gọi đồng thời từ hai nhân CPU)
  void draw(int rs = -1);
  void poke();                       // giật mình: co bóp mạnh + loé sáng

private:
  void buildBell();
  void buildFrame();
  void tentAnchor(int j, float& x, float& y, float& depth) const;
  void armAnchor(int k, float& x, float& y) const;
  void simChain(Chain& c, int n, float ax, float ay, float dt, float drag, float grav, float restX,
                float restY, float stiff, float wave);

  void drawBackground(int rs);
  void drawRays(int rs);
  void drawSnow(bool nearLayer, int rs);
  void drawTentacle(const Chain& c, float depth, int idx, int rs);
  void drawArm(const Chain& c, int idx, int rs);
  void drawBell(int rs);
  void drawHalo(int rs);

  void addPx(int x, int y, int r, int g, int b, int rs);
  void lightPx(int x, int y, int r, int g, int b, int rs);
  void splatAdd(float x, float y, int r, int g, int b, int rs);

  Gfx&      g_;
  uint16_t* fb_ = nullptr;

  // Nền: màu 8 bit theo hàng + mẫu dither 4 pha
  uint8_t  bgR_[H], bgG_[H], bgB_[H];
  uint16_t bgPat_[H][4];
  float    rayFade_[H];

  // Trạng thái con sứa (toạ độ thế giới, camera bám theo)
  float t_ = 0;
  float px_ = 0, py_ = 0, vx_ = 0, vy_ = 0;
  float camX_ = 0, camY_ = 0;
  float theta_ = 0, rot_ = 0;
  float pt_ = 0, period_ = 3.6f, rest_ = 0, boost_ = 1;
  int   pulsesLeft_ = 4;
  bool  resting_ = false;
  float c_ = 0, cPrev_ = 0, dcdt_ = 0, flash_ = 0;

  // Hệ trục thân: d = từ đỉnh chuông xuống vành, r = sang phải
  float dX_ = 0, dY_ = 1, rX_ = 1, rY_ = 0;

  // Biên dạng chuông theo lát cắt
  float Rt_[NS + 1], invRt_[NS + 1], Rit_[NS + 1], invRit_[NS + 1], nrm_[NS + 1];
  float Hb_ = 52, Rm_ = 58, vmax_ = 64, vstep_ = 1;
  float apexX_ = 0, apexY_ = 0, mX_ = 0, mY_ = 0;

  Chain tent_[N_TENT];
  Chain arm_[N_ARM];
  Snow  snow_[N_SNOW];
  Ray   ray_[N_RAY];
};

} // namespace jelly
