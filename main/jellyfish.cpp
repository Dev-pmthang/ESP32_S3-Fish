#include "jellyfish.hpp"
#include <math.h>
#include <string.h>

namespace jelly {
namespace {

constexpr float PI  = 3.14159265f;
constexpr float R0  = 58.0f;     // bán kính chuông lúc thả lỏng
constexpr float H0  = 52.0f;     // chiều cao chuông lúc thả lỏng
constexpr float S   = R0 / 40.0f;   // hệ số phóng các chi tiết theo cỡ chuông
constexpr bool  GLOW_HALO = false; // quầng sáng mờ quanh thân (tắt: viền sứa sắc nét trên nền đen)
constexpr bool  OCEAN_BG = false;  // true: nền xanh đại dương + tia nắng + tuyết biển; false: nền đen tuyệt đối
constexpr float ELL = 0.20f;     // độ dẹt của vành chuông (nhìn hơi chếch từ trên)
constexpr float LAG = 0.10f;     // vành chuông co trễ hơn đỉnh (phần chu kỳ)
constexpr float CX  = 120.0f;    // vị trí con sứa trên màn hình khi đứng yên
constexpr float CY  = 76.0f;
constexpr int   CANALS = 16;     // số ống xuyên tâm trên chuông

const uint8_t BAYER[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};

float COS_LUT[256];
float ASIN_LUT[66];   // asin(rho) tính theo đơn vị pha của sọc ống xuyên tâm
float SQ_LUT[66];     // sqrt(1 - rho^2)
float DOME_LUT[258];  // biên dạng vòm chuông theo t
int   ARM_PROF[33];   // biên dạng ngang của tay miệng: mép sáng, giữa trong mờ, rìa mềm (8.8)
bool  s_lut = false;

uint32_t s_rng = 0x9E3779B9u;
float frand() {
  s_rng ^= s_rng << 13; s_rng ^= s_rng >> 17; s_rng ^= s_rng << 5;
  return (float)(s_rng & 0xFFFFFF) * (1.0f / 16777216.0f);
}

inline float lerp(float a, float b, float m) { return a + (b - a) * m; }

// Chu kỳ co bóp: co nhanh (25%), thả chậm (75%)
float cfun(float tau) {
  if (tau <= 0 || tau >= 1) return 0;
  if (tau < 0.25f) { float s = tau * 4.0f; return s * s * (3 - 2 * s); }
  float s = (tau - 0.25f) * (1.0f / 0.75f);
  return 1 - s * s * (3 - 2 * s);
}

// Bán kính chuông tại t (0 = đỉnh, 1 = vành) với mức co cl
float profile(float t, float cl) {
  float ft = t * 256.0f;
  int di = (int)ft;
  float dome = DOME_LUT[di] + (DOME_LUT[di + 1] - DOME_LUT[di]) * (ft - di);
  float t2 = t * t;
  return R0 * dome * (1.0f + 0.10f * (1 - cl) * t2 * t2 - 0.36f * cl * t2);
}

inline void addRaw(uint16_t* p, int d, int r, int g, int b) {
  uint32_t s = *p, v = ((s >> 8) | (s << 8)) & 0xFFFF;
  int R = (int)(v >> 11) + ((r + d) >> 3);
  int G = (int)((v >> 5) & 63) + ((g + (d >> 1)) >> 2);
  int B = (int)(v & 31) + ((b + d) >> 3);
  if (R > 31) R = 31;
  if (G > 63) G = 63;
  if (B > 31) B = 31;
  v = (uint32_t)((R << 11) | (G << 5) | B);
  *p = (uint16_t)((v >> 8) | (v << 8));
}

// sin/cos nhanh qua bảng (đủ mịn cho chuyển động của dòng nước)
inline float fsin(float x) { return COS_LUT[((int)(x * (256.0f / (2 * PI))) - 64) & 255]; }
inline float fcos(float x) { return COS_LUT[(int)(x * (256.0f / (2 * PI))) & 255]; }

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

void initLut() {
  if (s_lut) return;
  for (int i = 0; i < 256; ++i) COS_LUT[i] = cosf(i * (2 * PI / 256.0f));
  for (int i = 0; i < 66; ++i) {
    float rho = i > 64 ? 1.0f : i / 64.0f;
    ASIN_LUT[i] = asinf(rho) * (CANALS * 256.0f / (2 * PI));
    SQ_LUT[i]   = sqrtf(1.0f - rho * rho);
  }
  for (int i = 0; i < 258; ++i) {
    float t = i > 256 ? 1.0f : i / 256.0f;
    DOME_LUT[i] = powf(1.0f - powf(1.0f - t, 2.3f), 0.55f);
  }
  for (int q = 0; q <= 32; ++q) {
    float f = q / 32.0f, f4 = f * f * f * f, p = 0.13f + 0.87f * f4 * f4;
    if (f > 0.90f) p *= (1.0f - f) * 10.0f;
    ARM_PROF[q] = (int)(p * 256.0f);
  }
  s_lut = true;
}

} // namespace

// ------------------------------------------------------------ pha màu
// rs < 0: vẽ mọi hàng; rs = 0/1: chỉ vẽ hàng chẵn/lẻ (hai nhân CPU chia đôi khung hình)
static inline bool skipRow(int y, int rs) { return rs >= 0 && ((y ^ rs) & 1); }

// Cộng sáng (có dither) lên điểm ảnh hiện có
inline void Jellyfish::addPx(int x, int y, int r, int g, int b, int rs) {
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H || skipRow(y, rs)) return;
  addRaw(fb_ + y * W + x, BAYER[y & 3][x & 3], r, g, b);
}

