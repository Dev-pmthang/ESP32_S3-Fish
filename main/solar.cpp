#include "solar.hpp"
#include <math.h>
#include <string.h>

namespace solar {
namespace {

constexpr float PI = 3.14159265f;
constexpr float CX = 120.0f, CY = 120.0f;
constexpr float SUN_R = 13.0f;
constexpr int MOON = 8, SUN = 9;
constexpr int TW = 32, TH = 16;            // hoạ tiết bề mặt mỗi hành tinh (kinh độ x vĩ độ)
constexpr int N_TEX = 9;                   // 8 hành tinh + Mặt Trăng

const uint8_t BAYER[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
float   COS_LUT[256];
uint8_t TEX[N_TEX][TH][TW][3];
bool    s_lut = false;

// bán kính quỹ đạo (px), chu kỳ (s), bán kính hành tinh (px), tốc độ tự quay (vòng/s) - đã nén tỉ lệ cho vừa màn hình
const float ORB_R[N_PLANET]  = {22, 32, 43, 54, 73, 89, 103, 114};
const float PERIOD[N_PLANET] = {4.5f, 7.5f, 12, 18, 34, 48, 62, 76};
const float RAD[N_PLANET]    = {2.0f, 3.1f, 3.4f, 2.6f, 7.4f, 6.0f, 4.4f, 4.2f};
const float SPIN[N_PLANET]   = {0.03f, -0.02f, 0.12f, 0.11f, 0.22f, 0.20f, 0.10f, 0.10f};
const uint8_t TRAIL[N_PLANET][3] = {{150, 140, 130}, {230, 190, 110}, {60, 150, 255}, {255, 100, 50},
                                    {235, 170, 110}, {230, 200, 130}, {110, 230, 235}, {70, 110, 255}};

uint32_t s_rng = 0x5017A12Fu;
float frand() {
  s_rng ^= s_rng << 13; s_rng ^= s_rng >> 17; s_rng ^= s_rng << 5;
  return (float)(s_rng & 0xFFFFFF) * (1.0f / 16777216.0f);
}

inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float fsin(float x) { return COS_LUT[((int)(x * (256.0f / (2 * PI))) - 64) & 255]; }
inline float fcos(float x) { return COS_LUT[(int)(x * (256.0f / (2 * PI))) & 255]; }
inline bool skipRow(int y, int rs) { return rs >= 0 && ((y ^ rs) & 1); }

// Cộng sáng ở dạng "trải kênh" (G | R | B cách nhau bởi bit trống): chỉ một phép thử tràn
inline uint32_t expand(int d, int r, int g, int b) {
  return ((uint32_t)((g + (d >> 1)) >> 2) << 21) | ((uint32_t)((r + d) >> 3) << 11) | (uint32_t)((b + d) >> 3);
}
inline void addExp(uint16_t* p, uint32_t e) {
  uint32_t s = *p, v = ((s >> 8) | (s << 8)) & 0xFFFF;
  uint32_t x = ((v | (v << 16)) & 0x07E0F81F) + e;
  if (x & 0x08010020) {
    if (x & 0x08000000) x |= 0x07E00000;
    if (x & 0x00010000) x |= 0x0000F800;
    if (x & 0x00000020) x |= 0x0000001F;
    x &= 0x07E0F81F;
  }
  v = (x | (x >> 16)) & 0xFFFF;
  *p = (uint16_t)((v >> 8) | (v << 8));
}
// Ghi màu đục có độ phủ ia (0..256, mép khử răng cưa), dither xuống RGB565
inline void putI(uint16_t* p, int d, int R, int G, int B, int ia) {
  if (ia < 256) {
    uint32_t c = *p, v = ((c >> 8) | (c << 8)) & 0xFFFF;
    int cr = (int)(v >> 11) << 3, cg = (int)((v >> 5) & 63) << 2, cb = (int)(v & 31) << 3;
    R = cr + (((R - cr) * ia) >> 8); G = cg + (((G - cg) * ia) >> 8); B = cb + (((B - cb) * ia) >> 8);
  }
  R = (R + d) >> 3; G = (G + (d >> 1)) >> 2; B = (B + d) >> 3;
  if (R > 31) R = 31;
  if (G > 63) G = 63;
  if (B > 31) B = 31;
  uint32_t c = (uint32_t)((R << 11) | (G << 5) | B);
  *p = (uint16_t)((c >> 8) | (c << 8));
}

// Nhiễu giá trị trơn, lặp lại theo kinh độ (chu kỳ px ô)
float hash2(int x, int y, int seed) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xFFFF) * (1.0f / 65535.0f);
}
float vnoise(float x, float y, int px, int seed) {
  int xi = (int)floorf(x), yi = (int)floorf(y);
  float fx = x - xi, fy = y - yi;
  fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
  int x0 = ((xi % px) + px) % px, x1 = (x0 + 1) % px;
  float a = hash2(x0, yi, seed), b = hash2(x1, yi, seed), c = hash2(x0, yi + 1, seed), d = hash2(x1, yi + 1, seed);
  return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy;
}

// Màu bề mặt: p = hành tinh, lat -1 (cực bắc) .. 1, lon 0..1
void surface(int p, float lat, float lon, float& r, float& g, float& b) {
  float al = lat < 0 ? -lat : lat;
  switch (p) {
    case 0: {                                             // Sao Thuỷ: xám nâu, lỗ chỗ
      float n = vnoise(lon * 8, lat * 4 + 9, 8, 11);
      float k = 0.55f + 0.6f * n;
      r = 170 * k; g = 160 * k; b = 150 * k; break; }
    case 1: {                                             // Sao Kim: mây vàng kem cuộn
      float n = vnoise(lon * 6 + lat * 1.5f, lat * 5, 6, 23);
      r = 235 + 20 * n; g = 190 + 40 * n; b = 110 + 60 * n; break; }
    case 2: {                                             // Trái Đất: biển xanh, lục địa, băng cực, mây
      float n = 0.65f * vnoise(lon * 6, lat * 3 + 5, 6, 37) + 0.35f * vnoise(lon * 12, lat * 6, 12, 41);
      if (n > 0.52f) { float k = (n - 0.52f) * 5; k = k > 1 ? 1 : k; r = 50 + 90 * k; g = 150 - 20 * k; b = 50; }
      else           { r = 15; g = 70 + 90 * n; b = 200 + 55 * n; }
      float c = vnoise(lon * 8 + 3, lat * 5 + 2, 8, 53);
      if (c > 0.60f) { float k = (c - 0.60f) * 4; k = k > 1 ? 1 : k; r += (250 - r) * k; g += (250 - g) * k; b += (255 - b) * k; }
      if (al > 0.82f) { r = 240; g = 248; b = 255; }
      break; }
    case 3: {                                             // Sao Hoả: đỏ gỉ, mảng sẫm, chỏm băng
      float n = vnoise(lon * 6, lat * 3 + 2, 6, 67);
      float k = 0.70f + 0.45f * n;
      r = 235 * k; g = 95 * k; b = 45 * k;
      if (n < 0.35f) { r *= 0.62f; g *= 0.60f; b *= 0.70f; }
      if (lat < -0.80f) { r = 250; g = 240; b = 235; }
      break; }
    case 4: {                                             // Sao Mộc: các dải mây, Vết Đỏ Lớn
      float w = 0.05f * (vnoise(lon * 8, lat * 6, 8, 71) - 0.5f);
      float s = fcos((lat + w) * 15.0f), s2 = fcos((lat + w) * 6.0f + 1.0f);
      float k = 0.5f + 0.5f * s;
      r = 150 + 95 * k + 10 * s2; g = 105 + 105 * k; b = 70 + 110 * k;
      float dx = lon - 0.30f, dy = lat - 0.36f;
      if (dx > 0.5f) dx -= 1;
      float q = 1 - (dx * dx * 55 + dy * dy * 38);
      if (q > 0) { q = q > 0.5f ? 1 : q * 2; r += (225 - r) * q; g += (80 - g) * q; b += (50 - b) * q; }
      break; }
    case 5: {                                             // Sao Thổ: vàng nhạt, dải mờ
      float k = 0.5f + 0.5f * fcos(lat * 11.0f);
      r = 215 + 35 * k; g = 185 + 35 * k; b = 120 + 40 * k; break; }
    case 6: {                                             // Sao Thiên Vương: xanh ngọc
      float k = 0.5f + 0.5f * fcos(lat * 5.0f);
      r = 110 + 30 * k; g = 215 + 25 * k; b = 225 + 20 * k; break; }
    case 7: {                                             // Sao Hải Vương: xanh thẳm, vệt mây
      float n = vnoise(lon * 6, lat * 7, 6, 83);
      r = 40 + 30 * n; g = 90 + 50 * n; b = 235 + 20 * n;
      if (n > 0.72f) { r += 90; g += 90; }
      break; }
    default: {                                            // Mặt Trăng
      float n = vnoise(lon * 8, lat * 4, 8, 97);
      float k = 0.6f + 0.5f * n;
      r = 200 * k; g = 200 * k; b = 210 * k; break; }
  }
}
inline uint8_t u8(float v) { return (uint8_t)(v < 0 ? 0 : (v > 255.0f ? 255 : (int)v)); }

} // namespace

