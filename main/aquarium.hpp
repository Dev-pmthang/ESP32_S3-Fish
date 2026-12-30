#pragma once
#include <stdint.h>
#include "gfx.h"
#include "board_config.h"

namespace aqua {

constexpr int W = LCD_H_RES;
constexpr int H = LCD_V_RES;
constexpr int HUD_H   = 0;     // mép trên vùng nước (không còn thanh trạng thái)
constexpr int FLOOR_Y = 204;   // mép trên của đáy cát
constexpr int SURF_Y  = HUD_H + 7;   // mực nước (mặt nước gợn sóng quanh hàng này)

constexpr int MAX_FISH     = 7;
constexpr int MAX_BUBBLES  = 40;
constexpr int MAX_FOOD     = 24;
constexpr int MAX_PLANKTON = 44;
constexpr int MAX_BRANCH   = 34;
constexpr int MAX_SNAILS   = 2;
constexpr int MAX_WEEDS    = 6;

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
// type: 0 = đốm sáng, 1 = giáp xác chân chèo (bơi giật), 2 = tảo silic tròn, 3 = trùng tia
struct Plankton { float x, y, vx, vy, hx, hy, timer; uint8_t seed, type; };
struct Branch   { int16_t x0, y0, x1, y1; uint8_t r, depth, kind; };
struct Snail    { float x, y, dir, phase, speed; };
// type: 0 = tảo bẹ lá dải, 1 = bụi cỏ biển, 2 = tảo đỏ có nhánh con
struct Weed     { int16_t x, y; uint8_t type; float h, phase; };
struct Jelly    { float x, y, vx, vy, phase, wander; bool rising; };
struct Seahorse { float x, y, vx, vy, tx, ty, face, phase; uint32_t retargetAt; };

class Aquarium {
public:
  explicit Aquarium(Gfx& g) : g_(g) {}
  void begin();
  void update(float dt, uint32_t now);
  void draw(uint32_t now);

  void feed(uint32_t now, int count = 8);

private:
  void spawnFish(Fish& f, int idx);
  void newTarget(Fish& f, uint32_t now);
  void updateFish(int i, float dt, uint32_t now);
  int  nearestFood(float x, float y) const;
  void spawnBubble(float x, float y, float r);
  void updateJelly(float dt);
  void updateSeahorse(float dt, uint32_t now);

  void drawBackground();
  void drawFloor();
  void growCoral(float x, float y, float ang, float len, int depth, int kind);
  void drawCorals(float t);
  void drawStarfish(float cx, float cy, float R, float rot, int kind);
  void drawSnail(const Snail& s);
  void drawPlankton(const Plankton& p, uint32_t now);
  void drawWeed(const Weed& w, float t);
  void drawFish(const Fish& f, uint32_t now);
  void drawLightRays(float t);
  void drawCaustics(float t);
  void drawJelly(float t);
  void drawSeahorse(float t);
  void applyRefraction(float t);
  void drawSurface(float t);

  Gfx& g_;
  uint16_t bg_[H];

  Fish     fish_[MAX_FISH];
  Bubble   bub_[MAX_BUBBLES];
  Food     food_[MAX_FOOD];
  Plankton pl_[MAX_PLANKTON];
  Weed     weed_[MAX_WEEDS];
  int8_t   dune_[W];
  Jelly    jf_;
  Seahorse sh_;
  Branch   br_[MAX_BRANCH];
  int      nBr_ = 0;
  Snail    snail_[MAX_SNAILS];
  int8_t   sinT_[256];
  uint8_t  fall_[H];

  uint32_t fedAt_ = 0;
};

} // namespace aqua