// Lấy sáng hơn giữa điểm ảnh hiện có và (nền + màu): các nét chồng nhau không bị cộng dồn
inline void Jellyfish::lightPx(int x, int y, int r, int g, int b, int rs) {
  if ((unsigned)x >= (unsigned)W || (unsigned)y >= (unsigned)H || skipRow(y, rs)) return;
  int d = BAYER[y & 3][x & 3];
  int R = (bgR_[y] + r + d) >> 3, G = (bgG_[y] + g + (d >> 1)) >> 2, B = (bgB_[y] + b + d) >> 3;
  if (R > 31) R = 31;
  if (G > 63) G = 63;
  if (B > 31) B = 31;
  uint16_t* p = fb_ + y * W + x;
  uint32_t s = *p, v = ((s >> 8) | (s << 8)) & 0xFFFF;
  int cr = (int)(v >> 11), cg = (int)((v >> 5) & 63), cb = (int)(v & 31);
  if (cr > R) R = cr;
  if (cg > G) G = cg;
  if (cb > B) B = cb;
  v = (uint32_t)((R << 11) | (G << 5) | B);
  *p = (uint16_t)((v >> 8) | (v << 8));
}

// Chấm sáng 2x2 cộng dồn: mẫu cách đều theo chiều dài nên nét sáng đều ở mọi góc nghiêng
inline void Jellyfish::splatAdd(float x, float y, int r, int g, int b, int rs) {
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

// ------------------------------------------------------------ khởi tạo
void Jellyfish::begin() {
  initLut();

  // Nền đại dương: xanh thẳm phía trên, tối dần về đáy
  for (int y = 0; y < H; ++y) {
    float f = y / (float)(H - 1);
    float k = (1 - f) * (1 - f);
    int r = 0, g = 0, b = 0;
    if (OCEAN_BG) { r = (int)(0.5f + 3.0f * k); g = (int)(3.0f + 25.0f * k); b = (int)(9.0f + 46.0f * k); }
    bgR_[y] = (uint8_t)r; bgG_[y] = (uint8_t)g; bgB_[y] = (uint8_t)b;
    for (int x = 0; x < 4; ++x) {
      int d = BAYER[y & 3][x];
      uint32_t v = (uint32_t)((((r + d) >> 3) << 11) | (((g + (d >> 1)) >> 2) << 5) | ((b + d) >> 3));
      bgPat_[y][x] = (uint16_t)((v >> 8) | (v << 8));
    }
    float rf = 1.0f - y / 185.0f;
    rayFade_[y] = rf > 0 ? rf * sqrtf(rf) : 0;
  }

  for (int i = 0; i < N_RAY; ++i) {
    ray_[i].x0    = 30.0f + i * 62.0f + frand() * 24.0f;
    ray_[i].slope = -0.34f + frand() * 0.10f;
    ray_[i].w0    = 7.0f + frand() * 8.0f;
    ray_[i].amp   = 24.0f + frand() * 14.0f;
    ray_[i].freq  = 0.25f + frand() * 0.35f;
    ray_[i].ph    = frand() * 6.28f;
  }
  for (int i = 0; i < N_SNOW; ++i) {
    snow_[i].x  = frand() * W;
    snow_[i].y  = frand() * H;
    snow_[i].z  = i < N_SNOW - 10 ? 0.25f + frand() * 0.65f : 1.3f + frand() * 0.8f;
    snow_[i].ph = frand() * 6.28f;
  }

  t_ = 0; px_ = py_ = vx_ = vy_ = camX_ = camY_ = 0;
  theta_ = 0; rot_ = 0; pt_ = 0; period_ = 3.6f; resting_ = false; pulsesLeft_ = 4;
  c_ = cPrev_ = dcdt_ = flash_ = 0; boost_ = 1;
  buildBell();

  for (int j = 0; j < N_TENT; ++j) {
    Chain& c = tent_[j];
    c.seg = 7.4f + frand() * 2.8f;
    c.seed = frand() * 6.28f;
    float ax, ay, dep;
    tentAnchor(j, ax, ay, dep);
    for (int i = 0; i < MAX_NODES; ++i) { c.x[i] = ax; c.y[i] = ay + i * c.seg; c.vx[i] = c.vy[i] = 0; }
  }
  for (int k = 0; k < N_ARM; ++k) {
    Chain& c = arm_[k];
    c.seg = ((k & 1) ? 5.3f : 6.9f) * S + frand() * 1.2f;
    c.seed = frand() * 6.28f;
    float ax, ay;
    armAnchor(k, ax, ay);
    for (int i = 0; i < MAX_NODES; ++i) { c.x[i] = ax; c.y[i] = ay + i * c.seg; c.vx[i] = c.vy[i] = 0; }
  }
}

void Jellyfish::poke() {
  flash_ = 1.0f;
  resting_ = false;
  pt_ = 0;
  period_ = 2.4f;
  boost_ = 1.5f;
  if (pulsesLeft_ < 3) pulsesLeft_ = 3;
}

// ------------------------------------------------------------ hình dạng chuông
void Jellyfish::buildBell() {
  const float tau = resting_ ? 2.0f : pt_ / period_;
  c_ = cfun(tau);
  Hb_ = H0 * (1.0f + 0.24f * cfun(tau - LAG * 0.5f));
  Rm_ = profile(1.0f, cfun(tau - LAG));
  vmax_ = Hb_ + ELL * Rm_;
  vstep_ = vmax_ / (NS - 1);
  const float ti = 0.42f - 0.08f * c_;          // đỉnh khoang rỗng bên trong chuông

  for (int i = 0; i < NS; ++i) {
    float v = i * vstep_, R, Ri;
    if (v <= Hb_) {
      float t = v / Hb_;
      R = profile(t, cfun(tau - LAG * t));
      if (t > ti) {
        float q = (1 - t) / (1 - ti);
        Ri = R * 0.89f * sqrtf(1.0f - q * q);
      } else Ri = 0;
    } else {
      float q = (v - Hb_) / (ELL * Rm_);
      float s = 1.0f - q * q;
      R = Rm_ * (s > 0 ? sqrtf(s) : 0);
      Ri = R * 0.89f;
    }
    Rt_[i] = R; Rit_[i] = Ri;
    invRt_[i]  = 1.0f / (R > 0.6f ? R : 0.6f);
    invRit_[i] = 1.0f / (Ri > 0.6f ? Ri : 0.6f);
  }
  Rt_[NS - 1] = 0; Rt_[NS] = 0; Rit_[NS] = 0; invRt_[NS] = invRt_[NS - 1]; invRit_[NS] = invRit_[NS - 1];
  for (int i = 0; i < NS; ++i) {
    float sl = (Rt_[i + 1] - Rt_[i]) / vstep_;
    nrm_[i] = 1.0f / sqrtf(1.0f + sl * sl);
  }
  nrm_[NS] = nrm_[NS - 1];
  buildFrame();
}

// Hệ trục thân và vị trí đỉnh/vành chuông (phụ thuộc vị trí hiện tại)
void Jellyfish::buildFrame() {
  float th = theta_ + 0.03f * sinf(t_ * 0.8f);
  float sn = sinf(th), cs = cosf(th);
  dX_ = -sn; dY_ = cs; rX_ = cs; rY_ = sn;
  mX_ = px_ + dX_ * (0.45f * H0);  mY_ = py_ + dY_ * (0.45f * H0);
  apexX_ = mX_ - dX_ * Hb_;        apexY_ = mY_ - dY_ * Hb_;
}

void Jellyfish::tentAnchor(int j, float& x, float& y, float& depth) const {
  float ph = j * (2 * PI / N_TENT) + rot_;
  float s = sinf(ph), cz = cosf(ph);
  float a = Rm_ * 0.96f * s, b = ELL * Rm_ * 0.96f * cz;
  x = mX_ + rX_ * a + dX_ * b;
  y = mY_ + rY_ * a + dY_ * b;
  depth = cz;
}

void Jellyfish::armAnchor(int k, float& x, float& y) const {
  float ph = k * (PI / 2) + rot_ + 0.6f;
  float a = 8.0f * S * (1.0f - 0.35f * c_) * sinf(ph), b = (0.30f - 0.13f * c_) * H0 + 2.0f * S * cosf(ph);
  x = px_ + rX_ * a + dX_ * b;
  y = py_ + rY_ * a + dY_ * b;
}

// Chuỗi mềm: lực cản nước mạnh + ràng buộc độ dài kiểu "bám theo mắt xích trước"
void Jellyfish::simChain(Chain& c, int n, float ax, float ay, float dt, float drag, float grav,
                         float restX, float restY, float stiff, float wave) {
  const float damp = expf(-drag * dt), inv = 1.0f / dt;
  const float jet = 40.0f * (dcdt_ > 0 ? dcdt_ : 0);
  c.x[0] = ax; c.y[0] = ay; c.vx[0] = c.vy[0] = 0;
  float fall = 1.0f;
  for (int i = 1; i < n; ++i) {
    float x = c.x[i], y = c.y[i];
    float fx = 9.0f * fsin(y * 0.016f + t_ * 0.28f + c.seed) + 4.0f * fsin(y * 0.040f - t_ * 0.45f + c.seed * 2.3f);
    float fy = 3.0f * fcos(x * 0.030f + t_ * 0.20f + c.seed);
    fall *= 0.72f;
    float axl = fx + jet * fall * dX_;
    float ayl = fy + grav + jet * fall * dY_;
    if (wave > 0) {
      // sóng ngang lan từ gốc xuống ngọn, càng xa gốc càng mạnh (dải lụa phất phơ)
      float wv = wave * (0.25f + 0.75f * i / (float)(n - 1)) *
                 (fsin(i * 0.95f - t_ * 1.55f + c.seed) + 0.5f * fsin(i * 1.7f - t_ * 2.3f + c.seed * 1.9f));
      axl += rX_ * wv; ayl += rY_ * wv;
    }
    float vx = (c.vx[i] + axl * dt) * damp, vy = (c.vy[i] + ayl * dt) * damp;
    float nx = x + vx * dt, ny = y + vy * dt;
    // độ cứng uốn: kéo nhẹ về hướng kéo dài của đoạn trước (gốc thì theo hướng buông của thân)
    float sx = i > 1 ? c.x[i - 1] - c.x[i - 2] : restX * c.seg, sy = i > 1 ? c.y[i - 1] - c.y[i - 2] : restY * c.seg;
    float kb = (i == 1 ? 4.0f : 1.0f) * stiff * dt;
    if (kb > 0.5f) kb = 0.5f;
    nx += (c.x[i - 1] + sx - nx) * kb; ny += (c.y[i - 1] + sy - ny) * kb;
    float ddx = nx - c.x[i - 1], ddy = ny - c.y[i - 1];
    float l = sqrtf(ddx * ddx + ddy * ddy);
    if (l > 0.001f) { float s = c.seg / l; nx = c.x[i - 1] + ddx * s; ny = c.y[i - 1] + ddy * s; }
    vx = (nx - x) * inv; vy = (ny - y) * inv;
    // chặn vận tốc do ràng buộc bơm vào
    float v2 = vx * vx + vy * vy;
    if (v2 > 70.0f * 70.0f) { float s = 70.0f / sqrtf(v2); vx *= s; vy *= s; }
    c.x[i] = nx; c.y[i] = ny; c.vx[i] = vx; c.vy[i] = vy;
  }
}

// ------------------------------------------------------------ mô phỏng
void Jellyfish::update(float dt) {
  if (dt < 0.0005f) return;
  if (dt > 0.034f) dt = 0.034f;
  t_ += dt;

  // Nhịp co bóp: vài nhịp liên tiếp rồi nghỉ, thả trôi
  if (resting_) {
    rest_ -= dt;
    if (rest_ <= 0) { resting_ = false; pt_ = 0; period_ = 3.4f + 1.2f * frand(); }
  } else {
    pt_ += dt;
    if (pt_ >= period_ * (1.0f + LAG)) {
      boost_ = 1.0f;
      if (--pulsesLeft_ <= 0) {
        resting_ = true;
        rest_ = 1.5f + 2.5f * frand();
        pulsesLeft_ = 3 + (int)(frand() * 5.0f);
      } else {
        pt_ = 0;
        period_ = 3.4f + 1.2f * frand();
      }
    }
  }

  // Hướng bơi lượn chậm, xoay mạnh hơn khi đang co
  float tgt = 0.13f * sinf(t_ * 0.09f) + 0.08f * sinf(t_ * 0.23f + 1.3f);
  float rate = (0.45f + 2.4f * c_) * dt;
  theta_ += (tgt - theta_) * (rate > 1 ? 1 : rate);
  rot_ += dt * (0.07f + 0.03f * sinf(t_ * 0.07f));
  if (rot_ > 2 * PI) rot_ -= 2 * PI;

  buildBell();
  float dc = c_ - cPrev_;
  cPrev_ = c_;
  dcdt_ = dc / dt;

  // Lực đẩy: co thì phóng tới, giãn thì lùi nhẹ; chìm chậm khi nghỉ
  float k = dc > 0 ? 34.0f * boost_ : 3.0f;
  vx_ += -dX_ * k * dc;
  vy_ += -dY_ * k * dc;
  vy_ += 4.0f * dt;
  float dr = expf(-1.0f * dt);
  vx_ *= dr; vy_ *= dr;
  px_ += vx_ * dt; py_ += vy_ * dt;

  float cl = 1.0f - expf(-3.0f * dt);
  camX_ += (px_ - camX_) * cl;
  camY_ += (py_ - camY_) * cl;
  flash_ *= expf(-2.4f * dt);

  buildFrame();   // cập nhật lại khung thân sau khi di chuyển

  for (int j = 0; j < N_TENT; ++j) {
    float ax, ay, dep;
    tentAnchor(j, ax, ay, dep);
    // hướng buông ở gốc: xuôi theo thân, hơi xoè ra ngoài
    float side = sinf(j * (2 * PI / N_TENT) + rot_) * (0.55f - 0.35f * c_);
    float qx = dX_ + rX_ * side, qy = dY_ + rY_ * side;
    float ql = 1.0f / sqrtf(qx * qx + qy * qy);
    simChain(tent_[j], TENT_NODES, ax, ay, dt, 5.0f, 7.0f, qx * ql, qy * ql, 9.0f, 0.0f);
  }
  for (int a = 0; a < N_ARM; ++a) {
    float ax, ay;
    armAnchor(a, ax, ay);
    // khi thả lỏng các tay xoè ra, khi co thì khép lại và bị dòng nước hút theo
    float side = sinf(a * (PI / 2) + rot_ + 0.6f) * (0.50f - 0.42f * c_);
    float qx = dX_ + rX_ * side, qy = dY_ + rY_ * side;
    float ql = 1.0f / sqrtf(qx * qx + qy * qy);
    simChain(arm_[a], ARM_NODES, ax, ay, dt, 3.2f, 8.0f, qx * ql, qy * ql, 3.5f, 46.0f);
  }

  for (int i = 0; i < N_SNOW; ++i) {
    Snow& s = snow_[i];
    s.y += (2.0f + 3.0f * s.z) * dt;
    s.x += sinf(t_ * 0.5f + s.ph) * 2.5f * s.z * dt;
  }
}

// ------------------------------------------------------------ vẽ nền
void Jellyfish::drawBackground(int rs) {
  for (int y = 0; y < H; ++y) {
    if (skipRow(y, rs)) continue;
    uint16_t* p = fb_ + y * W;
    const uint16_t a = bgPat_[y][0], b = bgPat_[y][1], c = bgPat_[y][2], d = bgPat_[y][3];
    for (int x = 0; x < W; x += 4) { p[0] = a; p[1] = b; p[2] = c; p[3] = d; p += 4; }
  }
}

void Jellyfish::drawRays(int rs) {
  float amp[N_RAY], xo[N_RAY];
  for (int i = 0; i < N_RAY; ++i) {
    const Ray& r = ray_[i];
    amp[i] = r.amp * (0.55f + 0.45f * sinf(t_ * r.freq + r.ph));
    xo[i]  = r.x0 + 10.0f * sinf(t_ * 0.13f + r.ph * 1.7f) - camX_ * 0.15f;
  }
  // Gom cường độ các tia vào bộ đệm một hàng rồi ghi thẳng (nền + tia), không cần đọc lại điểm ảnh
  int acc[W];
  memset(acc, 0, sizeof(acc));
  for (int y = 0; y < 170; ++y) {
    if (skipRow(y, rs)) continue;
    float fade = rayFade_[y];
    int mn = W, mx = -1;
    for (int i = 0; i < N_RAY; ++i) {
      float A = amp[i] * fade;
      if (A < 3.0f) continue;
      float cx = xo[i] + ray_[i].slope * y;
      float hw = ray_[i].w0 + y * 0.085f;
      int xs = (int)(cx - hw) + 1, xe = (int)(cx + hw), xm = (int)cx;
      if (xe < 0 || xs > W - 1) continue;
      float slope = A / hw;
      int k = (int)(slope * 256.0f);
      int I = (int)((A - (cx - xs) * slope) * 256.0f);
      int x = xs;
      if (x < 0) { I += k * (-x); x = 0; }
      if (xe > W - 1) xe = W - 1;
      if (x < mn) mn = x;
      if (xe > mx) mx = xe;
      int xl = xm < xe ? xm : xe;
      for (; x <= xl; ++x, I += k) if (I > 0) acc[x] += I;
      I = (int)((A - (x - cx) * slope) * 256.0f);
      for (; x <= xe; ++x, I -= k) if (I > 0) acc[x] += I;
    }
    if (mx < mn) continue;
    uint16_t* row = fb_ + y * W;
    const uint8_t* bay = BAYER[y & 3];
    const int r0 = bgR_[y], g0 = bgG_[y], b0 = bgB_[y];
    for (int x = mn; x <= mx; ++x) {
      int v = acc[x] >> 8;
      acc[x] = 0;
      if (v <= 0) continue;
      if (v > 150) v = 150;
      int d = bay[x & 3];
      uint32_t c = (uint32_t)((((r0 + ((v * 3) >> 4) + d) >> 3) << 11) | (((g0 + ((v * 11) >> 4) + (d >> 1)) >> 2) << 5) |
                              ((b0 + v + d) >> 3));
      row[x] = (uint16_t)((c >> 8) | (c << 8));
    }
  }
}

void Jellyfish::drawSnow(bool nearLayer, int rs) {
  const float invW = 1.0f / W, invH = 1.0f / H;
  int i0 = nearLayer ? N_SNOW - 10 : 0, i1 = nearLayer ? N_SNOW : N_SNOW - 10;
  for (int i = i0; i < i1; ++i) {
    const Snow& s = snow_[i];
    float x = s.x - camX_ * s.z, y = s.y - camY_ * s.z;
    x -= floorf(x * invW) * W;
    y -= floorf(y * invH) * H;
    float tw = 0.65f + 0.35f * sinf(t_ * 1.3f + s.ph * 5.0f);
    if (!nearLayer) {
      int I = (int)((30.0f + 95.0f * s.z) * tw);
      float flx = floorf(x), fly = floorf(y);
      int ix = (int)flx, iy = (int)fly;
      int fx = (int)((x - flx) * 256.0f), fy = (int)((y - fly) * 256.0f);
      int w[4] = {(256 - fx) * (256 - fy), fx * (256 - fy), (256 - fx) * fy, fx * fy};
      for (int q = 0; q < 4; ++q) {
        int v = (I * w[q]) >> 16;
        addPx(ix + (q & 1), iy + (q >> 1), (v * 5) >> 3, (v * 7) >> 3, v, rs);
      }
    } else {
      // hạt gần ống kính: mờ nhoè, to hơn
      int I = (int)(26.0f * tw);
      int ix = (int)x, iy = (int)y;
      for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
          int d2 = dx * dx + dy * dy;
          if (d2 > 5) continue;
          int v = I * (6 - d2) / 6;
          addPx(ix + dx, iy + dy, v >> 1, (v * 7) >> 3, v, rs);
        }
    }
  }
}

