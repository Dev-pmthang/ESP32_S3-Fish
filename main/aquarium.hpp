#pragma once
#include <stdint.h>
#include "gfx.h"
#include "board_config.h"

namespace aqua {

constexpr int W = LCD_H_RES;
constexpr int H = LCD_V_RES;
constexpr int HUD_H   = 16;    // thanh trạng thái phía trên
constexpr int FLOOR_Y = 196;   // đường chân trời của sàn lưới neon
constexpr int SURF_Y  = HUD_H + 7;   // mực nước (mặt nước gợn sóng quanh hàng này)

constexpr int MAX_FISH     = 7;
constexpr int MAX_BUBBLES  = 40;
constexpr int MAX_FOOD     = 24;
constexpr int MAX_PLANKTON = 36;
constexpr int MAX_RAIN     = 10;
constexpr int MAX_WEEDS    = 6;
constexpr int MAX_BLDG     = 20;

struct Fish {
  float x, y, vx, vy;
  float tx, ty;          // điểm đến hiện tại
  float hx, hy;          // hướng đầu cá (vector đơn vị)
  float size, speed, phase;
  uint32_t retargetAt, fedAt;
  uint16_t col, dark, glow;
};

struct Bubble   { float x0, x, y, r, vy, wob; bool alive; };
struct Food     { float x, y, vy, restY; uint32_t born; bool alive; };
struct Plankton { float x, y, vx, vy; uint8_t seed; };
struct Rain     { float x, y, vy; uint8_t len; };
struct Weed     { int16_t x; uint8_t segs; float h, phase; uint16_t col, dark; };
struct Bldg     { int16_t x, w, h; uint16_t seed; };
struct Jelly    { float x, y, vx, vy, phase, wander; bool rising; };
struct Seahorse { float x, y, vx, vy, tx, ty, face, phase; uint32_t retargetAt; };

class Aquarium {
public:
  explicit Aquarium(Gfx& g) : g_(g) {}
  void begin();
  void update(float dt, uint32_t now);
  void draw(uint32_t now);

  void feed(uint32_t now, int count = 8);
  void toggleHud()      { hud_ = !hud_; }
  void setFps(float f)  { fps_ = f; }

private:
  void spawnFish(Fish& f, int idx);
  void newTarget(Fish& f, uint32_t now);
  void updateFish(int i, float dt, uint32_t now);
  int  nearestFood(float x, float y) const;
  void spawnBubble(float x, float y, float r);
  void updateJelly(float dt);
  void updateSeahorse(float dt, uint32_t now);

  void drawBackground(uint32_t now);
  void drawSkyline(uint32_t now);
  void drawFloor(uint32_t now);
  void drawWeed(const Weed& w, float t);
  void drawFish(const Fish& f, uint32_t now);
  void drawLightRays(float t);
  void drawCaustics(float t);
  void drawJelly(float t);
  void drawSeahorse(float t);
  void applyRefraction(float t);
  void drawSurface(float t);
  void drawHud(uint32_t now);
  void applyGlitch(uint32_t now);

  Gfx& g_;
  uint16_t bg_[H];

  Fish     fish_[MAX_FISH];
  Bubble   bub_[MAX_BUBBLES];
  Food     food_[MAX_FOOD];
  Plankton pl_[MAX_PLANKTON];
  Rain     rain_[MAX_RAIN];
  Weed     weed_[MAX_WEEDS];
  Bldg     bldg_[MAX_BLDG];
  Jelly    jf_;
  Seahorse sh_;
  int8_t   sinT_[256];
  uint8_t  fall_[H];
  int      nBldg_ = 0;

  float    bubbleTimer_ = 0;
  uint32_t fedAt_ = 0;
  uint32_t nextGlitch_ = 4000, glitchUntil_ = 0;
  float    fps_ = 0;
  bool     hud_ = true;
};

} // namespace aqua