// ------------------------------------------------------------ khởi tạo
void System::begin() {
  if (!s_lut) {
    for (int i = 0; i < 256; ++i) COS_LUT[i] = cosf(i * (2 * PI / 256.0f));
    for (int p = 0; p < N_TEX; ++p)
      for (int v = 0; v < TH; ++v)
        for (int u = 0; u < TW; ++u) {
          float r, g, b;
          surface(p, (v + 0.5f) * (2.0f / TH) - 1.0f, (u + 0.5f) / TW, r, g, b);
          TEX[p][v][u][0] = u8(r); TEX[p][v][u][1] = u8(g); TEX[p][v][u][2] = u8(b);
        }
    s_lut = true;
  }
  t_ = 0; warp_ = 0; flash_ = 0;
  for (int i = 0; i < N_PLANET; ++i) {
    Body& b = b_[i];
    b.r = ORB_R[i]; b.period = PERIOD[i]; b.R = RAD[i];
    b.th = frand() * 2 * PI; b.spin = frand();
  }
  b_[MOON].r = 7.5f; b_[MOON].period = 2.6f; b_[MOON].R = 1.3f; b_[MOON].th = 0; b_[MOON].spin = 0;
  b_[SUN].r = 0; b_[SUN].R = SUN_R; b_[SUN].x = CX; b_[SUN].y = CY; b_[SUN].z = 0; b_[SUN].Rs = SUN_R;
  for (int i = 0; i < N_AST; ++i) {
    Ast& a = ast_[i];
    a.r = 60.0f + frand() * 6.5f; a.th = frand() * 2 * PI;
    a.w = 2 * PI / (22.0f + (a.r - 60.0f) * 1.2f); a.lum = 0.4f + 0.6f * frand();
  }
  for (int i = 0; i < N_STAR; ++i) {
    Star& s = star_[i];
    s.x = 2.0f + frand() * 235.0f; s.y = 2.0f + frand() * 235.0f; s.ph = frand() * 6.28f; s.lum = 0.35f + 0.65f * frand();
  }
  cometM_ = 2.6f;
  update(1.0f / 60);
}