// ------------------------------------------------------------ xúc tu và tay miệng
void Jellyfish::drawTentacle(const Chain& c, float depth, int idx, int rs) {
  const float ox = CX - camX_, oy = CY - camY_;
  const float m = 0.5f + 0.5f * sinf(t_ * 0.10f);
  const float bright = (0.72f + 0.28f * depth) * (1.05f + 0.40f * c_ + 1.0f * flash_);
  const float br = lerp(120, 200, m), bg = lerp(245, 215, m), bb = 255.0f;
  const float tr = lerp(20, 130, m), tg = lerp(90, 50, m), tb = 255.0f;
  const int n = TENT_NODES;
  const float invN = 1.0f / (n - 1);
  const float beadPh = -t_ * 36.0f + idx * 37.0f;
  const int steps = (int)(c.seg * 1.05f) + 1;
  const float du = 1.0f / steps;
  for (int i = 0; i < n - 1; ++i) {
    int i0 = i > 0 ? i - 1 : 0, i3 = i + 2 < n ? i + 2 : n - 1;
    float x0 = c.x[i0], y0 = c.y[i0], x1 = c.x[i], y1 = c.y[i], x2 = c.x[i + 1], y2 = c.y[i + 1],
          x3 = c.x[i3], y3 = c.y[i3];
    // Catmull-Rom: p(u) = a + b u + c u^2 + d u^3
    float ax = x1 + ox, bx = 0.5f * (x2 - x0), cxx = 0.5f * (2 * x0 - 5 * x1 + 4 * x2 - x3), dx = 0.5f * (3 * x1 - x0 - 3 * x2 + x3);
    float ay = y1 + oy, by = 0.5f * (y2 - y0), cyy = 0.5f * (2 * y0 - 5 * y1 + 4 * y2 - y3), dy = 0.5f * (3 * y1 - y0 - 3 * y2 + y3);
    float u = 0;
    for (int k = 0; k < steps; ++k, u += du) {
      float x = ax + u * (bx + u * (cxx + u * dx));
      float y = ay + u * (by + u * (cyy + u * dy));
      float s = (i + u) * invN;
      // hạt sáng sinh học chạy dọc xúc tu
      float w = COS_LUT[(int)(s * 620.0f + beadPh) & 255];
      float bead = w > 0 ? w * w : 0;
      bead *= bead; bead *= bead;
      float env = 1.0f - s;
      float I = bright * (env * 0.82f + 0.20f + bead * (0.50f + 0.65f * env));
      splatAdd(x, y, (int)((br + (tr - br) * s) * I), (int)((bg + (tg - bg) * s) * I), (int)((bb + (tb - bb) * s) * I), rs);
    }
  }
}

