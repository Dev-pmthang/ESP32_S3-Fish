#include "zodiac.hpp"
#include <math.h>
#include <string.h>

namespace zodiac {
namespace {

constexpr float PI = 3.14159265f;

// Chòm sao của từng cung (hình que cách điệu): sao = {x, y, độ sáng} trong khung 0..100, nét nối = cặp chỉ số sao
struct Cst { uint8_t n, m; uint8_t star[16][3]; uint8_t line[16][2]; };
const Cst CST[N_SIGN] = {
  // Bạch Dương
  {4, 3, {{0, 35, 2}, {52, 15, 3}, {84, 50, 3}, {100, 85, 2}}, {{0, 1}, {1, 2}, {2, 3}}},
  // Kim Ngưu
  {7, 6, {{0, 5, 2}, {4, 60, 2}, {44, 42, 3}, {50, 68, 2}, {66, 60, 2}, {100, 85, 2}, {84, 72, 1}}, {{0, 2}, {2, 4}, {1, 3}, {3, 4}, {4, 6}, {6, 5}}},
  // Song Tử
  {8, 8, {{12, 12, 3}, {40, 40, 2}, {70, 68, 2}, {96, 82, 1}, {28, 0, 3}, {55, 26, 2}, {80, 50, 2}, {100, 58, 1}},
   {{0, 1}, {1, 2}, {2, 3}, {4, 5}, {5, 6}, {6, 7}, {0, 4}, {1, 5}}},
  // Cự Giải
  {5, 4, {{44, 0, 2}, {50, 38, 2}, {53, 56, 3}, {8, 100, 2}, {92, 92, 2}}, {{0, 1}, {1, 2}, {2, 3}, {2, 4}}},
  // Sư Tử
  {9, 10, {{30, 80, 3}, {27, 52, 2}, {40, 30, 2}, {30, 8, 2}, {13, 20, 1}, {80, 42, 2}, {100, 64, 3}, {78, 76, 2}, {55, 36, 1}},
   {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {2, 8}, {8, 5}, {5, 6}, {6, 7}, {7, 0}, {5, 7}}},
  // Xử Nữ
  {10, 10, {{55, 100, 3}, {50, 64, 2}, {34, 42, 2}, {18, 20, 2}, {0, 32, 1}, {55, 24, 2}, {70, 46, 2}, {86, 16, 1}, {100, 68, 1}, {68, 0, 1}},
   {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {2, 5}, {5, 6}, {1, 6}, {6, 7}, {6, 8}, {5, 9}}},
  // Thiên Bình
  {6, 6, {{50, 0, 3}, {14, 42, 2}, {82, 36, 3}, {20, 100, 1}, {76, 92, 2}, {60, 100, 1}}, {{0, 1}, {0, 2}, {1, 2}, {1, 3}, {2, 4}, {4, 5}}},
  // Bọ Cạp
  {13, 12, {{94, 0, 2}, {100, 18, 2}, {97, 36, 2}, {84, 20, 2}, {70, 32, 3}, {60, 48, 2}, {50, 68, 2}, {44, 88, 2}, {30, 100, 2}, {12, 98, 2},
            {0, 84, 2}, {6, 66, 3}, {16, 60, 1}},
   {{0, 3}, {1, 3}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8}, {8, 9}, {9, 10}, {10, 11}, {11, 12}}},
  // Nhân Mã (hình ấm trà)
  {8, 11, {{20, 78, 2}, {60, 92, 3}, {76, 58, 2}, {55, 38, 2}, {40, 8, 2}, {30, 44, 2}, {4, 50, 2}, {96, 44, 1}},
   {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 0}, {5, 3}, {6, 0}, {6, 5}, {2, 7}, {7, 1}}},
  // Ma Kết
  {9, 9, {{0, 8, 3}, {6, 26, 2}, {30, 70, 2}, {50, 100, 2}, {70, 72, 2}, {90, 40, 2}, {100, 28, 3}, {62, 34, 1}, {30, 24, 1}},
   {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8}, {8, 0}}},
  // Bảo Bình
  {11, 10, {{0, 32, 2}, {20, 20, 3}, {40, 30, 2}, {50, 12, 2}, {60, 30, 2}, {55, 58, 2}, {45, 82, 1}, {70, 100, 2}, {85, 52, 2}, {100, 46, 1}, {50, 30, 1}},
   {{0, 1}, {1, 2}, {2, 10}, {10, 4}, {3, 10}, {2, 5}, {5, 6}, {6, 7}, {4, 8}, {8, 9}}},
  // Song Ngư
  {14, 14, {{86, 70, 2}, {96, 62, 1}, {100, 78, 2}, {94, 94, 1}, {84, 90, 2}, {65, 80, 2}, {45, 84, 2}, {25, 88, 2}, {5, 96, 3}, {12, 66, 2},
            {20, 40, 2}, {28, 18, 2}, {24, 2, 2}, {36, 6, 1}},
   {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 8}, {8, 9}, {9, 10}, {10, 11}, {11, 12}, {12, 13}}},
};
constexpr float CST_X = 62.0f, CST_Y = 199.0f, CST_W = 116.0f, CST_H = 37.0f;   // khung vẽ chòm sao