void System::poke() {
  warp_ = 1.0f;
  flash_ = 1.0f;
}

// Toạ độ trong mặt phẳng quỹ đạo (X, Yp) + độ cao h -> màn hình (sx, sy) và độ sâu sz (dương = gần người xem)
inline void System::place(float X, float Yp, float h, float& sx, float& sy, float& sz) const {
  float y0 = Yp * ct_ - h * st_;
  sz = Yp * st_ + h * ct_;
  sx = CX + X * cr_ - y0 * sr_;
  sy = CY + X * sr_ + y0 * cr_;
}

// ------------------------------------------------------------ mô phỏng
void System::update(float dt) {
  if (dt < 0.0005f) return;
  if (dt > 0.034f) dt = 0.034f;
  t_ += dt;
  warp_ *= expf(-0.9f * dt);
  flash_ *= expf(-2.0f * dt);
  const float sdt = dt * (1.0f + 7.0f * warp_);          // thời gian của hệ (tua nhanh khi chạm)

  // máy quay: mặt phẳng quỹ đạo nghiêng lên xuống và lắc nhẹ, rất chậm
  ct_ = 0.43f + 0.13f * sinf(t_ * 0.050f);
  st_ = sqrtf(1.0f - ct_ * ct_);
  float roll = 0.17f * sinf(t_ * 0.037f + 1.0f);
  cr_ = cosf(roll); sr_ = sinf(roll);

  for (int i = 0; i < N_PLANET; ++i) {
    Body& b = b_[i];
    b.th += sdt * 2 * PI / b.period;
    if (b.th > 2 * PI) b.th -= 2 * PI;
    b.spin += sdt * SPIN[i];
    b.spin -= floorf(b.spin);
    place(b.r * cosf(b.th), b.r * sinf(b.th), 0, b.x, b.y, b.z);
    b.Rs = b.R * (1.0f + 0.14f * b.z / 114.0f);          // gần thì to hơn một chút
  }
  {
    Body& m = b_[MOON];
    const Body& e = b_[2];
    m.th += sdt * 2 * PI / m.period;
    if (m.th > 2 * PI) m.th -= 2 * PI;
    place(e.r * cosf(e.th) + m.r * cosf(m.th), e.r * sinf(e.th) + m.r * sinf(m.th), 0, m.x, m.y, m.z);
    m.Rs = m.R;
  }
  for (int i = 0; i < N_AST; ++i) {
    ast_[i].th += sdt * ast_[i].w;
    if (ast_[i].th > 2 * PI) ast_[i].th -= 2 * PI;
  }
  // sao chổi: quỹ đạo elip dẹt, nghiêng so với mặt phẳng các hành tinh
  {
    const float a = 96.0f, e = 0.74f, per = 36.0f;
    cometM_ += sdt * 2 * PI / per;
    if (cometM_ > 2 * PI) cometM_ -= 2 * PI;
    float E = cometM_;
    for (int k = 0; k < 5; ++k) E -= (E - e * sinf(E) - cometM_) / (1.0f - e * cosf(E));
    float xo = a * (cosf(E) - e), yo = a * sqrtf(1 - e * e) * sinf(E);
    const float cw = cosf(0.9f), sw = sinf(0.9f);
    float X = xo * cw - yo * sw, Yp = xo * sw + yo * cw, sz;
    place(X, Yp, 0.38f * xo, cx_, cy_, sz);
    cdist_ = sqrtf(xo * xo + yo * yo);
  }

  // thứ tự vẽ: xa trước, gần sau (sắp xếp chèn theo độ sâu)
  for (int i = 0; i < N_BODY; ++i) order_[i] = i;
  for (int i = 1; i < N_BODY; ++i) {
    int k = order_[i], j = i - 1;
    while (j >= 0 && b_[order_[j]].z > b_[k].z) { order_[j + 1] = order_[j]; --j; }
    order_[j + 1] = k;
  }
}

