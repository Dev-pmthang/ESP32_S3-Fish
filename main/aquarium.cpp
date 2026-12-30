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

// sin tra bảng 256 bước (sinf của libm quá chậm để gọi hàng nghìn lần mỗi khung)
#define FSIN(a) (sinT_[(int)((a) * 40.7437f) & 255] * (1.0f / 127.0f))
#define FCOS(a) FSIN((a) + 1.5708f)

struct Neon { uint8_t r, g, b; };
static const Neon PALETTE[] = {
  {0, 255, 240},  {255, 40, 200}, {255, 230, 0},  {120, 255, 60},
  {255, 120, 20}, {170, 90, 255}, {60, 160, 255}, {255, 60, 90},
};
constexpr int NPAL = sizeof(PALETTE) / sizeof(PALETTE[0]);

constexpr float X_MIN = 14, X_MAX = W - 14;
constexpr float Y_MIN = HUD_H + 20, Y_MAX = H - 26;
constexpr float PI_F  = 3.14159265f;

// Cộng sáng (additive) vào một điểm ảnh RGB565 đã đảo byte: r, b thang 5 bit, g thang 6 bit
static inline void addLight(uint16_t& px, int r5, int g6, int b5) {
  const uint16_t c = __builtin_bswap16(px);
  int r = (c >> 11) + r5, g = ((c >> 5) & 63) + g6, b = (c & 31) + b5;
  if (r > 31) r = 31;
  if (g > 63) g = 63;
  if (b > 31) b = 31;
  px = __builtin_bswap16((uint16_t)((r << 11) | (g << 5) | b));
}

// Cá ngựa: xương sống (x, y, bán kính), mặt quay về +x, y hướng xuống, đơn vị điểm ảnh ở size 1
static const float SH_SPINE[][3] = {
  {1.0f, -15.0f, 3.3f}, {-1.2f, -11.6f, 2.3f}, {-0.6f, -8.0f, 3.2f}, {1.0f, -4.0f, 4.3f},
  {1.5f, 0.0f, 4.3f},   {0.5f, 4.0f, 3.4f},    {-1.0f, 7.6f, 2.6f},  {-2.2f, 10.8f, 2.0f},
  {-2.6f, 13.8f, 1.6f}, {-1.6f, 16.4f, 1.4f},  {0.8f, 17.8f, 1.2f},  {3.2f, 17.0f, 1.1f},
  {4.2f, 14.9f, 1.0f},  {3.2f, 13.2f, 0.9f},   {1.8f, 13.8f, 0.8f},  {1.9f, 15.0f, 0.7f},
};
constexpr int SH_N = sizeof(SH_SPINE) / sizeof(SH_SPINE[0]);

// Hình dạng cá (toạ độ cục bộ, mũi cá ở +x, đơn vị = size)
static const float BODY[][2] = {
  {1.00f, 0.00f}, {0.62f, -0.36f}, {0.15f, -0.48f}, {-0.35f, -0.36f}, {-0.72f, -0.10f},
  {-0.72f, 0.10f}, {-0.35f, 0.36f}, {0.15f, 0.48f}, {0.62f, 0.36f},
};
constexpr int NBODY = sizeof(BODY) / sizeof(BODY[0]);

// ------------------------------------------------------------ setup
void Aquarium::begin() {
  // Nước: xanh ngọc sáng gần mặt nước, tối và ngả tím dần xuống đáy
  for (int y = 0; y < H; ++y) {
    float r, g, b;
    if (y < FLOOR_Y) {
      float t = (float)(y - SURF_Y) / (FLOOR_Y - SURF_Y);
      if (t < 0) t = 0;
      float u = 1.0f - t;
      r = 3 + 7 * t * t;  g = 10 + 60 * u * sqrtf(u);  b = 46 + 64 * u;
    } else {
      // Đáy cát, sáng dần về phía gần người xem
      float t = (float)(y - FLOOR_Y) / (H - FLOOR_Y);
      r = 22 + 16 * t;  g = 34 + 16 * t;  b = 50 + 12 * t;
    }
    bg_[y] = rgb(r, g, b);

    // Tia nắng yếu dần theo độ sâu
    float d = (float)(y - SURF_Y) / (FLOOR_Y - SURF_Y);
    float f = (d < 0 || d > 1) ? 0 : (1.0f - d);
    fall_[y] = (uint8_t)(255 * f * sqrtf(f));
  }
  for (int i = 0; i < 256; ++i) sinT_[i] = (int8_t)lroundf(127 * sinf(i * (2 * PI_F / 256)));

  // Sứa nhỏ và cá ngựa
  jf_.x = frand(60, W - 60); jf_.y = frand(90, 140);
  jf_.vx = jf_.vy = 0; jf_.phase = 0; jf_.wander = frand(0, 6.28f); jf_.rising = true;
  sh_.x = frand(40, W - 40); sh_.y = frand(110, 160);
  sh_.vx = sh_.vy = 0; sh_.tx = sh_.x; sh_.ty = sh_.y;
  sh_.face = 1; sh_.phase = frand(0, 6.28f); sh_.retargetAt = 0;

  // Mép cồn cát nhấp nhô (số hàng nhô lên trên FLOOR_Y)
  for (int x = 0; x < W; ++x)
    dune_[x] = (int8_t)lroundf(3.0f * sinf(x * 0.045f + 0.6f) + 1.6f * sinf(x * 0.13f + 2.0f) + 5.0f);

  // Rong biển: tảo bẹ, cỏ biển và tảo đỏ, mỗi bụi một kiểu và một độ sâu trên cát
  static const int16_t WD[MAX_WEEDS][4] = {   // x, y gốc, kiểu, chiều cao
    {20, 232, 0, 66}, {46, 224, 1, 26}, {106, 229, 2, 44}, {150, 236, 1, 20}, {172, 222, 0, 52}, {222, 230, 1, 30},
  };
  for (int i = 0; i < MAX_WEEDS; ++i) {
    Weed& w = weed_[i];
    w.x = WD[i][0]; w.y = WD[i][1]; w.type = (uint8_t)WD[i][2];
    w.h = WD[i][3] * frand(0.92f, 1.08f);
    w.phase = frand(0, 6.28f);
  }

  for (int i = 0; i < MAX_FISH; ++i) spawnFish(fish_[i], i);
  for (auto& b : bub_)  b.alive = false;
  for (auto& f : food_) f.alive = false;
  int pi = 0;
  for (auto& p : pl_) {
    p.x = frand(0, W); p.y = frand(SURF_Y + 6, FLOOR_Y - 6);
    p.vx = frand(-3, 3); p.vy = frand(-2, 2);
    p.hx = p.hy = 0; p.timer = frand(0, 2);
    p.seed = (uint8_t)esp_random();
    p.type = pi < 18 ? 0 : (pi < 28 ? 1 : (pi < 36 ? 2 : 3));
    ++pi;
  }

  // San hô cành: một cây đỏ lớn và một cây tím nhỏ
  nBr_ = 0;
  growCoral(62, FLOOR_Y + 10, -PI_F / 2, 13, 0, 0);
  growCoral(234, FLOOR_Y + 16, -PI_F / 2 - 0.15f, 9, 1, 1);

  // Ốc bò trên đáy cát
  snail_[0] = {70, (float)H - 5, 1, 0, 2.2f};
  snail_[1] = {176, (float)FLOOR_Y + 7, -1, 2, 1.4f};
}