const uint8_t BAYER[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
float COS_LUT[256];
float TINT[256], WHITE[256];          // cường độ ảnh -> phần màu neon và phần trắng (lõi ống)
bool  s_lut = false;

// màu neon của linh vật và của tên, theo thứ tự Bạch Dương .. Song Ngư (khớp tools/make_zodiac_art.py)
const uint8_t COL_M[N_SIGN][3] = {{255, 60, 60},  {60, 255, 120},  {190, 255, 60}, {60, 200, 255}, {255, 130, 30}, {120, 255, 180},
                                  {255, 90, 200}, {180, 70, 255},  {255, 100, 60}, {70, 120, 255}, {60, 255, 240}, {140, 110, 255}};
const uint8_t COL_N[N_SIGN][3] = {{255, 170, 60},  {160, 255, 220}, {60, 220, 255},  {220, 230, 255}, {255, 60, 90},   {255, 120, 220},
                                  {120, 200, 255}, {255, 70, 110},  {120, 140, 255}, {90, 255, 200},  {150, 120, 255}, {60, 230, 255}};
const uint8_t COL_D[3] = {225, 238, 255};

inline float fsin(float x) { return COS_LUT[((int)(x * (256.0f / (2 * PI))) - 64) & 255]; }
inline bool skipRow(int y, int rs) { return rs >= 0 && ((y ^ rs) & 1); }
inline float hash1(uint32_t n) {
  n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15;
  return (float)(n & 0xFFFF) * (1.0f / 65535.0f);
}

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

} // namespace

void Zodiac::begin(const uint8_t* art) {
  art_ = art;
  if (!s_lut) {
    for (int i = 0; i < 256; ++i) COS_LUT[i] = cosf(i * (2 * PI / 256.0f));
    for (int v = 0; v < 256; ++v) {
      float g = powf((v < 150 ? v : 150) / 150.0f, 1.6f) * 0.55f;      // quầng sáng
      float k = v <= 150 ? 0.0f : (v >= 200 ? 1.0f : (v - 150) / 50.0f);    // 0 = quầng, 1 = lõi ống
      TINT[v] = g + (1.0f - g) * k;
      WHITE[v] = 0.72f * k;
    }
    s_lut = true;
  }
  t_ = 0; st_ = 0; sign_ = 0;
}

void Zodiac::poke() {
  sign_ = (sign_ + 1) % N_SIGN;
  st_ = 0;
}

void Zodiac::update(float dt) {
  if (dt < 0.0005f) return;
  if (dt > 0.034f) dt = 0.034f;
  t_ += dt; st_ += dt;
  if (st_ >= SHOW_S) { st_ -= SHOW_S; sign_ = (sign_ + 1) % N_SIGN; }
}

// Độ sáng của một ống neon: bật lúc `on`, chập chờn trong `len` giây rồi sáng đều (thở nhẹ, thỉnh thoảng nháy), tắt dần ở cuối
float Zodiac::power(float on, float len, int salt) const {
  float a = st_ - on;
  if (a < 0) return 0;
  float p;
  if (a < len) {
    uint32_t tick = (uint32_t)(a * 22.0f);
    p = hash1(tick * 7919u + salt * 104729u + sign_ * 31u) < 0.25f + 0.75f * a / len ? 1.0f : 0.08f;
  } else {
    p = 0.93f + 0.07f * fsin(t_ * 2.1f + salt);
    uint32_t tick = (uint32_t)(t_ * 16.0f);
    if (hash1(tick * 2654435761u + salt * 97u) < 0.012f) p *= 0.70f;
  }
  float e = SHOW_S - st_;
  if (e < 0.35f) p *= e * (1.0f / 0.35f);
  return p;
}