// ------------------------------------------------------------ nét sáng
inline void System::splatAdd(float x, float y, int r, int g, int b, int rs) {
  if (x < 0.0f || y < 0.0f || x >= (float)(W - 1) || y >= (float)(H - 1)) return;
  int xi = (int)(x * 256.0f), yi = (int)(y * 256.0f);
  int ix = xi >> 8, iy = yi >> 8, fx = xi & 255, fy = yi & 255;
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (b > 255) b = 255;
  uint16_t* p = fb_ + iy * W + ix;
  const uint8_t* b0 = BAYER[iy & 3];
  const uint8_t* b1 = BAYER[(iy + 1) & 3];
  int w00 = (256 - fx) * (256 - fy), w10 = fx * (256 - fy), w01 = (256 - fx) * fy, w11 = fx * fy;
  const bool r0 = !skipRow(iy, rs), r1 = !skipRow(iy + 1, rs);
  if (r0 && w00 > 3000) addExp(p,         expand(b0[ix & 3],       (r * w00) >> 16, (g * w00) >> 16, (b * w00) >> 16));
  if (r0 && w10 > 3000) addExp(p + 1,     expand(b0[(ix + 1) & 3], (r * w10) >> 16, (g * w10) >> 16, (b * w10) >> 16));
  if (r1 && w01 > 3000) addExp(p + W,     expand(b1[ix & 3],       (r * w01) >> 16, (g * w01) >> 16, (b * w01) >> 16));
  if (r1 && w11 > 3000) addExp(p + W + 1, expand(b1[(ix + 1) & 3], (r * w11) >> 16, (g * w11) >> 16, (b * w11) >> 16));
}