// Mọc san hô cành: mỗi nhánh chẻ đôi, ngắn và mảnh dần
void Aquarium::growCoral(float x, float y, float ang, float len, int depth, int kind) {
  if (nBr_ >= MAX_BRANCH || depth > 3) return;
  float x1 = x + cosf(ang) * len, y1 = y + sinf(ang) * len;
  Branch& b = br_[nBr_++];
  b.x0 = (int16_t)lroundf(x); b.y0 = (int16_t)lroundf(y);
  b.x1 = (int16_t)lroundf(x1); b.y1 = (int16_t)lroundf(y1);
  b.r = (uint8_t)(3 - depth > 0 ? 3 - depth : 0); b.depth = (uint8_t)depth; b.kind = (uint8_t)kind;
  growCoral(x1, y1, ang - frand(0.32f, 0.62f), len * frand(0.68f, 0.82f), depth + 1, kind);
  growCoral(x1, y1, ang + frand(0.32f, 0.62f), len * frand(0.68f, 0.82f), depth + 1, kind);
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

// Sứa nhỏ: bơi lên bằng từng nhịp co chuông, tới gần mặt nước thì nghỉ và chìm dần
void Aquarium::updateJelly(float dt) {
  Jelly& j = jf_;
  const float TOP = SURF_Y + 34, BOT = FLOOR_Y - 46;
  if (j.y < TOP) j.rising = false; else if (j.y > BOT) j.rising = true;

  float before = j.phase;
  if (j.rising || before > 0.001f) j.phase += dt / 1.5f;      // nhịp đang co thì co cho hết
  if (j.phase >= 1.0f) j.phase = j.rising ? j.phase - 1.0f : 0.0f;
  if (j.phase > 0.001f && j.phase < 0.30f) j.vy -= 70 * dt;   // pha co: đẩy lên
  j.vy += 7 * dt;                                             // chìm chậm
  j.vy -= j.vy * 1.4f * dt;

  j.wander += dt * 0.23f;
  float wantVx = 7 * sinf(j.wander) + 3 * sinf(j.wander * 2.7f + 1.0f);
  if (j.x < 28) wantVx = 8; else if (j.x > W - 28) wantVx = -8;
  j.vx += (wantVx - j.vx) * dt * 0.8f;

  j.x += j.vx * dt; j.y += j.vy * dt;
  if (j.y < SURF_Y + 16) { j.y = SURF_Y + 16; if (j.vy < 0) j.vy = 0; }
}

// Cá ngựa: đứng thẳng, trôi rất chậm tới các điểm ngẫu nhiên ở nửa dưới bể
void Aquarium::updateSeahorse(float dt, uint32_t now) {
  Seahorse& s = sh_;
  float dx = s.tx - s.x, dy = s.ty - s.y;
  if (now >= s.retargetAt || dx * dx + dy * dy < 36) {
    s.tx = frand(24, W - 24);
    s.ty = frand(SURF_Y + 60, FLOOR_Y - 24);
    s.retargetAt = now + (uint32_t)frand(5000, 11000);
    dx = s.tx - s.x; dy = s.ty - s.y;
  }
  float d = sqrtf(dx * dx + dy * dy) + 1e-3f;
  float want = d < 25 ? 9.0f * d / 25 : 9.0f;
  s.vx += (dx / d * want - s.vx) * dt * 1.2f;
  s.vy += (dy / d * want * 0.7f - s.vy) * dt * 1.2f;
  s.x += s.vx * dt; s.y += s.vy * dt;

  float wantFace = s.vx > 1.2f ? 1.0f : (s.vx < -1.2f ? -1.0f : (s.face >= 0 ? 1.0f : -1.0f));
  s.face += (wantFace - s.face) * (dt * 5 > 1 ? 1 : dt * 5);
  s.phase += dt;
  if ((esp_random() % 1000) < 2) spawnBubble(s.x + s.face * 9, s.y - 14, frand(1, 1.6f));
}

void Aquarium::update(float dt, uint32_t now) {
  for (int i = 0; i < MAX_FISH; ++i) updateFish(i, dt, now);
  updateJelly(dt);
  updateSeahorse(dt, now);

  for (auto& b : bub_) {
    if (!b.alive) continue;
    b.y += b.vy * dt;
    b.wob += dt * 4;
    b.x = b.x0 + sinf(b.wob) * (1 + b.r * 0.6f);
    if (b.y < SURF_Y + 2) b.alive = false;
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

  // Phù du trôi theo dòng nước chung; giáp xác chân chèo thỉnh thoảng bơi giật một nhịp
  const float tt = now * 0.001f;
  for (auto& p : pl_) {
    float fx = 4.0f * sinf(tt * 0.31f + p.y * 0.021f), fy = 2.0f * sinf(tt * 0.23f + p.x * 0.019f);
    if (p.type == 1) {
      p.timer -= dt;
      if (p.timer <= 0) {
        float a = frand(0, 6.28f);
        p.hx = cosf(a) * 34; p.hy = sinf(a) * 34;
        p.timer = frand(0.7f, 2.6f);
      }
      p.hx -= p.hx * 4 * dt; p.hy -= p.hy * 4 * dt;
      fx += p.hx; fy += p.hy;
    }
    p.x += (p.vx + fx) * dt; p.y += (p.vy + fy) * dt;
    if (p.x < 0) p.x += W; else if (p.x >= W) p.x -= W;
    if (p.y < SURF_Y + 5) p.y = FLOOR_Y - 8; else if (p.y >= FLOOR_Y - 6) p.y = SURF_Y + 6;
  }

  for (auto& s : snail_) {
    s.phase += dt;
    float pace = 0.55f + 0.45f * sinf(s.phase * 2.4f);        // bò theo nhịp co duỗi
    s.x += s.dir * s.speed * pace * dt;
    if (s.x < 14) s.dir = 1; else if (s.x > W - 14) s.dir = -1;
    else if ((esp_random() % 20000) < 2) s.dir = -s.dir;
  }

#if AUTO_FEED_MS > 0
  if (now > AUTO_FEED_MS && now - fedAt_ > AUTO_FEED_MS) feed(now, 6);
#endif
}

// ------------------------------------------------------------ draw
void Aquarium::drawBackground() {
  uint16_t* fb = g_.buffer();
  for (int y = 0; y < H; ++y) {
    uint16_t c = bg_[y], *p = fb + y * W;
    for (int x = 0; x < W; ++x) p[x] = c;
  }
}

// Đáy cát: cồn cát nhấp nhô và các hạt sỏi li ti
void Aquarium::drawFloor() {
  const uint16_t rim = rgb(46, 62, 78), sand = rgb(22, 34, 50);
  for (int x = 0; x < W; ++x) {
    int top = FLOOR_Y - dune_[x];
    g_.vline(x, top, dune_[x], sand);
    g_.pixel(x, top, rim);
  }
  const uint16_t hi = rgb(70, 86, 96), lo = rgb(14, 24, 38);
  for (int i = 0; i < 110; ++i) {
    uint32_t hv = hash32(i * 2654435761u + 17);
    int x = hv % W, y = FLOOR_Y + 1 + (hv >> 8) % (H - FLOOR_Y - 1);
    g_.pixel(x, y, (hv >> 20) & 1 ? hi : lo);
  }
}

void Aquarium::drawWeed(const Weed& w, float t) {
  const uint32_t seed = (uint32_t)w.x * 2654435761u;
  auto hf = [&](uint32_t k) { return (hash32(seed + k) & 0xFFFF) * (1.0f / 65535.0f); };
  // Độ lệch ngang do dòng nước: gốc đứng yên, càng lên ngọn càng đưa, sóng chạy dọc thân
  auto sway = [&](float u, float tt, float ph) {
    return 5.5f * u * sqrtf(u) * FSIN(tt * 1.1f + ph - u * 2.2f + 50) + 2.0f * u * FSIN(tt * 0.37f + ph * 1.7f + 50);
  };

  if (w.type == 0) {
    // Tảo bẹ: ba lá dải, giữa rộng, ngọn nhọn, mép lượn sóng, có gân giữa
    static const uint8_t KC[3][3] = {{34, 120, 56}, {56, 160, 70}, {24, 96, 78}};
    constexpr int N = 9;
    for (int b = 0; b < 3; ++b) {
      const float hb = w.h * (0.62f + 0.38f * hf(b * 7 + 1));
      const float lean = (b - 1) * 0.22f + (hf(b * 13 + 2) - 0.5f) * 0.2f;
      const float w0 = 3.0f + 1.6f * hf(b * 5 + 3);
      float cx[N + 1], cy[N + 1], hw[N + 1];
      for (int i = 0; i <= N; ++i) {
        float u = (float)i / N;
        cx[i] = w.x + (b - 1) * 3 + lean * hb * u * sqrtf(sqrtf(u)) + sway(u, t, w.phase + b * 1.3f);
        cy[i] = w.y - u * hb;
        hw[i] = i == N ? 0 : w0 * FSIN(PI_F * (0.10f + 0.90f * u)) * (1.0f + 0.18f * FSIN(u * 13 + b * 2 + w.phase + 50));
      }
      for (int i = 0; i < N; ++i) {
        float k = 0.5f + 0.5f * i / N;                          // gốc tối, ngọn sáng
        uint16_t col = rgb(KC[b][0] * k, KC[b][1] * k, KC[b][2] * k);
        int ax = (int)lroundf(cx[i] - hw[i]), bx = (int)lroundf(cx[i] + hw[i]), y0 = (int)lroundf(cy[i]);
        int dx = (int)lroundf(cx[i + 1] - hw[i + 1]), ex = (int)lroundf(cx[i + 1] + hw[i + 1]), y1 = (int)lroundf(cy[i + 1]);
        g_.fillTriangle(ax, y0, bx, y0, ex, y1, col);
        g_.fillTriangle(ax, y0, ex, y1, dx, y1, col);
      }
      const uint16_t rib = rgb(130, 215, 120);
      for (int i = 0; i < N - 1; ++i)
        g_.line((int)lroundf(cx[i]), (int)lroundf(cy[i]), (int)lroundf(cx[i + 1]), (int)lroundf(cy[i + 1]), rib);
    }
  } else if (w.type == 1) {
    // Cỏ biển: bụi bảy lá mảnh, cao thấp khác nhau, xoè ra hai bên
    static const uint8_t GC[3][3] = {{60, 190, 110}, {40, 150, 120}, {110, 210, 90}};
    constexpr int N = 6;
    for (int b = 0; b < 7; ++b) {
      const float hb = w.h * (0.45f + 0.55f * hf(b * 3 + 1));
      const float lean = (b - 3) * 0.13f + (hf(b * 11 + 2) - 0.5f) * 0.15f;
      const uint8_t* c = GC[b % 3];
      float px = w.x + (b - 3) * 1.6f, py = w.y;
      for (int i = 1; i <= N; ++i) {
        float u = (float)i / N;
        float nx = w.x + (b - 3) * 1.6f + lean * hb * u * sqrtf(sqrtf(u)) + 0.6f * sway(u, t * 1.3f, w.phase + b * 0.9f);
        float ny = w.y - u * hb;
        float k = 0.45f + 0.55f * u;
        uint16_t col = rgb(c[0] * k, c[1] * k, c[2] * k);
        int x0 = (int)lroundf(px), y0 = (int)lroundf(py), x1 = (int)lroundf(nx), y1 = (int)lroundf(ny);
        g_.line(x0, y0, x1, y1, col);
        if (i <= 3) g_.line(x0 + 1, y0, x1 + 1, y1, col);       // nửa dưới dày hai điểm ảnh
        px = nx; py = ny;
      }
    }
  } else {
    // Tảo đỏ: hai thân mảnh, nhánh con mọc so le, đầu nhánh sáng
    const uint16_t stem = rgb(130, 45, 65), leaf = rgb(220, 75, 95), tipC = rgb(255, 175, 175);
    constexpr int N = 11;
    for (int b = 0; b < 2; ++b) {
      const float hb = w.h * (1.0f - 0.3f * b), lean = b ? 0.18f : -0.12f;
      float sx[N + 1], sy[N + 1];
      for (int i = 0; i <= N; ++i) {
        float u = (float)i / N;
        sx[i] = w.x + b * 4 + lean * hb * u * sqrtf(sqrtf(u)) + 0.8f * sway(u, t, w.phase + b * 2);
        sy[i] = w.y - u * hb;
      }
      for (int i = 0; i < N; ++i) {
        int x0 = (int)lroundf(sx[i]), y0 = (int)lroundf(sy[i]), x1 = (int)lroundf(sx[i + 1]), y1 = (int)lroundf(sy[i + 1]);
        g_.line(x0, y0, x1, y1, stem);
        if (i < 4) g_.line(x0 + 1, y0, x1 + 1, y1, stem);
      }
      for (int i = 2; i <= N; ++i) {
        float u = (float)i / N;
        float L = (6.5f * (1.0f - u) + 2.0f) * (0.8f + 0.2f * FSIN(t * 1.5f + i + 50));
        float sgn = (i & 1) ? 1.0f : -1.0f;
        float a = -PI_F / 2 + sgn * (0.95f + 0.15f * FSIN(t * 1.2f + i * 0.7f + w.phase + 50));
        int x0 = (int)lroundf(sx[i]), y0 = (int)lroundf(sy[i]);
        int x1 = (int)lroundf(sx[i] + FCOS(a + 50.2655f) * L), y1 = (int)lroundf(sy[i] + FSIN(a + 50.2655f) * L);
        g_.line(x0, y0, x1, y1, leaf);
        g_.pixel(x1, y1, tipC);
      }
    }
  }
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

// ------------------------------------------------------------ nước
// Tia nắng xiên từ mặt nước xuống, lay động chậm, cộng sáng lên nền
void Aquarium::drawLightRays(float t) {
  static uint8_t ray[W + 96];
  for (int u = 0; u < W + 96; ++u) {
    float a = FSIN(u * 0.045f + t * 0.35f + 100) + 0.6f * FSIN(u * 0.11f - t * 0.5f + 101.7f) +
              0.8f * FSIN(u * 0.023f + t * 0.17f + 104.0f);
    float v = (a - 0.45f) * 13.0f;
    ray[u] = v < 0 ? 0 : (v > 24 ? 24 : (uint8_t)v);
  }
  const int slope = (int)((0.30f + 0.07f * sinf(t * 0.21f)) * 256);   // độ xiên của tia
  uint16_t* fb = g_.buffer();
  for (int y = SURF_Y; y < FLOOR_Y; ++y) {
    const int f = fall_[y];
    if (f < 12) break;
    const uint8_t* rr = ray + 90 - (((y - SURF_Y) * slope) >> 8);
    uint16_t* p = fb + y * W;
    for (int x = 0; x < W; ++x) {
      const int v = (rr[x] * f) >> 8;
      if (v) addLight(p[x], v / 3, (v * 27) >> 4, v);
    }
  }
}

// Vân sáng (caustics) chạy trên sàn: mạng đường sáng do sóng mặt nước hội tụ ánh sáng
void Aquarium::drawCaustics(float t) {
  const int ta = (int)(t * 38), tb = (int)(t * 27), tc = (int)(t * 19);
  uint16_t* fb = g_.buffer();
  for (int y = FLOOR_Y + 1; y < H; ++y) {
    const int fy = y - FLOOR_Y;
    const int k = (256 * 14) / (fy + 5);            // phối cảnh: càng xa càng dày
    const int zs = 2600 / (fy + 5);
    const int gain = fy < 8 ? 96 + fy * 20 : 256;   // mờ dần về phía chân trời
    uint16_t* p = fb + y * W;
    for (int x = 0; x < W; x += 2) {
      const int xs = ((x - W / 2) * k) >> 8;
      int c = sinT_[(xs * 3 + zs * 2 + ta) & 255] + sinT_[(xs * 2 - zs * 3 - tb) & 255] +
              sinT_[(xs + zs * 5 + tc) & 255];
      if (c < 0) c = -c;
      int v = 22 - (c >> 2);
      if (v <= 0) continue;
      v = (v * gain) >> 8;
      const int r5 = v / 3, g6 = (v * 27) >> 4;
      addLight(p[x], r5, g6, v);
      addLight(p[x + 1], r5, g6, v);
    }
  }
}

// Khúc xạ: mỗi hàng lệch ngang vài điểm ảnh theo sóng, cả cảnh lung linh như nhìn qua nước
void Aquarium::applyRefraction(float t) {
  uint16_t* fb = g_.buffer();
  for (int y = SURF_Y + 5; y < H; ++y) {
    float d = (y - SURF_Y) * (1.0f / 40);
    float amp = d < 1 ? d : 1;                       // sát mặt nước thì lệch ít
    float f = amp * (1.4f * FSIN(y * 0.15f + t * 2.3f + 100) + 0.8f * FSIN(y * 0.062f - t * 1.4f + 100));
    int sh = (int)(f + (f < 0 ? -0.5f : 0.5f));
    if (!sh) continue;
    uint16_t* row = fb + y * W;
    if (sh > 0) {
      for (int x = W - 1; x >= sh; --x) row[x] = row[x - sh];
      for (int x = 0; x < sh; ++x) row[x] = row[sh];
    } else {
      sh = -sh;
      for (int x = 0; x < W - sh; ++x) row[x] = row[x + sh];
      for (int x = W - sh; x < W; ++x) row[x] = row[W - sh - 1];
    }
  }
}

// Mặt nước gợn sóng: phía trên là không khí tối, đường sóng sáng, bên dưới có dải sáng mờ dần
void Aquarium::drawSurface(float t) {
  const uint16_t air = rgb(1, 5, 14), crest = rgb(215, 255, 255), under = rgb(70, 200, 235);
  uint16_t* fb = g_.buffer();
  for (int x = 0; x < W; ++x) {
    float w = 1.7f * FSIN(x * 0.085f + t * 1.9f) + 1.1f * FSIN(x * 0.21f - t * 2.7f + 200) +
              0.6f * FSIN(x * 0.47f + t * 4.1f);
    int ys = SURF_Y + (int)floorf(w + 0.5f);
    for (int y = 0; y < ys; ++y) fb[y * W + x] = air;
    // Sóng dốc về phía nắng thì loé sáng hơn
    float slope = 0.1445f * FCOS(x * 0.085f + t * 1.9f) + 0.231f * FCOS(x * 0.21f - t * 2.7f + 200);
    fb[ys * W + x] = slope > 0.12f ? Gfx::WHITE : crest;
    fb[(ys + 1) * W + x] = under;
    for (int k = 0; k < 7; ++k) {
      int v = 13 - k * 2;
      addLight(fb[(ys + 2 + k) * W + x], v / 3, (v * 27) >> 4, v);
    }
  }
}

// ------------------------------------------------------------ đáy biển
void Aquarium::drawCorals(float t) {
  // San hô cành
  static const uint8_t BC[2][4][3] = {
    {{150, 30, 50}, {205, 50, 70}, {245, 80, 100}, {255, 130, 140}},
    {{80, 40, 140}, {120, 60, 190}, {160, 90, 230}, {200, 140, 255}},
  };
  for (int i = 0; i < nBr_; ++i) {
    const Branch& b = br_[i];
    const uint8_t* c = BC[b.kind][b.depth];
    uint16_t col = rgb(c[0], c[1], c[2]);
    if (b.r > 0) g_.wideLine(b.x0, b.y0, b.x1, b.y1, b.r * 0.75f + 0.4f, col);
    else g_.line(b.x0, b.y0, b.x1, b.y1, col);
    if (b.depth == 3) {                                        // polyp ở đầu nhánh, lấp lánh
      bool on = (hash32(i * 131u + (uint32_t)(t * 3)) & 7) < 2;
      g_.fillCircle(b.x1, b.y1, 1, on ? Gfx::WHITE : rgb(255, 190, 190));
    }
  }

  // San hô não: gò tròn có rãnh ngoằn ngoèo
  {
    const int cx = 128, base = FLOOR_Y + 14, rx = 17, ry = 12;
    for (int dy = 0; dy <= ry; ++dy) {
      float k = (float)dy / ry;
      int hw = (int)(rx * sqrtf(1.0f - k * k) + 0.5f);
      int y = base - dy;
      float sh = 0.55f + 0.45f * k;                            // sáng dần lên đỉnh
      uint16_t body = rgb(215 * sh, 120 * sh, 40 * sh), groove = rgb(120 * sh, 55 * sh, 20 * sh);
      for (int x = cx - hw; x <= cx + hw; ++x) {
        int w = sinT_[((x * 19) + (sinT_[(y * 23 + x * 5) & 255] >> 1)) & 255];
        g_.pixel(x, y, (w > 50 || x == cx - hw || x == cx + hw) ? groove : body);
      }
    }
  }

  // San hô ống: cụm ống đứng, miệng ống có xúc tu vẫy
  static const int8_t TUBE[5][3] = {{0, 14, 0}, {5, 21, 1}, {10, 12, 2}, {-4, 9, 3}, {14, 16, 4}};   // dx, cao, pha
  const uint16_t tb = rgb(120, 70, 190), th = rgb(175, 120, 240), tm = rgb(40, 20, 70), tip = rgb(255, 230, 120);
  for (const auto& tu : TUBE) {
    int x = 196 + tu[0], base = FLOOR_Y + 12 + (tu[2] & 1) * 3, top = base - tu[1];
    g_.fillRect(x, top, 4, tu[1], tb);
    g_.vline(x, top, tu[1], th);
    g_.hline(x - 1, top, 6, th);
    g_.hline(x, top + 1, 4, tm);
    for (int k = 0; k < 3; ++k) {
      float a = -PI_F / 2 + (k - 1) * 0.55f + 0.30f * sinf(t * 2.2f + tu[2] * 1.7f + k);
      g_.line(x + 1 + k, top - 1, x + 1 + k + (int)lroundf(cosf(a) * 3.5f), top - 1 + (int)lroundf(sinf(a) * 3.5f), tip);
    }
  }
}

// Sao biển nằm trên cát (bẹt theo chiều dọc), năm cánh
void Aquarium::drawStarfish(float cx, float cy, float R, float rot, int kind) {
  const uint16_t col = kind ? rgb(235, 90, 150) : rgb(255, 140, 30);
  const uint16_t edge = kind ? rgb(130, 35, 80) : rgb(150, 65, 10);
  const uint16_t dot = kind ? rgb(255, 200, 225) : rgb(255, 225, 150);
  int vx[10], vy[10];
  for (int i = 0; i < 10; ++i) {
    float a = rot + i * (PI_F / 5), rad = (i & 1) ? R * 0.42f : R;
    vx[i] = (int)lroundf(cx + cosf(a) * rad);
    vy[i] = (int)lroundf(cy + sinf(a) * rad * 0.62f);
  }
  const int mx = (int)lroundf(cx), my = (int)lroundf(cy);
  for (int i = 0; i < 10; ++i) g_.fillTriangle(mx, my, vx[i], vy[i], vx[(i + 1) % 10], vy[(i + 1) % 10], col);
  for (int i = 0; i < 10; ++i) g_.line(vx[i], vy[i], vx[(i + 1) % 10], vy[(i + 1) % 10], edge);
  for (int i = 0; i < 10; i += 2) {
    g_.pixel((vx[i] + mx) / 2, (vy[i] + my) / 2, dot);
    g_.pixel((vx[i] * 3 + mx) / 4, (vy[i] * 3 + my) / 4, dot);
  }
  g_.pixel(mx, my, dot);
}

// Ốc: vỏ xoắn tròn, thân mềm co duỗi, hai râu
void Aquarium::drawSnail(const Snail& s) {
  const int d = s.dir >= 0 ? 1 : -1;
  const int x = (int)lroundf(s.x), y = (int)lroundf(s.y);
  const uint16_t body = rgb(215, 195, 150), bodyD = rgb(150, 130, 95);
  const uint16_t shell = rgb(165, 95, 40), shellD = rgb(90, 45, 15), shellH = rgb(235, 170, 85);
  const int stretch = (int)lroundf(1.5f + 1.5f * sinf(s.phase * 2.4f));   // thân dài ra rồi co lại
  int xa = x - 6 * d, xb = x + (6 + stretch) * d;
  if (xa > xb) { int tmp = xa; xa = xb; xb = tmp; }
  g_.hline(xa, y, xb - xa + 1, bodyD);
  g_.hline(xa + 1, y - 1, xb - xa - 1, body);
  const int hx = x + (5 + stretch) * d;                        // đầu
  g_.fillRect(hx - (d > 0 ? 0 : 1), y - 3, 2, 2, body);
  g_.line(hx, y - 3, hx + 2 * d, y - 6, body);
  g_.line(hx - d, y - 3, hx - d, y - 6, body);
  g_.pixel(hx + 2 * d, y - 7, Gfx::WHITE);
  g_.pixel(hx - d, y - 7, Gfx::WHITE);
  const int sx = x - d, sy = y - 6;                            // vỏ
  g_.fillCircle(sx, sy, 5, shell);
  g_.circle(sx, sy, 5, shellD);
  g_.circle(sx - d, sy + 1, 3, shellD);
  g_.circle(sx - d, sy + 1, 1, shellH);
  g_.pixel(sx + 2 * d, sy - 3, shellH);
  g_.pixel(sx + 3 * d, sy - 2, shellH);
}

// Sinh vật phù du: bốn loại nhỏ li ti
void Aquarium::drawPlankton(const Plankton& p, uint32_t now) {
  const int x = (int)p.x, y = (int)p.y;
  const uint8_t tw = (uint8_t)(hash32(p.seed + now / 110) & 0xFF);
  switch (p.type) {
    case 0:                                                    // đốm sáng lấp lánh
      if (tw >= 40) g_.pixel(x, y, rgb(tw * 0.45f, tw * 0.9f, tw));
      break;
    case 1: {                                                  // giáp xác chân chèo
      float sp = sqrtf(p.hx * p.hx + p.hy * p.hy);
      float ux = sp > 1 ? p.hx / sp : ((p.seed & 1) ? 1.0f : -1.0f), uy = sp > 1 ? p.hy / sp : 0;
      const uint16_t b = rgb(190, 255, 225), dm = rgb(70, 150, 140);
      int hx = x + (int)lroundf(ux * 2), hy = y + (int)lroundf(uy * 2);
      g_.line(x - (int)lroundf(ux * 2), y - (int)lroundf(uy * 2), hx, hy, b);
      g_.pixel(x - (int)lroundf(ux * 4), y - (int)lroundf(uy * 4), dm);                  // đuôi
      float spread = sp > 6 ? 0.5f : 1.0f;                                              // bơi thì râu ép sát
      g_.pixel(hx + (int)lroundf(-uy * 2 * spread - ux), hy + (int)lroundf(ux * 2 * spread - uy), dm);
      g_.pixel(hx + (int)lroundf(uy * 2 * spread - ux), hy + (int)lroundf(-ux * 2 * spread - uy), dm);
      break;
    }
    case 2:                                                    // tảo silic: vòng tròn trong suốt
      g_.circle(x, y, 2, rgb(50, 140, 160));
      g_.pixel(x, y, rgb(150, 255, 200));
      break;
    default: {                                                 // trùng tia: gai toả ra, thở sáng
      float k = 0.55f + 0.45f * sinf(now * 0.004f + p.seed);
      const uint16_t c = rgb(255 * k, 235 * k, 160 * k), dm = rgb(110 * k, 100 * k, 70 * k);
      g_.pixel(x, y, c);
      g_.pixel(x - 1, y, dm); g_.pixel(x + 1, y, dm); g_.pixel(x, y - 1, dm); g_.pixel(x, y + 1, dm);
      g_.pixel(x - 2, y - 2, dm); g_.pixel(x + 2, y - 2, dm); g_.pixel(x - 2, y + 2, dm); g_.pixel(x + 2, y + 2, dm);
      break;
    }
  }
}

// ------------------------------------------------------------ sứa nhỏ
void Aquarium::drawJelly(float t) {
  const Jelly& j = jf_;
  const uint16_t col = rgb(205, 120, 255), dark = rgb(46, 18, 78), glow = rgb(96, 52, 140);
  const uint16_t tenA = rgb(110, 225, 255), tenB = rgb(40, 110, 150), arm = rgb(255, 170, 235);

  // Độ co của chuông: co nhanh, thả chậm
  float c = 0;
  if (j.phase > 0.001f) c = j.phase < 0.30f ? sinf(j.phase / 0.30f * PI_F * 0.5f)
                                            : 0.5f + 0.5f * cosf((j.phase - 0.30f) / 0.70f * PI_F);
  const float R = 9.0f, rx = R * (1.0f - 0.24f * c), ry = R * 0.78f * (1.0f + 0.22f * c);
  const float cx = j.x, cy = j.y, tilt = j.vx * 0.012f;

  constexpr int NB = 11;
  int bx[NB], by[NB], ox[NB], oy[NB];
  for (int i = 0; i < NB; ++i) {
    float a = PI_F + PI_F * i / (NB - 1);
    float lx = cosf(a), ly = sinf(a);
    float X = lx * rx, Y = ly * ry + lx * rx * tilt;
    bx[i] = (int)lroundf(cx + X);          by[i] = (int)lroundf(cy + Y);
    ox[i] = (int)lroundf(cx + X * 1.22f);  oy[i] = (int)lroundf(cy + Y * 1.22f + 1);
  }

  // Xúc tu (vẽ trước, nằm sau chuông)
  for (int k = 0; k < 6; ++k) {
    float u = (k - 2.5f) / 2.5f;
    float px = cx + u * rx * 0.82f, py = cy + u * rx * tilt + 1;
    const float seg = (2.6f + 0.5f * (k & 1)) * (1.0f - 0.18f * c);
    for (int s = 1; s <= 8; ++s) {
      float nx = cx + u * rx * (0.82f - 0.05f * s * c) +
                 sinf(t * 2.6f - s * 0.75f + k * 1.9f) * (0.5f + s * 0.42f) - j.vx * 0.22f * s;
      float ny = cy + 1 + s * seg - j.vy * 0.10f * s;
      g_.line((int)lroundf(px), (int)lroundf(py), (int)lroundf(nx), (int)lroundf(ny), s <= 4 ? tenA : tenB);
      px = nx; py = ny;
    }
  }
  // Tay miệng: hai dải ngắn, dày hơn, ở giữa
  for (int k = 0; k < 2; ++k) {
    float px = cx + (k ? 2.0f : -2.0f), py = cy + 1;
    for (int s = 1; s <= 5; ++s) {
      float nx = cx + (k ? 2.0f : -2.0f) + sinf(t * 2.0f - s * 0.9f + k * 2.4f) * (0.6f + s * 0.5f) - j.vx * 0.15f * s;
      float ny = cy + 1 + s * 2.3f * (1.0f - 0.15f * c);
      g_.wideLine(px, py, nx, ny, s < 3 ? 1.0f : 0.6f, arm);
      px = nx; py = ny;
    }
  }

  // Chuông: quầng sáng, thân tối, viền neon
  for (int i = 0; i + 1 < NB; ++i) g_.line(ox[i], oy[i], ox[i + 1], oy[i + 1], glow);
  const int mx = (int)lroundf(cx), my = (int)lroundf(cy);
  for (int i = 0; i + 1 < NB; ++i) g_.fillTriangle(mx, my, bx[i], by[i], bx[i + 1], by[i + 1], dark);
  for (int i = 0; i + 1 < NB; ++i) g_.line(bx[i], by[i], bx[i + 1], by[i + 1], col);
  g_.line(bx[0], by[0], bx[NB - 1], by[NB - 1], col);
  // Gân trong chuông và vòng sáng ở đỉnh
  for (int i = 2; i < NB - 1; i += 2)
    g_.line(mx, (int)lroundf(cy - ry * 0.25f), (bx[i] + mx) / 2, (by[i] + my) / 2, glow);
  for (int i = 3; i + 1 < NB - 3; ++i)
    g_.line((bx[i] * 3 + mx * 2) / 5, (by[i] * 3 + my * 2) / 5 + 1,
            (bx[i + 1] * 3 + mx * 2) / 5, (by[i + 1] * 3 + my * 2) / 5 + 1, col);
  if (c > 0.6f) g_.pixel(mx, (int)lroundf(cy - ry * 0.55f), Gfx::WHITE);
}

// ------------------------------------------------------------ cá ngựa
void Aquarium::drawSeahorse(float t) {
  const Seahorse& s = sh_;
  const uint16_t col = rgb(255, 190, 40), dark = rgb(70, 44, 6), glow = rgb(150, 105, 20);
  const float size = 1.15f;
  const float face = s.face;                                   // -1..1, đi qua 0 khi quay đầu
  const float lean = s.vx * 0.018f + 0.05f * sinf(s.phase * 1.3f);
  const float cl = cosf(lean), sl = sinf(lean);
  const float ox = s.x, oy = s.y + 1.6f * sinf(s.phase * 1.7f);   // nhấp nhô tại chỗ

  auto P = [&](float lx, float ly, float& X, float& Y) {
    lx *= size; ly *= size;
    float rxl = lx * cl - ly * sl, ryl = lx * sl + ly * cl;      // nghiêng người theo hướng bơi
    X = ox + rxl * face; Y = oy + ryl;
  };
  // Đĩa tròn bán kính lẻ (tính theo 1/4 điểm ảnh), tô từng hàng
  auto disc = [&](float cxf, float cyf, float r, uint16_t c) {
    const int cx4 = (int)(cxf * 4 + 1024.5f) - 1024, cy4 = (int)(cyf * 4 + 1024.5f) - 1024;
    const int r4 = (int)(r * 4 + 0.5f), r2 = r4 * r4;
    const int y0 = (cy4 - r4 + 3) >> 2, y1 = (cy4 + r4) >> 2;
    for (int y = y0; y <= y1; ++y) {
      const int dy = y * 4 - cy4, rem = r2 - dy * dy;
      if (rem < 0) continue;
      int hw = 0;
      while ((hw + 1) * (hw + 1) <= rem) ++hw;
      const int xa = (cx4 - hw + 3) >> 2, xb = (cx4 + hw) >> 2;
      if (xb >= xa) g_.hline(xa, y, xb - xa + 1, c);
    }
  };

  // Xương sống; đuôi đung đưa nhẹ
  float px[SH_N], py[SH_N], pr[SH_N];
  for (int i = 0; i < SH_N; ++i) {
    float lx = SH_SPINE[i][0], ly = SH_SPINE[i][1];
    if (i >= 7) lx += sinf(s.phase * 1.6f) * 0.14f * (i - 6);
    P(lx, ly, px[i], py[i]);
    pr[i] = SH_SPINE[i][2] * size;
  }
  float s0x, s0y, s1x, s1y;                                     // mõm dài
  P(3.2f, -14.6f, s0x, s0y); P(8.8f, -12.4f, s1x, s1y);

  auto stamp = [&](float grow, uint16_t c) {
    for (int i = 0; i + 1 < SH_N; ++i) {
      float ddx = px[i + 1] - px[i], ddy = py[i + 1] - py[i];
      int n = (int)((fabsf(ddx) > fabsf(ddy) ? fabsf(ddx) : fabsf(ddy)) * 0.7f) + 1;
      for (int k = 0; k <= n; ++k) {
        float u = (float)k / n;
        disc(px[i] + ddx * u, py[i] + ddy * u, pr[i] + (pr[i + 1] - pr[i]) * u + grow, c);
      }
    }
    for (int k = 0; k <= 5; ++k) {
      float u = k / 5.0f;
      disc(s0x + (s1x - s0x) * u, s0y + (s1y - s0y) * u, (1.35f - 0.5f * u) * size + grow, c);
    }
  };

  // Vây lưng xoè sau lưng, rung nhanh
  for (int k = 0; k < 5; ++k) {
    float a = PI_F + (k - 2) * 0.28f + sinf(t * 22 + k) * 0.13f;
    float bxl = -3.2f, byl = -3.0f + (k - 2) * 1.5f;
    float ax, ay, ex, ey;
    P(bxl, byl, ax, ay);
    P(bxl + cosf(a) * 4.6f, byl + sinf(a) * 4.6f - 0.4f * (k - 2), ex, ey);
    g_.line((int)lroundf(ax), (int)lroundf(ay), (int)lroundf(ex), (int)lroundf(ey), k == 2 ? col : glow);
  }
  // Mào trên đầu
  static const float CROWN[3][2] = {{-1.9f, 3.0f}, {-1.45f, 3.7f}, {-1.0f, 2.8f}};
  for (const auto& cr : CROWN) {
    float ax, ay, ex, ey;
    P(0.4f, -17.6f, ax, ay);
    P(0.4f + cosf(cr[0]) * cr[1], -17.6f + sinf(cr[0]) * cr[1], ex, ey);
    g_.line((int)lroundf(ax), (int)lroundf(ay), (int)lroundf(ex), (int)lroundf(ey), col);
  }

  stamp(1.0f, col);     // viền neon
  stamp(0.0f, dark);    // thân tối

  // Các đốt thân: vạch ngang từ sống lưng ra bụng
  for (int i = 2; i <= 9; ++i) {
    float tx = px[i + 1] - px[i - 1], ty = py[i + 1] - py[i - 1];
    float l = sqrtf(tx * tx + ty * ty) + 1e-3f;
    float nx = -ty / l, ny = tx / l;
    if (nx * face < 0) { nx = -nx; ny = -ny; }                    // luôn chỉ về phía bụng
    g_.line((int)lroundf(px[i] - nx * pr[i] * 0.5f), (int)lroundf(py[i] - ny * pr[i] * 0.5f),
            (int)lroundf(px[i] + nx * pr[i] * 0.85f), (int)lroundf(py[i] + ny * pr[i] * 0.85f), glow);
  }
  // Vây ngực nhỏ sau gáy
  for (int k = 0; k < 3; ++k) {
    float a = PI_F * 0.9f + k * 0.35f + sinf(t * 25 + k) * 0.16f;
    float ax, ay, ex, ey;
    P(-1.6f, -10.6f, ax, ay);
    P(-1.6f + cosf(a) * 2.8f, -10.6f + sinf(a) * 2.8f, ex, ey);
    g_.line((int)lroundf(ax), (int)lroundf(ay), (int)lroundf(ex), (int)lroundf(ey), col);
  }
  // Mắt
  float ex, ey;
  P(2.0f, -15.6f, ex, ey);
  disc(ex, ey, 1.3f, Gfx::WHITE);
  g_.pixel((int)lroundf(ex), (int)lroundf(ey), Gfx::BLACK);
}

void Aquarium::draw(uint32_t now) {
  const float t = now * 0.001f;

  drawBackground();
  drawLightRays(t);
  drawFloor();
  drawCaustics(t);

  drawCorals(t);
  drawStarfish(98, FLOOR_Y + 22, 8, 0.3f + 0.10f * sinf(t * 0.21f), 0);
  drawStarfish(160, FLOOR_Y + 27, 6, 1.1f + 0.12f * sinf(t * 0.17f + 2), 1);
  for (const auto& sn : snail_) drawSnail(sn);

  for (const auto& p : pl_) drawPlankton(p, now);

  for (int i = 0; i < MAX_WEEDS; ++i) drawWeed(weed_[i], t);

  const uint16_t foodC = rgb(255, 170, 0), foodHi = rgb(255, 255, 150);
  for (const auto& f : food_) {
    if (!f.alive || f.y < HUD_H + 2) continue;
    g_.fillRect((int)f.x - 1, (int)f.y - 1, 3, 3, foodC);
    g_.pixel((int)f.x, (int)f.y, foodHi);
  }

  drawSeahorse(t);
  drawJelly(t);

  // Vẽ cá nhỏ trước, cá lớn (index 0) sau cùng
  for (int i = MAX_FISH - 1; i >= 0; --i) drawFish(fish_[i], now);

  const uint16_t bubC = rgb(120, 230, 255);
  for (const auto& b : bub_) {
    if (!b.alive) continue;
    g_.circle((int)b.x, (int)b.y, (int)(b.r + 0.5f), bubC);
    g_.pixel((int)b.x - 1, (int)b.y - 1, Gfx::WHITE);
  }

  applyRefraction(t);
  drawSurface(t);
}

} // namespace aqua