void Jellyfish::drawArm(const Chain& c, int idx, int rs) {
  const float ox = CX - camX_, oy = CY - camY_;
  const float m = 0.5f + 0.5f * sinf(t_ * 0.10f);
  const float bright = 1.65f + 0.45f * c_ + 1.2f * flash_;
  const float br = lerp(25, 60, m), bg = lerp(150, 190, m), bb = 255.0f;
  const float tr = lerp(70, 150, m), tg = lerp(40, 60, m), tb = 255.0f;
  const int n = ARM_NODES;
  const float invN = 1.0f / (n - 1);
  const float rufPh = -t_ * 62.0f + idx * 70.0f, offPh = -t_ * 46.0f + idx * 90.0f + 64.0f;
  const float twPh = -t_ * 30.0f + idx * 55.0f;
  const int steps = (int)(c.seg * 1.6f) + 1;
  const float du = 1.0f / steps, il = 1.0f / c.seg;
  const int* prof = ARM_PROF;
  for (int i = 0; i < n - 1; ++i) {
    int i0 = i > 0 ? i - 1 : 0, i3 = i + 2 < n ? i + 2 : n - 1;
    float x0 = c.x[i0], y0 = c.y[i0], x1 = c.x[i], y1 = c.y[i], x2 = c.x[i + 1], y2 = c.y[i + 1],
          x3 = c.x[i3], y3 = c.y[i3];
    float nx = -(y2 - y1) * il, ny = (x2 - x1) * il;
    float ax = x1 + ox, bx = 0.5f * (x2 - x0), cxx = 0.5f * (2 * x0 - 5 * x1 + 4 * x2 - x3), dx = 0.5f * (3 * x1 - x0 - 3 * x2 + x3);
    float ay = y1 + oy, by = 0.5f * (y2 - y0), cyy = 0.5f * (2 * y0 - 5 * y1 + 4 * y2 - y3), dy = 0.5f * (3 * y1 - y0 - 3 * y2 + y3);
    const int snx = (int)(nx * 0.8f * 256.0f), sny = (int)(ny * 0.8f * 256.0f);   // bước ngang 0.8 px (8.8)
    float u = 0;
    for (int k = 0; k < steps; ++k, u += du) {
      float x = ax + u * (bx + u * (cxx + u * dx));
      float y = ay + u * (by + u * (cyy + u * dy));
      float s = (i + u) * invN;
      // dải xếp nếp: bề rộng nhấp nhô, sóng chạy dần xuống đầu mút
      float ruf = COS_LUT[(int)(s * 430.0f + rufPh) & 255];
      // dải xoắn: bề rộng nhìn thấy thu hẹp rồi mở ra theo góc xoắn chạy dọc tay
      float tw = COS_LUT[(int)(s * 300.0f + twPh) & 255];
      if (tw < 0) tw = -tw;
      float w = S * (1.0f + 6.6f * (1.0f - 0.72f * s) * (0.22f + 0.78f * tw) * (0.70f + 0.30f * ruf));
      float off = 3.4f * S * (0.3f + 0.7f * s) * COS_LUT[(int)(s * 330.0f + offPh) & 255];
      float I0 = bright * (1.0f - 0.68f * s);
      int cr = (int)((br + (tr - br) * s) * I0), cg = (int)((bg + (tg - bg) * s) * I0), cb = (int)((bb + (tb - bb) * s) * I0);
      x += nx * off; y += ny * off;
      int nk = (int)(w * 1.25f) + 1;                       // số bước mỗi bên
      int qs = (int)(32.0f * 256.0f * 0.8f / w);           // bước chỉ số biên dạng (8.8)
      int xc = (int)((x + 0.5f) * 256.0f), yc = (int)((y + 0.5f) * 256.0f);
      for (int j = -nk; j <= nk; ++j) {
        int q = ((j < 0 ? -j : j) * qs) >> 8;
        if (q > 31) continue;
        int pr = prof[q];
        lightPx((xc + j * snx) >> 8, (yc + j * sny) >> 8, (cr * pr) >> 8, (cg * pr) >> 8, (cb * pr) >> 8, rs);
      }
    }
  }
}