// ------------------------------------------------------------ khối cầu có hoạ tiết, sáng theo hướng Mặt Trời
void System::drawSphere(const Body& b, int tex, int rs) {
  const float R = b.Rs, iR = 1.0f / R;
  int x0 = (int)floorf(b.x - R - 1), x1 = (int)ceilf(b.x + R + 1), y0 = (int)floorf(b.y - R - 1), y1 = (int)ceilf(b.y + R + 1);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > W - 1) x1 = W - 1;
  if (y1 > H - 1) y1 = H - 1;
  // hướng từ hành tinh về Mặt Trời (phải, xuống, về phía người xem)
  float lx = CX - b.x, ly = CY - b.y, lz = -b.z;
  float il = 1.0f / sqrtf(lx * lx + ly * ly + lz * lz + 0.01f);
  lx *= il; ly *= il; lz *= il;
  const float spin = b.spin * TW;
  for (int y = y0; y <= y1; ++y) {
    if (skipRow(y, rs)) continue;
    float fy = (y - b.y) * iR;
    if (fy <= -1.0f - iR || fy >= 1.0f + iR) continue;
    float cy2 = 1.0f - fy * fy;
    float iw = cy2 > 0.02f ? 1.0f / sqrtf(cy2) : 7.0f;       // 1 / nửa bề ngang của vĩ tuyến này
    int v = (int)((fy + 1.0f) * (TH * 0.5f));
    v = v < 0 ? 0 : (v > TH - 1 ? TH - 1 : v);
    uint16_t* row = fb_ + y * W;
    const uint8_t* bay = BAYER[y & 3];
    for (int x = x0; x <= x1; ++x) {
      float fx = (x - b.x) * iR;
      float d2 = fx * fx + fy * fy;
      float al = 1.0f, nz;
      if (d2 > 0.72f) {
        float d = sqrtf(d2);
        al = (1.0f - d) * R + 0.5f;
        if (al <= 0.03f) continue;
        if (al > 1) al = 1;
        nz = d < 1 ? sqrtf(1 - d2) : 0;
      } else nz = sqrtf(1 - d2);
      float lam = fx * lx + fy * ly + nz * lz;
      float lit = clamp01(lam * 1.25f + 0.12f);
      lit = 0.30f + 0.70f * lit + 0.12f * (1 - nz) * (1 - nz);   // phía tối vẫn thấy mờ, viền khí quyển
      float u = fx * iw;
      u = u < -1 ? -1 : (u > 1 ? 1 : u);
      int c = (int)((u * (0.34f + 0.16f * u * u) + 0.5f) * (TW / 2) + spin) & (TW - 1);   // gần đúng asin: bề mặt cong
      const uint8_t* t = TEX[tex][v][c];
      int L = (int)(lit * 256.0f);
      putI(row + x, bay[x & 3], (t[0] * L) >> 8, (t[1] * L) >> 8, (t[2] * L) >> 8, (int)(al * 256.0f));
    }
  }
}