inline void Zodiac::splatAdd(float x, float y, int r, int g, int b, int rs) {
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

// Vẽ một ảnh cường độ sáng bằng màu neon `col`; yf có phần lẻ (nội suy giữa hai hàng để trôi mượt)
void Zodiac::blit(const uint8_t* src, int w, int h, int x0, float yf, const uint8_t* col, float bright, int rs) {
  if (bright <= 0.01f) return;
  // bảng màu của khung này: cường độ -> RGB
  uint8_t lr[256], lg[256], lb[256];
  for (int v = 0; v < 256; ++v) {
    float r = bright * (col[0] * TINT[v] + (255 - col[0]) * WHITE[v]);
    float g = bright * (col[1] * TINT[v] + (255 - col[1]) * WHITE[v]);
    float b = bright * (col[2] * TINT[v] + (255 - col[2]) * WHITE[v]);
    lr[v] = (uint8_t)(r > 255 ? 255 : r); lg[v] = (uint8_t)(g > 255 ? 255 : g); lb[v] = (uint8_t)(b > 255 ? 255 : b);
  }
  int yi = (int)floorf(yf);
  int f = (int)((yf - yi) * 256.0f);              // ảnh lệch xuống f/256 điểm ảnh
  for (int r = 0; r <= h; ++r) {
    int y = yi + r;
    if (y < 0 || y >= H || skipRow(y, rs)) continue;
    const uint8_t* a = r < h ? src + r * w : nullptr;           // hàng r
    const uint8_t* b = r > 0 ? src + (r - 1) * w : nullptr;     // hàng r - 1
    uint16_t* row = fb_ + y * W + x0;
    const uint8_t* bay = BAYER[y & 3];
    for (int x = 0; x < w; ++x) {
      int va = a ? a[x] : 0, vb = b ? b[x] : 0;
      if (!(va | vb)) continue;
      int v = (va * (256 - f) + vb * f) >> 8;
      if (v < 3) continue;
      int d = bay[(x0 + x) & 3];
      int R = (lr[v] + d) >> 3, G = (lg[v] + (d >> 1)) >> 2, B = (lb[v] + d) >> 3;
      if (R > 31) R = 31;
      if (G > 63) G = 63;
      if (B > 31) B = 31;
      uint32_t c = (uint32_t)((R << 11) | (G << 5) | B);
      row[x] = (uint16_t)((c >> 8) | (c << 8));
    }
  }
}

void Zodiac::draw(int rs) {
  fb_ = g_.buffer();
  for (int y = 0; y < H; ++y)
    if (!skipRow(y, rs)) memset(fb_ + y * W, 0, W * sizeof(uint16_t));
  if (!art_) return;

  const uint8_t* base = art_ + sign_ * SIGN_BYTES;
  const uint8_t* cm = COL_M[sign_];
  const uint8_t* cn = COL_N[sign_];
  const float pm = power(0.12f, 0.75f, 1), pn = power(0.55f, 0.55f, 2), pd = power(0.95f, 0.40f, 3);

  blit(base, MW, MH, (W - MW) / 2, 4.0f + 2.0f * fsin(t_ * 1.1f), cm, pm, rs);
  blit(base + MW * MH, NW, NH, (W - NW) / 2, 132.0f, cn, pn, rs);
  blit(base + MW * MH + NW * NH, DW, DH, (W - DW) / 2, 167.0f, COL_D, pd * 0.92f, rs);

  // chòm sao của cung: sao hiện lần lượt, rồi các nét nối chạy ra
  {
    const Cst& c = CST[sign_];
    const float t0 = 1.25f, fade = power(t0, 0.01f, 5);
    for (int i = 0; i < c.m; ++i) {
      int a = c.line[i][0], b = c.line[i][1];
      float ta = st_ - (t0 + 0.10f * (a > b ? a : b) + 0.10f);
      if (ta <= 0) continue;
      float k = ta * 3.0f;                                      // nét mọc dài dần trong 1/3 giây
      if (k > 1) k = 1;
      float x0 = CST_X + c.star[a][0] * (CST_W / 100.0f), y0 = CST_Y + c.star[a][1] * (CST_H / 100.0f);
      float x1 = CST_X + c.star[b][0] * (CST_W / 100.0f), y1 = CST_Y + c.star[b][1] * (CST_H / 100.0f);
      float dx = (x1 - x0) * k, dy = (y1 - y0) * k;
      float len = sqrtf(dx * dx + dy * dy);
      int n = (int)len + 1;
      float I = fade * 0.45f * len / n;
      float run = t_ * 0.55f + i * 0.37f;                       // đốm sáng chạy dọc nét nối
      run = (run - floorf(run)) * 1.5f - 0.25f;
      for (int q = 0; q < n; ++q) {
        float u = (float)q / n, g = 1.0f - fabsf(u - run) * 7.0f;
        float J = I * (1.0f + (g > 0 ? 2.2f * g : 0.0f));
        splatAdd(x0 + dx * u, y0 + dy * u, (int)(cm[0] * J), (int)(cm[1] * J), (int)(cm[2] * J), rs);
      }
    }
    for (int i = 0; i < c.n; ++i) {
      float ta = st_ - (t0 + 0.10f * i);
      if (ta <= 0) continue;
      float pop = ta < 0.25f ? 1.0f + 1.2f * (1.0f - ta * 4.0f) : 1.0f;                 // loé lên lúc vừa hiện
      // lấp lánh: hai nhịp chồng nhau + thỉnh thoảng loé thành tia dài
      float tw = 0.72f + 0.30f * fsin(t_ * (3.1f + 0.53f * i) + i * 2.1f) + 0.22f * fsin(t_ * (7.3f + 0.9f * i) + i * 4.7f);
      float gl = 0;
      {
        float gt = t_ * 1.4f + i * 0.61f;                        // mỗi ngôi sao có lịch loé riêng
        uint32_t tick = (uint32_t)gt;
        if (hash1(tick * 7919u + i * 131u + sign_ * 977u) < 0.34f) {
          float f = gt - tick;
          gl = f < 0.5f ? f * 2.0f : 2.0f - f * 2.0f;
          gl *= gl;
        }
      }
      float I = fade * pop * (tw + 1.3f * gl) * (0.70f + 0.28f * c.star[i][2]);
      float x = CST_X + c.star[i][0] * (CST_W / 100.0f), y = CST_Y + c.star[i][1] * (CST_H / 100.0f);
      int R = (int)((cn[0] + 510) * (1.0f / 3) * I), G = (int)((cn[1] + 510) * (1.0f / 3) * I), B = (int)((cn[2] + 510) * (1.0f / 3) * I);
      splatAdd(x, y, R, G, B, rs);
      splatAdd(x + 0.5f, y + 0.5f, R / 2, G / 2, B / 2, rs);
      // cánh sao: dài theo độ sáng của sao và theo lúc loé
      float L = (c.star[i][2] - 1) * 0.9f + 4.5f * gl + 0.8f * (tw - 0.7f);
      for (float q = 1.0f; q <= L; q += 1.0f) {
        float k = 0.60f * (1.0f - q / (L + 1.0f));
        int r2 = (int)(R * k), g2 = (int)(G * k), b2 = (int)(B * k);
        splatAdd(x + q, y, r2, g2, b2, rs); splatAdd(x - q, y, r2, g2, b2, rs);
        splatAdd(x, y + q, r2, g2, b2, rs); splatAdd(x, y - q, r2, g2, b2, rs);
      }
      if (gl > 0.3f) {                                           // lúc loé mạnh: thêm bốn tia chéo ngắn
        int r2 = (int)(R * 0.35f * gl), g2 = (int)(G * 0.35f * gl), b2 = (int)(B * 0.35f * gl);
        splatAdd(x + 1, y + 1, r2, g2, b2, rs); splatAdd(x - 1, y + 1, r2, g2, b2, rs);
        splatAdd(x + 1, y - 1, r2, g2, b2, rs); splatAdd(x - 1, y - 1, r2, g2, b2, rs);
      }
    }
  }
  // sao lấp lánh quanh linh vật (vị trí đổi theo cung)
  for (int i = 0; i < 12; ++i) {
    uint32_t h = (uint32_t)(sign_ * 131 + i * 17 + 5);
    float a = hash1(h) * 2 * PI, rr = 66.0f + 30.0f * hash1(h + 1000);
    float x = 120.0f + rr * cosf(a), y = 68.0f + rr * 0.80f * sinf(a);
    if (y > 128.0f || y < 3.0f) continue;            // không đè lên chữ
    float tw = fsin(t_ * (1.5f + 2.0f * hash1(h + 2000)) + i * 1.7f);
    if (tw < 0.1f) continue;
    float I = pm * tw * tw;
    int R = (int)((cn[0] + 255) * 0.5f * I), G = (int)((cn[1] + 255) * 0.5f * I), B = (int)((cn[2] + 255) * 0.5f * I);
    splatAdd(x, y, R, G, B, rs);
    float L = 1.0f + 2.2f * tw;                       // bốn cánh sao
    for (float q = 1.0f; q <= L; q += 1.0f) {
      float k = 0.55f * (1.0f - q / (L + 1.0f));
      int r2 = (int)(R * k), g2 = (int)(G * k), b2 = (int)(B * k);
      splatAdd(x + q, y, r2, g2, b2, rs); splatAdd(x - q, y, r2, g2, b2, rs);
      splatAdd(x, y + q, r2, g2, b2, rs); splatAdd(x, y - q, r2, g2, b2, rs);
    }
  }
}

} // namespace zodiac