// ------------------------------------------------------------ chuông sứa (tô từng điểm ảnh)
void Jellyfish::drawBell(int rs) {
  const float ox = CX - camX_, oy = CY - camY_;
  const float ax = apexX_ + ox, ay = apexY_ + oy;
  const float Rmax = R0 * 1.12f;

  // hộp bao trên màn hình
  float bx0 = 1e9f, bx1 = -1e9f, by0 = 1e9f, by1 = -1e9f;
  for (int q = 0; q < 4; ++q) {
    float u = (q & 1) ? Rmax : -Rmax, v = (q & 2) ? vmax_ : 0;
    float x = ax + rX_ * u + dX_ * v, y = ay + rY_ * u + dY_ * v;
    if (x < bx0) bx0 = x;
    if (x > bx1) bx1 = x;
    if (y < by0) by0 = y;
    if (y > by1) by1 = y;
  }
  int x0 = (int)bx0 - 2, x1 = (int)bx1 + 2, y0 = (int)by0 - 2, y1 = (int)by1 + 2;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > W - 1) x1 = W - 1;
  if (y1 > H - 1) y1 = H - 1;

  const float m = 0.5f + 0.5f * sinf(t_ * 0.10f);
  const float gain = 0.80f + 0.36f * c_ + 1.3f * flash_;
  // thân: xanh chàm ở đỉnh -> xanh ngọc ở vành
  const float topR = lerp(22, 85, m) * gain, topG = lerp(60, 35, m) * gain, topB = lerp(245, 230, m) * gain;
  const float botR = lerp(25, 60, m) * gain, botG = lerp(235, 255, m) * gain, botB = lerp(255, 185, m) * gain;
  const float dBR = botR - topR, dBG = botG - topG, dBB = botB - topB;
  const float rimR = lerp(60, 255, m) * gain, rimG = lerp(255, 90, m) * gain, rimB = lerp(215, 230, m) * gain;
  const float gonR = 255 * gain, gonG = lerp(60, 85, m) * gain, gonB = lerp(200, 255, m) * gain;
  // lõi ấm phát sáng từ trong thân
  const float coreR = lerp(255, 190, m) * gain, coreG = lerp(45, 70, m) * gain, coreB = lerp(170, 235, m) * gain;
  const float coreV = 0.42f * Hb_, coreK = 0.26f + 0.34f * c_;
  const float icu2 = 1.0f / (0.60f * R0 * 0.60f * R0), icv2 = 1.0f / (0.44f * Hb_ * 0.44f * Hb_);
  const float cvMax = 0.44f * Hb_;
  const int iriT = (int)(t_ * 42.0f);
  const float canK = 150.0f * gain;

  const float invStep = 1.0f / vstep_, invHb = 1.0f / Hb_, invRm = 1.0f / Rm_;
  const float eRm = ELL * Rm_;
  const float rimV0 = Hb_ - eRm - 3.0f * S;
  const int rotI = (int)(rot_ * (CANALS * 256.0f / (2 * PI)));

  // điểm bóng ướt trên vòm
  const float hcu = -0.36f * R0, hcv = 0.21f * Hb_;
  const float ihu2 = 1.0f / (0.30f * R0 * 0.30f * R0), ihv2 = 1.0f / (0.13f * Hb_ * 0.13f * Hb_);
  const float hvMax = 0.13f * Hb_;

  // 4 tuyến sinh dục hình vành khuyên, xoay theo thân
  float gu[4], gv[4], gia2[4], gw[4];
  const float vg = 0.34f * Hb_, rg = 0.17f * R0 * (1.0f - 0.25f * c_);
  const float gib2 = 1.0f / (4.0f * S * 4.0f * S);
  for (int k = 0; k < 4; ++k) {
    float ph = k * (PI / 2) + rot_ + 0.4f;
    float s = sinf(ph), cz = cosf(ph);
    gu[k] = rg * s;
    gv[k] = vg + ELL * rg * cz;
    float a = 7.0f * S * (0.50f + 0.50f * fabsf(cz));
    gia2[k] = 1.0f / (a * a);
    gw[k] = 0.42f + 0.12f * cz;
  }
  const float gBand = 8.0f * S + ELL * rg, gUmax = rg + 9.0f * S;

  for (int y = y0; y <= y1; ++y) {
    if (skipRow(y, rs)) continue;
    float ddx = x0 - ax + 0.5f, ddy = y - ay + 0.5f;
    float u = ddx * rX_ + ddy * rY_ - rX_, v = ddx * dX_ + ddy * dY_ - dX_;
    uint16_t* row = fb_ + y * W;
    const uint8_t* bay = BAYER[y & 3];
    // thu hẹp đoạn cần xét trên hàng này: |u| <= Rmax và 0 <= v <= vmax
    int xa = x0, xb = x1;
    {
      float ub = u + rX_, vb = v + dX_;                  // giá trị tại x0
      float ta = (-Rmax - ub) / rX_, tb = (Rmax - ub) / rX_;
      if (dX_ > 0.02f || dX_ < -0.02f) {
        float va = -vb / dX_, vc = (vmax_ - vb) / dX_;
        if (va > vc) { float tmp = va; va = vc; vc = tmp; }
        if (va > ta) ta = va;
        if (vc < tb) tb = vc;
      } else if (vb < -1.0f || vb > vmax_ + 1.0f) continue;
      if (tb < ta) continue;
      int ia = (int)ta - 1, ib = (int)tb + 2;
      if (ia > 0) xa = x0 + ia;
      if (x0 + ib < xb) xb = x0 + ib;
      if (xa > xb) continue;
      u += rX_ * (xa - x0); v += dX_ * (xa - x0);
    }
    for (int x = xa; x <= xb; ++x) {
      u += rX_; v += dX_;
      float fi = v * invStep;
      if (fi < 0 || fi >= (float)(NS - 1)) continue;
      int i = (int)fi;
      float f = fi - i;
      float R = Rt_[i] + (Rt_[i + 1] - Rt_[i]) * f;
      float au = u < 0 ? -u : u;
      float cov = (R - au) * nrm_[i] + 0.5f;
      if (cov <= 0) continue;
      if (cov > 1) cov = 1;

      float rho = au * invRt_[i];
      if (rho > 1) rho = 1;
      float rho2 = rho * rho, limb = rho2 * rho2;
      float t = v * invHb;

      // lớp thạch dày (vòm trên) và khoang rỗng (phía dưới)
      float limb2 = limb * limb;
      float I = 0.09f + 0.34f * limb + 0.72f * limb2;
      float Ri = Rit_[i] + (Rit_[i + 1] - Rit_[i]) * f;
      float ein = Ri - au + 0.5f;
      if (ein > 0) {
        float qi = au * invRit_[i];
        if (qi > 1) qi = 1;
        float q2 = qi * qi;
        float q6 = q2 * q2 * q2;
        float Iin = 0.025f + 0.26f * limb + 0.50f * limb2 + 0.58f * q6 * q6;
        I += (Iin - I) * (ein > 1 ? 1 : ein);
      }
      float hv = v - hcv;
      if (hv < hvMax && hv > -hvMax) {
        float hu = u - hcu;
        float hl = 1.0f - (hu * hu * ihu2 + hv * hv * ihv2);
        if (hl > 0) I += 0.42f * hl * hl;
      }

      // ống xuyên tâm: mặt trước rõ, mặt sau mờ (nhìn xuyên qua)
      int ia = (int)ASIN_LUT[(int)(rho * 64.0f)];
      if (u < 0) ia = -ia;
      float cF = COS_LUT[(ia + rotI) & 255], cB = COS_LUT[(rotI - ia) & 255];
      float wt = (t - 0.10f) * 3.0f;
      wt = wt < 0 ? 0 : (wt > 1 ? 1 : wt);
      wt *= 1.0f - limb * limb;
      float Ic = 0;
      if (cF > 0) { float a = cF * cF; a *= a; a *= a; Ic = 0.80f * a * a; }
      if (cB > 0) { float a = cB * cB; a *= a; a *= a; Ic += 0.20f * a * a; }
      Ic *= wt;

      // vành chuông: viền sáng phía trước + đốm phát quang, cung sau mờ
      float Ir = 0;
      if (v > rimV0) {
        float rm = au * invRm;
        if (rm > 1) rm = 1;
        int ri = (int)(rm * 64.0f);
        float cz = SQ_LUT[ri];
        float band = 1.0f - (Hb_ + eRm * cz - v) * (0.62f / S);
        if (band > 0) {
          if (band > 1) band = 1;
          int ib = (int)ASIN_LUT[ri];
          if (u < 0) ib = -ib;
          float sp = COS_LUT[(ib + rotI + 128) & 255];
          float s8 = 0;
          if (sp > 0) { s8 = sp * sp; s8 *= s8; s8 *= s8; }
          Ir = band * band * (0.55f + 1.6f * s8);
        }
        float bk = v - (Hb_ - eRm * cz);
        bk = 1.0f - (bk < 0 ? -bk : bk) * (1.05f / S);
        if (bk > 0) Ir += 0.28f * bk;
      }

      // tuyến sinh dục
      float Ig = 0;
      float gdv = v - vg;
      if (gdv > -gBand && gdv < gBand && au < gUmax) {
        for (int k = 0; k < 4; ++k) {
          float du = u - gu[k], dv = v - gv[k];
          float q2 = du * du * gia2[k] + dv * dv * gib2;
          float ring = 1.0f - (q2 > 0.66f ? (q2 - 0.66f) * 4.2f : (0.66f - q2) * 3.4f);
          if (ring > 0) Ig += ring * gw[k];
        }
      }

      float tt = t > 1 ? 1 : t;
      float fr = I * (topR + dBR * tt), fg = I * (topG + dBG * tt), fb = I * (topB + dBB * tt);
      if (Ic > 0.01f) {
        // ánh cầu vồng chạy dọc ống xuyên tâm
        int ip = (int)(t * 210.0f) - iriT + (int)(rho * 70.0f);
        float sh = 0.5f + 0.5f * COS_LUT[ip & 255];          // 0 = xanh ngọc, 1 = tím
        fr += Ic * (35.0f * gain + canK * sh);
        fg += Ic * (255.0f * gain - canK * 1.25f * sh);
        fb += Ic * (255.0f * gain);
      }
      float cdv = v - coreV;
      if (cdv < cvMax && cdv > -cvMax) {
        float wd = 1.0f - (u * u * icu2 + cdv * cdv * icv2);
        if (wd > 0) { wd *= wd * coreK; fr += wd * coreR; fg += wd * coreG; fb += wd * coreB; }
      }
      if (Ir > 0) { fr += Ir * rimR; fg += Ir * rimG; fb += Ir * rimB; }
      if (Ig > 0) { fr += Ig * gonR; fg += Ig * gonG; fb += Ig * gonB; }
      int r = (int)(fr * cov), g = (int)(fg * cov), b = (int)(fb * cov);
      addRaw(row + x, bay[x & 3], r, g, b);
    }
  }
}