// ------------------------------------------------------------ vành đai Sao Thổ (nửa sau vẽ trước, nửa trước vẽ sau hành tinh)
void System::drawRing(const Body& b, bool front, int rs) {
  const float R = b.Rs, Ro = R * 2.25f, Ri = R * 1.30f;
  const float k = 0.36f, ik = 1.0f / k;                    // độ dẹt của vành khi nhìn nghiêng
  const float ca = fcos(0.42f), sa = fsin(0.42f);          // vành nghiêng cố định so với màn hình
  int x0 = (int)floorf(b.x - Ro - 1), x1 = (int)ceilf(b.x + Ro + 1), y0 = (int)floorf(b.y - Ro - 1), y1 = (int)ceilf(b.y + Ro + 1);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > W - 1) x1 = W - 1;
  if (y1 > H - 1) y1 = H - 1;
  const float iR = 1.0f / R;
  for (int y = y0; y <= y1; ++y) {
    if (skipRow(y, rs)) continue;
    uint16_t* row = fb_ + y * W;
    const uint8_t* bay = BAYER[y & 3];
    float dy = y - b.y;
    for (int x = x0; x <= x1; ++x) {
      float dx = x - b.x;
      float u = dx * ca + dy * sa, v = -dx * sa + dy * ca;
      if ((v >= 0) != front) continue;
      float q = v * ik;
      float d2 = u * u + q * q;
      if (d2 < Ri * Ri || d2 > Ro * Ro) continue;
      float d = sqrtf(d2) * iR;                             // bán kính tính theo bán kính hành tinh
      float I = 1.0f;
      if (d < 1.42f) I = (d - 1.30f) * (1.0f / 0.12f) * 0.6f;                     // vành trong mờ
      else if (d > 1.86f && d < 1.96f) I = 0.12f;                                // khe Cassini
      else if (d > 2.15f) I = (2.25f - d) * (1.0f / 0.10f);                      // mép ngoài
      else if (d >= 1.96f) I = 0.72f;
      putI(row + x, bay[x & 3], (int)(235 * I), (int)(205 * I), (int)(150 * I), (int)(clamp01(I * 1.6f) * 215.0f));
    }
  }
}

// ------------------------------------------------------------ Mặt Trời: bề mặt sôi + quầng lửa sắc gọn
void System::drawSun(int rs) {
  const float R = SUN_R + 0.35f * fsin(t_ * 1.3f), G = R * 1.75f, iR = 1.0f / R;
  const float gain = 1.0f + 0.8f * flash_;
  const int tp = (int)(t_ * 40.0f);
  int x0 = (int)(CX - G - 1), x1 = (int)(CX + G + 1), y0 = (int)(CY - G - 1), y1 = (int)(CY + G + 1);
  for (int y = y0; y <= y1; ++y) {
    if (skipRow(y, rs)) continue;
    uint16_t* row = fb_ + y * W;
    const uint8_t* bay = BAYER[y & 3];
    float dy = y - CY;
    for (int x = x0; x <= x1; ++x) {
      float dx = x - CX;
      float d2 = dx * dx + dy * dy;
      if (d2 > G * G) continue;
      float d = sqrtf(d2);
      float al = clamp01(R - d + 0.5f);
      if (al > 0) {
        float nz = d < R ? sqrtf(1 - d2 * iR * iR) : 0;
        float gr = 2.4f * (vnoise(x * 0.42f + t_ * 0.55f, y * 0.42f - t_ * 0.30f, 4096, 5) +
                           0.5f * vnoise(x * 0.9f - t_ * 0.8f, y * 0.9f + t_ * 0.4f, 4096, 9) - 0.75f);
        float r = 255, g = 120 + 120 * nz + 22 * gr, b = 20 + 150 * nz * nz + 16 * gr;
        g *= gain; b *= gain;
        putI(row + x, bay[x & 3], (int)r, g > 255 ? 255 : (int)g, b > 255 ? 255 : (b < 0 ? 0 : (int)b), (int)(al * 256.0f));
      }
      if (al < 1) {
        float q = 1.0f - (d - R) / (G - R);
        if (q <= 0) continue;
        if (q > 1) q = 1;
        // tia lửa: cường độ đổi theo góc (xấp xỉ góc bằng tỉ số toạ độ) và theo thời gian
        float ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        float ang = ax > ay ? ay / (ax + 0.01f) : 2.0f - ax / (ay + 0.01f);
        if (dx < 0) ang = 4.0f - ang;
        if (dy < 0) ang = 8.0f - ang;
        float ray = 0.62f + 0.38f * COS_LUT[(int)(ang * 96.0f + tp * 0.7f) & 255] * COS_LUT[(int)(ang * 40.0f - tp * 0.4f) & 255];
        float I = q * q * q * ray * gain * (1 - al);
        int rr = (int)(255 * I), gg = (int)(130 * I), bb = (int)(30 * I);
        if (rr > 255) rr = 255;
        if (gg > 255) gg = 255;
        if (rr | gg) addExp(row + x, expand(bay[x & 3], rr, gg, bb));
      }
    }
  }
}

