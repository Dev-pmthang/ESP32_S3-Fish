#include "aquarium.hpp"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "esp_random.h"

namespace aqua {

// ------------------------------------------------------------ helpers
static inline float frand(float a, float b) {
  return a + (b - a) * (esp_random() * (1.0f / 4294967295.0f));
}
static inline uint8_t clamp8(float v) { return v < 0 ? 0 : (v > 255 ? 255 : (uint8_t)v); }
static inline uint16_t rgb(float r, float g, float b) {
  return Gfx::rgb(clamp8(r), clamp8(g), clamp8(b));
}
static inline uint32_t hash32(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}

struct Neon { uint8_t r, g, b; };
static const Neon PALETTE[] = {
  {0, 255, 240},  {255, 40, 200}, {255, 230, 0},  {120, 255, 60},
  {255, 120, 20}, {170, 90, 255}, {60, 160, 255}, {255, 60, 90},
};
constexpr int NPAL = sizeof(PALETTE) / sizeof(PALETTE[0]);

constexpr float X_MIN = 14, X_MAX = W - 14;
constexpr float Y_MIN = HUD_H + 14, Y_MAX = H - 26;
constexpr float PI_F  = 3.14159265f;

// Hình dạng cá (toạ độ cục bộ, mũi cá ở +x, đơn vị = size)
static const float BODY[][2] = {
  {1.00f, 0.00f}, {0.62f, -0.36f}, {0.15f, -0.48f}, {-0.35f, -0.36f}, {-0.72f, -0.10f},
  {-0.72f, 0.10f}, {-0.35f, 0.36f}, {0.15f, 0.48f}, {0.62f, 0.36f},
};
constexpr int NBODY = sizeof(BODY) / sizeof(BODY[0]);

// ------------------------------------------------------------ setup
void Aquarium::begin() {
  // Nền gradient + scanline + quầng sáng chân trời
  for (int y = 0; y < H; ++y) {
    float r, g, b;
    if (y < FLOOR_Y) {
      float t = (float)y / FLOOR_Y;
      r = 30 * t;  g = 22 - 16 * t;  b = 42 + 12 * t;
      int dh = FLOOR_Y - y;
      if (dh < 10) { float k = (10 - dh) / 10.0f; r += 70 * k * k; b += 40 * k * k; }
    } else {
      float t = (float)(y - FLOOR_Y) / (H - FLOOR_Y);
      r = 18 - 10 * t;  g = 0;  b = 30 - 14 * t;
    }
    if (y % 3 == 0) { r *= 0.65f; g *= 0.65f; b *= 0.65f; }
    bg_[y] = rgb(r, g, b);
  }

  // Thành phố cyber chìm dưới đáy
  nBldg_ = 0;
  for (int x = -4; x < W && nBldg_ < MAX_BLDG;) {
    Bldg& b = bldg_[nBldg_++];
    b.x = x;
    b.w = (int16_t)frand(10, 24);
    float mid = 1.0f - fabsf((x + b.w * 0.5f) - W * 0.5f) / (W * 0.5f);
    b.h = (int16_t)frand(8, 18 + 26 * mid);
    b.seed = (uint16_t)esp_random();
    x += b.w + (int)frand(1, 4);
  }

  // Rong biển neon
  static const int16_t WX[MAX_WEEDS] = {16, 40, 96, 150, 186, 226};
  for (int i = 0; i < MAX_WEEDS; ++i) {
    Weed& w = weed_[i];
    w.x = WX[i] + (int16_t)frand(-4, 4);
    w.segs = 7;
    w.h = frand(32, 62);
    w.phase = frand(0, 6.28f);
    const Neon& n = (i % 3 == 1) ? PALETTE[1] : (i % 3 == 2 ? PALETTE[0] : PALETTE[3]);
    w.col  = rgb(n.r * 0.85f, n.g * 0.85f, n.b * 0.85f);
    w.dark = rgb(n.r * 0.22f, n.g * 0.22f, n.b * 0.22f);
  }

  for (int i = 0; i < MAX_FISH; ++i) spawnFish(fish_[i], i);
  for (auto& b : bub_)  b.alive = false;
  for (auto& f : food_) f.alive = false;
  for (auto& p : pl_) {
    p.x = frand(0, W); p.y = frand(HUD_H, FLOOR_Y);
    p.vx = frand(-3, 3); p.vy = frand(-2, 2);
    p.seed = (uint8_t)esp_random();
  }
  for (auto& r : rain_) {
    r.x = (float)((int)frand(0, W / 4) * 4);
    r.y = frand(-100, FLOOR_Y);
    r.vy = frand(20, 55);
    r.len = (uint8_t)frand(5, 12);
  }
}

void Aquarium::spawnFish(Fish& f, int idx) {
  const Neon& n = PALETTE[idx % NPAL];
  f.size  = (idx == 0) ? 15.0f : frand(7, 12);
  f.speed = frand(24, 40) - f.size * 0.6f;
  f.x = frand(40, W - 40);
  f.y = frand(Y_MIN + 10, Y_MAX - 20);
  f.vx = frand(-10, 10);
  f.vy = 0;
  f.hx = f.vx >= 0 ? 1 : -1;
  f.hy = 0;
  f.phase = frand(0, 6.28f);
  f.fedAt = 0;
  f.col  = rgb(n.r, n.g, n.b);
  f.dark = rgb(n.r * 0.20f, n.g * 0.20f, n.b * 0.20f);
  f.glow = rgb(n.r * 0.35f, n.g * 0.35f, n.b * 0.35f);
  newTarget(f, 0);
}

void Aquarium::newTarget(Fish& f, uint32_t now) {
  f.tx = frand(X_MIN + 10, X_MAX - 10);
  f.ty = frand(Y_MIN + 6, Y_MAX - 10);
  f.retargetAt = now + (uint32_t)frand(3000, 9000);
}

// ------------------------------------------------------------ actions
void Aquarium::feed(uint32_t now, int count) {
  float cx = frand(50, W - 50);
  for (int k = 0; k < count; ++k) {
    for (auto& f : food_) {
      if (f.alive) continue;
      f.alive = true;
      f.x = cx + frand(-18, 18);
      f.y = HUD_H + 2 - frand(0, 25);
      f.vy = frand(10, 17);
      f.restY = frand(FLOOR_Y + 12, H - 6);
      f.born = now;
      break;
    }
  }
  fedAt_ = now;
}

void Aquarium::spawnBubble(float x, float y, float r) {
  for (auto& b : bub_) {
    if (b.alive) continue;
    b.alive = true;
    b.x0 = b.x = x; b.y = y; b.r = r;
    b.vy = -frand(18, 34) - r * 2;
    b.wob = frand(0, 6.28f);
    return;
  }
}

int Aquarium::nearestFood(float x, float y) const {
  int best = -1; float bd = 1e9f;
  for (int i = 0; i < MAX_FOOD; ++i) {
    if (!food_[i].alive || food_[i].y < HUD_H) continue;
    float dx = food_[i].x - x, dy = food_[i].y - y, d = dx * dx + dy * dy;
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

// ------------------------------------------------------------ update
void Aquarium::updateFish(int i, float dt, uint32_t now) {
  Fish& f = fish_[i];
  float maxSpd = f.speed, tx = f.tx, ty = f.ty;

  int fi = nearestFood(f.x, f.y);
  bool chasing = fi >= 0;
  if (chasing) {
    tx = food_[fi].x; ty = food_[fi].y; maxSpd *= 1.7f;
  } else if (now >= f.retargetAt ||
             (tx - f.x) * (tx - f.x) + (ty - f.y) * (ty - f.y) < 64) {
    newTarget(f, now);
    tx = f.tx; ty = f.ty;
  }

  // Lái về mục tiêu (steering)
  float dx = tx - f.x, dy = ty - f.y;
  float d = sqrtf(dx * dx + dy * dy) + 1e-3f;
  float want = maxSpd;
  if (!chasing && d < 30) want *= d / 30 + 0.2f;
  float sx = dx / d * want - f.vx, sy = dy / d * want - f.vy;
  float acc = (chasing ? 90.0f : 40.0f) * dt;
  float sl = sqrtf(sx * sx + sy * sy);
  if (sl > acc) { sx *= acc / sl; sy *= acc / sl; }
  f.vx += sx; f.vy += sy;

  // Tách đàn - tránh chồng lên nhau
  for (int j = 0; j < MAX_FISH; ++j) {
    if (j == i) continue;
    const Fish& o = fish_[j];
    float ex = f.x - o.x, ey = f.y - o.y, r = (f.size + o.size) * 1.1f;
    float dd2 = ex * ex + ey * ey;
    if (dd2 < r * r && dd2 > 0.01f) {
      float dd = sqrtf(dd2), push = (r - dd) / r * 70.0f * dt;
      f.vx += ex / dd * push; f.vy += ey / dd * push;
    }
  }

  f.x += f.vx * dt; f.y += f.vy * dt;
  if (f.x < X_MIN) { f.x = X_MIN; f.vx = fabsf(f.vx); }
  if (f.x > X_MAX) { f.x = X_MAX; f.vx = -fabsf(f.vx); }
  if (f.y < Y_MIN) { f.y = Y_MIN; f.vy = fabsf(f.vy); }
  if (f.y > Y_MAX) { f.y = Y_MAX; f.vy = -fabsf(f.vy); }

  // Hướng đầu cá xoay mượt theo vận tốc
  float sp = sqrtf(f.vx * f.vx + f.vy * f.vy);
  if (sp > 2) {
    float nx = f.vx / sp, ny = f.vy / sp;
    if (ny > 0.7f) ny = 0.7f; else if (ny < -0.7f) ny = -0.7f;
    float k = dt * 5; if (k > 1) k = 1;
    f.hx += (nx - f.hx) * k; f.hy += (ny - f.hy) * k;
    float hl = sqrtf(f.hx * f.hx + f.hy * f.hy);
    if (hl > 0.01f) { f.hx /= hl; f.hy /= hl; }
  }
  f.phase += dt * (5.0f + sp * 0.25f);

  // Ăn mồi
  if (chasing && d < f.size * 0.8f) {
    food_[fi].alive = false;
    f.fedAt = now;
    spawnBubble(f.x + f.hx * f.size, f.y - 2, 1.5f);
  }
  // Thỉnh thoảng nhả bong bóng
  if ((esp_random() % 1000) < 3) spawnBubble(f.x + f.hx * f.size, f.y, frand(1, 2.2f));
}

void Aquarium::update(float dt, uint32_t now) {
  for (int i = 0; i < MAX_FISH; ++i) updateFish(i, dt, now);

  // Máy sủi bọt
  bubbleTimer_ -= dt;
  if (bubbleTimer_ <= 0) {
    spawnBubble(206 + frand(-2, 2), H - 6, frand(1.5f, 3.5f));
    bubbleTimer_ = frand(0.08f, 0.35f);
  }
  for (auto& b : bub_) {
    if (!b.alive) continue;
    b.y += b.vy * dt;
    b.wob += dt * 4;
    b.x = b.x0 + sinf(b.wob) * (1 + b.r * 0.6f);
    if (b.y < HUD_H + 3) b.alive = false;
  }

  for (int k = 0; k < MAX_FOOD; ++k) {
    Food& f = food_[k];
    if (!f.alive) continue;
    if (f.y < f.restY) {
      f.y += f.vy * dt;
      f.x += sinf(now * 0.003f + k) * 4 * dt;
    }
    if (now - f.born > 25000) f.alive = false;
  }

  for (auto& p : pl_) {
    p.x += p.vx * dt; p.y += p.vy * dt;
    if (p.x < 0) p.x += W; else if (p.x >= W) p.x -= W;
    if (p.y < HUD_H) p.y = FLOOR_Y - 1; else if (p.y >= FLOOR_Y) p.y = HUD_H;
  }

  for (auto& r : rain_) {
    r.y += r.vy * dt;
    if (r.y - r.len * 3 > FLOOR_Y) {
      r.x = (float)((int)frand(0, W / 4) * 4);
      r.y = frand(-60, 0);
      r.vy = frand(20, 55);
      r.len = (uint8_t)frand(5, 12);
    }
  }

#if AUTO_FEED_MS > 0
  if (now > AUTO_FEED_MS && now - fedAt_ > AUTO_FEED_MS) feed(now, 6);
#endif
}

// ------------------------------------------------------------ draw
void Aquarium::drawBackground(uint32_t now) {
  uint16_t* fb = g_.buffer();
  for (int y = 0; y < H; ++y) {
    uint16_t c = bg_[y], *p = fb + y * W;
    for (int x = 0; x < W; ++x) p[x] = c;
  }

  // Mưa dữ liệu (data rain) mờ phía sau
  for (const auto& r : rain_) {
    for (int k = 0; k < r.len; ++k) {
      int y = (int)r.y - k * 3;
      if (y < HUD_H || y >= FLOOR_Y) continue;
      float t = 1.0f - (float)k / r.len;
      uint16_t col = (k == 0) ? rgb(120, 255, 200) : rgb(0, 70 * t + 10, 50 * t + 10);
      if (hash32((uint32_t)r.x * 977 + y + (now / 120)) & 1) g_.hline((int)r.x, y, 2, col);
      else g_.pixel((int)r.x, y, col);
    }
  }
}

void Aquarium::drawSkyline(uint32_t now) {
  const uint16_t body = rgb(10, 6, 28), edge = rgb(0, 110, 130), side = rgb(25, 12, 60);
  const uint16_t winY = rgb(170, 140, 30), winC = rgb(0, 140, 160), red = rgb(255, 30, 60);
  for (int i = 0; i < nBldg_; ++i) {
    const Bldg& b = bldg_[i];
    int top = FLOOR_Y - b.h;
    g_.fillRect(b.x, top, b.w, b.h, body);
    g_.hline(b.x, top, b.w, edge);
    g_.vline(b.x, top, b.h, side);
    for (int wy = top + 3; wy < FLOOR_Y - 2; wy += 4) {
      for (int wx = b.x + 2; wx < b.x + b.w - 2; wx += 3) {
        uint32_t hv = hash32(b.seed * 7919u + wx * 31u + wy * 131u);
        if ((hv & 7) != 0) continue;
        if (((hv >> 8) & 15) == 0 && ((now / 700 + hv) & 1)) continue;  // cửa sổ nhấp nháy
        g_.pixel(wx, wy, (hv & 0x100) ? winY : winC);
      }
    }
    if ((b.seed & 3) == 0 && b.h > 20) {
      int ax = b.x + b.w / 2;
      g_.vline(ax, top - 6, 6, edge);
      if ((now / 500 + i) & 1) g_.pixel(ax, top - 7, red);
    }
  }
}

void Aquarium::drawFloor(uint32_t now) {
  const uint16_t gridC = rgb(150, 0, 130), gridFar = rgb(70, 0, 70);
  const int cx = W / 2;
  for (int i = -12; i <= 12; ++i) g_.line(cx + i * 7, FLOOR_Y, cx + i * 34, H - 1, gridFar);
  float scroll = fmodf(now * 0.00025f, 1.0f);
  for (int k = 0; k < 8; ++k) {
    float t = (k + scroll) / 8.0f; t *= t;
    int y = FLOOR_Y + (int)(t * (H - FLOOR_Y));
    g_.hline(0, y, W, t < 0.12f ? gridFar : gridC);
  }
  g_.hline(0, FLOOR_Y, W, rgb(255, 70, 230));

  // Máy sủi bọt
  g_.fillRect(200, H - 6, 13, 6, rgb(20, 20, 40));
  g_.rect(200, H - 6, 13, 6, rgb(0, 200, 255));
}

void Aquarium::drawWeed(const Weed& w, float t) {
  float px[10], py[10];
  float x = w.x, y = H - 2, ang = -PI_F / 2, seg = w.h / w.segs;
  px[0] = x; py[0] = y;
  for (int i = 0; i < w.segs; ++i) {
    ang += sinf(t * 1.3f + w.phase - i * 0.5f) * 0.09f;
    x += cosf(ang) * seg; y += sinf(ang) * seg;
    px[i + 1] = x; py[i + 1] = y;
  }
  for (int i = 0; i < w.segs; ++i) {
    float r = (w.segs - i) * 0.35f + 1.2f;
    g_.wideLine(px[i], py[i], px[i + 1], py[i + 1], r, w.dark);
  }
  for (int i = 0; i < w.segs; ++i)
    g_.line((int)px[i], (int)py[i], (int)px[i + 1], (int)py[i + 1], w.col);
  g_.pixel((int)px[w.segs], (int)py[w.segs], Gfx::WHITE);
}

void Aquarium::drawFish(const Fish& f, uint32_t now) {
  const float s = f.size, cs = f.hx, sn = f.hy;
  const float wag = sinf(f.phase);
  const float mirror = (cs < 0) ? -1.0f : 1.0f;  // giữ vây lưng hướng lên

  auto T = [&](float lx, float ly, int& ox, int& oy, float scale = 1.0f) {
    if (lx < 0) ly += wag * 0.18f * lx * lx;        // thân uốn theo nhịp đuôi
    ly *= mirror;
    float X = lx * s * scale, Y = ly * s * scale;
    ox = (int)lroundf(f.x + X * cs - Y * sn);
    oy = (int)lroundf(f.y + X * sn + Y * cs);
  };

  int bx[NBODY], by[NBODY], gx[NBODY], gy[NBODY];
  for (int i = 0; i < NBODY; ++i) {
    T(BODY[i][0], BODY[i][1], bx[i], by[i]);
    T(BODY[i][0], BODY[i][1], gx[i], gy[i], 1.18f);
  }
  int ccx, ccy; T(0.05f, 0, ccx, ccy);

  // Đuôi
  float tw = wag * 0.30f;
  int tbx, tby, t1x, t1y, t2x, t2y, tnx, tny;
  T(-0.70f, 0, tbx, tby);
  T(-1.22f, -0.44f + tw, t1x, t1y);
  T(-1.05f, tw, tnx, tny);
  T(-1.22f, 0.44f + tw, t2x, t2y);

  bool fed = (now - f.fedAt) < 300;
  uint16_t ln = fed ? Gfx::WHITE : f.col;

  // Quầng sáng (glow)
  for (int i = 0; i < NBODY; ++i) {
    int j = (i + 1) % NBODY;
    g_.line(gx[i], gy[i], gx[j], gy[j], f.glow);
  }
  // Thân đặc tối
  for (int i = 0; i < NBODY; ++i) {
    int j = (i + 1) % NBODY;
    g_.fillTriangle(ccx, ccy, bx[i], by[i], bx[j], by[j], f.dark);
  }
  g_.fillTriangle(tbx, tby, t1x, t1y, tnx, tny, f.dark);
  g_.fillTriangle(tbx, tby, tnx, tny, t2x, t2y, f.dark);

  // Viền neon
  for (int i = 0; i < NBODY; ++i) {
    int j = (i + 1) % NBODY;
    g_.line(bx[i], by[i], bx[j], by[j], ln);
  }
  g_.line(tbx, tby, t1x, t1y, ln);
  g_.line(t1x, t1y, tnx, tny, ln);
  g_.line(tnx, tny, t2x, t2y, ln);
  g_.line(t2x, t2y, tbx, tby, ln);

  // Vây lưng
  int d0x, d0y, d1x, d1y, d2x, d2y;
  T(0.15f, -0.48f, d0x, d0y); T(-0.20f, -0.72f, d1x, d1y); T(-0.35f, -0.36f, d2x, d2y);
  g_.line(d0x, d0y, d1x, d1y, f.glow);
  g_.line(d1x, d1y, d2x, d2y, f.glow);

  // Mạch điện chạy dọc thân + xung dữ liệu
  int l0x, l0y, l1x, l1y;
  T(0.40f, 0, l0x, l0y); T(-0.55f, 0, l1x, l1y);
  g_.line(l0x, l0y, l1x, l1y, f.glow);
  float pulse = fmodf(f.phase * 0.25f, 1.0f);
  int pdx, pdy; T(0.40f - 0.95f * pulse, 0, pdx, pdy);
  g_.pixel(pdx, pdy, Gfx::WHITE);

  // Mắt
  int ex, ey; T(0.60f, -0.12f, ex, ey);
  g_.fillCircle(ex, ey, s > 10 ? 2 : 1, Gfx::WHITE);
  g_.pixel(ex, ey, Gfx::BLACK);
}

void Aquarium::drawHud(uint32_t now) {
  const uint16_t cyan = rgb(0, 255, 230), mag = rgb(255, 60, 220), dim = rgb(0, 90, 100);
  const uint16_t yel = rgb(255, 230, 0);

  g_.fillRect(0, 0, W, HUD_H, rgb(0, 6, 16));
  g_.hline(0, HUD_H, W, cyan);
  g_.hline(0, HUD_H + 1, W, dim);

  g_.text("CYBER//AQUA", 4, 4, cyan);
  if ((now / 500) & 1) g_.fillRect(4 + 11 * 6 + 1, 4, 5, 8, cyan);

  char buf[24];
  float temp = 26.0f + sinf(now / 47000.0f) * 0.6f + sinf(now / 7300.0f) * 0.1f;
  snprintf(buf, sizeof(buf), "%.1fC", temp);
  g_.text(buf, 160, 4, yel, Gfx::TC);

  snprintf(buf, sizeof(buf), "%2dFPS", (int)(fps_ + 0.5f));
  g_.text(buf, W - 4, 4, mag, Gfx::TR);

  // Dòng trạng thái dưới đáy
  int foodN = 0;
  for (const auto& f : food_) foodN += f.alive;
  snprintf(buf, sizeof(buf), "FISH:%02d FOOD:%02d", MAX_FISH, foodN);
  g_.text(buf, 4, H - 2, cyan, Gfx::BL);

  unsigned long sec = now / 1000;
  snprintf(buf, sizeof(buf), "T+%02lu:%02lu:%02lu", sec / 3600, sec / 60 % 60, sec % 60);
  g_.text(buf, W - 4, H - 2, mag, Gfx::BR);

  // Góc khung HUD
  const int t = HUD_H + 4, L = 10;
  g_.hline(2, t, L, dim);         g_.vline(2, t, L, dim);
  g_.hline(W - 2 - L, t, L, dim); g_.vline(W - 3, t, L, dim);

  if (now - fedAt_ < 1600 && ((now / 150) & 1)) g_.text(">> FEEDING <<", W / 2, HUD_H + 6, yel, Gfx::TC);
}

void Aquarium::applyGlitch(uint32_t now) {
  if (now >= nextGlitch_) {
    glitchUntil_ = now + (uint32_t)frand(80, 240);
    nextGlitch_  = now + (uint32_t)frand(5000, 14000);
  }
  if (now >= glitchUntil_) return;

  uint16_t* fb = g_.buffer();
  static uint16_t tmp[W];
  int bands = 2 + esp_random() % 3;
  for (int b = 0; b < bands; ++b) {
    int y0 = esp_random() % (H - 12);
    int h  = 2 + esp_random() % 8;
    int sh = (int)(esp_random() % 25) - 12;
    for (int y = y0; y < y0 + h; ++y) {
      uint16_t* row = fb + y * W;
      for (int x = 0; x < W; ++x) tmp[(x + sh + W) % W] = row[x];
      memcpy(row, tmp, sizeof(tmp));
    }
  }
}

void Aquarium::draw(uint32_t now) {
  const float t = now * 0.001f;

  drawBackground(now);
  drawSkyline(now);
  drawFloor(now);

  for (const auto& p : pl_) {
    uint8_t tw = (uint8_t)(hash32(p.seed + now / 90) & 0xFF);
    if (tw < 40) continue;
    g_.pixel((int)p.x, (int)p.y, rgb(tw * 0.3f, tw * 0.8f, tw));
  }

  for (int i = 0; i < MAX_WEEDS; ++i) drawWeed(weed_[i], t);

  const uint16_t foodC = rgb(255, 170, 0), foodHi = rgb(255, 255, 150);
  for (const auto& f : food_) {
    if (!f.alive || f.y < HUD_H + 2) continue;
    g_.fillRect((int)f.x - 1, (int)f.y - 1, 3, 3, foodC);
    g_.pixel((int)f.x, (int)f.y, foodHi);
  }

  // Vẽ cá nhỏ trước, cá lớn (index 0) sau cùng
  for (int i = MAX_FISH - 1; i >= 0; --i) drawFish(fish_[i], now);

  const uint16_t bubC = rgb(120, 230, 255);
  for (const auto& b : bub_) {
    if (!b.alive) continue;
    g_.circle((int)b.x, (int)b.y, (int)(b.r + 0.5f), bubC);
    g_.pixel((int)b.x - 1, (int)b.y - 1, Gfx::WHITE);
  }

  if (hud_) drawHud(now);
  applyGlitch(now);
}

} // namespace aqua