// Quầng sáng sinh học quanh thân, phập phồng theo nhịp co
void Jellyfish::drawHalo(int rs) {
  const int RH = 64;
  const int cx = (int)(px_ - camX_ + CX + dX_ * 6.0f), cy = (int)(py_ - camY_ + CY + dY_ * 6.0f);
  const float m = 0.5f + 0.5f * sinf(t_ * 0.10f);
  const float A = 17.0f * (0.55f + 0.80f * c_) + 60.0f * flash_;
  const float kr = lerp(0.20f, 0.55f, m), kg = lerp(0.65f, 0.38f, m);
  uint32_t lut[8][64];
  int nLut = 0;
  for (int i = 0; i < 64; ++i) {
    float q = 1.0f - i / 64.0f;
    float fv = q * q * A;
    if (fv > 250.0f) fv = 250.0f;
    int r = (int)(fv * kr), g = (int)(fv * kg), b = (int)fv;
    if (b < 1) break;
    for (int d = 0; d < 8; ++d) lut[d][i] = expand(d, r, g, b);
    nLut = i + 1;
  }
  int x0 = cx - RH, x1 = cx + RH, y0 = cy - RH, y1 = cy + RH;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > W - 1) x1 = W - 1;
  if (y1 > H - 1) y1 = H - 1;
  const int k = (64 << 16) / (RH * RH);
  for (int y = y0; y <= y1; ++y) {
    if (skipRow(y, rs)) continue;
    int dy2 = (y - cy) * (y - cy);
    uint16_t* row = fb_ + y * W;
    const uint8_t* bay = BAYER[y & 3];
    for (int x = x0; x <= x1; ++x) {
      int dx = x - cx;
      int i = ((dx * dx + dy2) * k) >> 16;
      if (i >= nLut) continue;
      uint32_t e = lut[bay[x & 3]][i];
      if (e) addExp(row + x, e);
    }
  }
}

void Jellyfish::draw(int rs) {
  fb_ = g_.buffer();
  drawBackground(rs);
  if (OCEAN_BG) { drawRays(rs); drawSnow(false, rs); }

  float ax, ay, dep;
  for (int j = 0; j < N_TENT; ++j) {          // xúc tu phía sau
    tentAnchor(j, ax, ay, dep);
    if (dep < 0) drawTentacle(tent_[j], dep, j, rs);
  }
  for (int k = 0; k < N_ARM; ++k) drawArm(arm_[k], k, rs);
  for (int j = 0; j < N_TENT; ++j) {          // xúc tu phía trước
    tentAnchor(j, ax, ay, dep);
    if (dep >= 0) drawTentacle(tent_[j], dep, j, rs);
  }
  drawBell(rs);
  if (GLOW_HALO) drawHalo(rs);
  if (OCEAN_BG) drawSnow(true, rs);
}

} // namespace jelly