// ------------------------------------------------------------ vẽ
void System::draw(int rs) {
  fb_ = g_.buffer();
  for (int y = 0; y < H; ++y)
    if (!skipRow(y, rs)) memset(fb_ + y * W, 0, W * sizeof(uint16_t));

  // sao nền: thưa, mờ, lấp lánh
  for (int i = 0; i < N_STAR; ++i) {
    const Star& s = star_[i];
    int I = (int)(s.lum * (60.0f + 45.0f * fsin(t_ * 1.7f + s.ph)));
    splatAdd(s.x, s.y, I, I, I + 20, rs);
  }

  // quỹ đạo: nét mảnh, sáng dần về phía hành tinh (vệt đuôi phía sau nó)
  for (int i = 0; i < N_PLANET; ++i) {
    const Body& b = b_[i];
    int n = (int)(2 * PI * b.r * 0.9f);
    float dth = 2 * PI / n, c = cosf(dth), s = sinf(dth);
    float X = b.r * cosf(b.th), Y = b.r * sinf(b.th);       // bắt đầu tại hành tinh, đi ngược chiều quay
    const float fall = 1.0f / (n * 0.42f);
    for (int k = 0; k < n; ++k) {
      float tr = 1.0f - k * fall;
      float I = 0.16f + (tr > 0 ? 0.84f * tr * tr : 0.0f);
      float y0 = Y * ct_;
      splatAdd(CX + X * cr_ - y0 * sr_, CY + X * sr_ + y0 * cr_, (int)(TRAIL[i][0] * I * 0.55f), (int)(TRAIL[i][1] * I * 0.55f),
               (int)(TRAIL[i][2] * I * 0.55f), rs);
      float nx = X * c + Y * s;                             // quay lùi một bước
      Y = Y * c - X * s; X = nx;
    }
  }

  // vành đai tiểu hành tinh
  for (int i = 0; i < N_AST; ++i) {
    const Ast& a = ast_[i];
    float sx, sy, sz;
    place(a.r * fcos(a.th), a.r * fsin(a.th), 0, sx, sy, sz);
    int I = (int)(a.lum * (70.0f + 0.3f * sz));
    splatAdd(sx, sy, I, I * 7 / 8, I * 3 / 4, rs);
  }

  // sao chổi: đuôi luôn hướng ra xa Mặt Trời, càng gần càng dài và sáng
  {
    float dx = cx_ - CX, dy = cy_ - CY;
    float l = sqrtf(dx * dx + dy * dy) + 0.01f;
    dx /= l; dy /= l;
    float len = 1100.0f / (cdist_ + 8.0f);
    len = len > 40 ? 40 : (len < 5 ? 5 : len);
    float br = 60.0f / (cdist_ + 20.0f);
    br = br > 1 ? 1 : br;
    int n = (int)len;
    for (int k = 0; k < n; ++k) {
      float f = 1.0f - k / len, I = f * f * br;
      float wob = 0.9f * fsin(k * 0.5f + t_ * 3.0f) * (1 - f);
      splatAdd(cx_ + dx * k - dy * wob, cy_ + dy * k + dx * wob, (int)(120 * I), (int)(220 * I), (int)(255 * I), rs);
      if (k < n / 2) splatAdd(cx_ + dx * k + dy * 0.8f, cy_ + dy * k - dx * 0.8f, (int)(60 * I), (int)(120 * I), (int)(160 * I), rs);
    }
    splatAdd(cx_, cy_, 255, 255, 255, rs);
  }

  // thiên thể: xa trước, gần sau
  for (int i = 0; i < N_BODY; ++i) {
    int k = order_[i];
    if (k == SUN) { drawSun(rs); continue; }
    if (k == 5) drawRing(b_[k], false, rs);
    drawSphere(b_[k], k, rs);
    if (k == 5) drawRing(b_[k], true, rs);
  }
}

} // namespace solar
