#include "manta.hpp"
#include <math.h>
#include <string.h>

namespace manta {
namespace {

constexpr float PI = 3.14159265f;
constexpr float K  = 98.0f;      // điểm ảnh cho 1 đơn vị thân (nửa sải cánh = 1)
constexpr float CX = 120.0f, CY = 116.0f;
constexpr float TAIL_SEG = 9.5f;

const uint8_t BAYER[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
float COS_LUT[256];
bool  s_lut = false;

uint32_t s_rng = 0x51ED270Bu;
float frand() {
  s_rng ^= s_rng << 13; s_rng ^= s_rng >> 17; s_rng ^= s_rng << 5;
  return (float)(s_rng & 0xFFFFFF) * (1.0f / 16777216.0f);
}

inline float lerp(float a, float b, float m) { return a + (b - a) * m; }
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

// Mép trước và mép sau của cánh theo |u| (toạ độ mặt bằng, dương về phía đuôi)
inline float leadEdge(float a)  { return -0.46f + 0.64f * a * (0.22f + 0.78f * a * (0.45f + 0.55f * a)); }
inline float trailEdge(float a) { return 0.40f - 0.22f * a - 0.10f * fsin(PI * a); }

// Bảng màu của khung hình hiện tại (dùng chung cho mọi điểm ảnh)
struct Pal {
  float topR, topG, topB, tipR, tipG, tipB, spR, spG, spB, rimR, rimG, rimB, unR, unG, unB;
  float sheenPh, twPh;
};
Pal s_pal;

} // namespace

// ------------------------------------------------------------ khởi tạo
void Manta::begin() {
  if (!s_lut) {
    for (int i = 0; i < 256; ++i) COS_LUT[i] = cosf(i * (2 * PI / 256.0f));
    s_lut = true;
  }
  t_ = 0; ph_ = 0; yaw_ = 0.5f; yawRate_ = 0; roll_ = pitch_ = 0;
  camX_ = camY_ = velX_ = velY_ = 0; flash_ = burst_ = 0; sparkAcc_ = 0;
  for (int i = 0; i < N_SPARK; ++i) sp_[i].life = 0;
  buildMesh();
  float ax, ay;
  project(0, -0.40f, 0.02f, ax, ay);
  for (int i = 0; i < TAIL_NODES; ++i) {
    tx_[i] = ax + camX_; ty_[i] = ay + camY_ + i * TAIL_SEG; tvx_[i] = tvy_[i] = 0;
  }
}

void Manta::poke() {
  flash_ = 1.0f;
  burst_ = 1.0f;
}

// Thân (x sang phải, y về phía mũi, z lên trên) -> màn hình
inline void Manta::project(float bx, float by, float bz, float& sx, float& sy) const {
  float wx = m_[0] * bx + m_[1] * by + m_[2] * bz;
  float wy = m_[3] * bx + m_[4] * by + m_[5] * bz;
  float wz = m_[6] * bx + m_[7] * by + m_[8] * bz + heave_;
  sx = CX + K * wx;
  sy = CY - K * (wy * sinE_ + wz * cosE_);
}

// ------------------------------------------------------------ dựng lưới thân
void Manta::buildMesh() {
  // ma trận xoay: chúc/ngẩng (quanh x) -> nghiêng cánh (quanh y) -> hướng bơi (quanh z)
  float sp = sinf(pitch_), cp = cosf(pitch_), sr = sinf(roll_), cr = cosf(roll_), sy = sinf(yaw_), cy = cosf(yaw_);
  m_[0] = cy * cr;  m_[1] = cy * sr * sp - sy * cp;  m_[2] = cy * sr * cp + sy * sp;
  m_[3] = sy * cr;  m_[4] = sy * sr * sp + cy * cp;  m_[5] = sy * sr * cp - cy * sp;
  m_[6] = -sr;      m_[7] = cr * sp;                 m_[8] = cr * cp;
  sinE_ = sinf(elev_); cosE_ = cosf(elev_);
  heave_ = -0.045f * fsin(ph_ - 0.9f);          // thân nhấp nhô ngược pha với cánh

  static float P[NU * NV][3];
  for (int i = 0; i < NU; ++i) {
    float u = -1.0f + 2.0f * i / (NU - 1);
    float a = u < 0 ? -u : u;
    float le = leadEdge(a), te = trailEdge(a);
    float a15 = a * sqrtf(a);
    float body = 0.115f * expf(-(u * u) * (1.0f / (0.21f * 0.21f)));
    for (int j = 0; j < NV; ++j) {
      float v = j / (float)(NV - 1);
      float yp = le + (te - le) * v;                     // mặt bằng: dương về phía đuôi
      float sw = fsin(ph_ - 1.55f * a - 0.75f * v);      // sóng vỗ lan từ thân ra đầu cánh, từ trước ra sau
      float zf = flapAmp_ * a15 * sw + 0.05f * a;
      float bx = u * (1.0f - 0.17f * a * sw * sw);       // cánh cong lên/xuống thì sải nhìn ngắn lại
      float bz = zf + body * fsin(PI * (0.04f + 0.92f * v));
      float* p = P[i * NV + j];
      float by = -yp;
      p[0] = m_[0] * bx + m_[1] * by + m_[2] * bz;
      p[1] = m_[3] * bx + m_[4] * by + m_[5] * bz;
      p[2] = m_[6] * bx + m_[7] * by + m_[8] * bz + heave_;
      Vtx& q = v_[i * NV + j];
      q.x = CX + K * p[0];
      q.y = CY - K * (p[1] * sinE_ + p[2] * cosE_);
      q.u = u; q.yy = yp;
      q.X = (int)(q.x * 16.0f + 16384.5f) - 16384;   // làm tròn về 1/16 điểm ảnh, tính một lần cho cả hai nhân
      q.Y = (int)(q.y * 16.0f + 16384.5f) - 16384;
    }
  }
  // pháp tuyến -> ánh sáng, viền sáng, mặt trên/dưới
  const float vx = 0, vy = -cosE_, vz = sinE_;           // hướng về phía mắt nhìn
  const float lx = 0.52f, ly = 0.36f, lz = 0.775f;       // ánh sáng từ mặt nước rọi xuống
  for (int i = 0; i < NU; ++i) {
    int i0 = i > 0 ? i - 1 : 0, i1 = i < NU - 1 ? i + 1 : NU - 1;
    for (int j = 0; j < NV; ++j) {
      int j0 = j > 0 ? j - 1 : 0, j1 = j < NV - 1 ? j + 1 : NV - 1;
      const float* a = P[i0 * NV + j]; const float* b = P[i1 * NV + j];
      const float* c = P[i * NV + j0]; const float* d = P[i * NV + j1];
      float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
      float wx = d[0] - c[0], wy = d[1] - c[1], wz = d[2] - c[2];
      float nx = wy * uz - wz * uy, ny = wz * ux - wx * uz, nz = wx * uy - wy * ux;   // hướng lên lưng
      float l2 = nx * nx + ny * ny + nz * nz;
      Vtx& q = v_[i * NV + j];
      if (l2 < 1e-10f) { q.L = 0.3f; q.rim = 0.5f; q.s = 1; continue; }
      float il = 1.0f / sqrtf(l2);
      nx *= il; ny *= il; nz *= il;
      float ndv = nx * vx + ny * vy + nz * vz;
      float ndl = nx * lx + ny * ly + nz * lz;
      float f = 1.0f - (ndv < 0 ? -ndv : ndv);
      q.rim = f * f * (0.35f + 0.65f * f);
      float s = 0.5f + ndv * 5.0f;
      q.s = s < 0 ? 0 : (s > 1 ? 1 : s);
      float dl = ndl > 0 ? ndl : -ndl * 0.6f;
      q.L = 0.10f + 1.05f * dl * dl;
    }
  }

  // vây đầu (hai "sừng") cuộn nhẹ theo nhịp bơi, và hai mắt
  for (int k = 0; k < 2; ++k) {
    float sg = k ? 1.0f : -1.0f;
    float curl = 0.035f * fsin(t_ * 0.9f + k * 1.3f);
    for (int q = 0; q < 4; ++q) {
      float f = q / 3.0f;
      float bx = sg * (0.115f + 0.060f * f - (0.050f + curl) * f * f);
      float by = 0.43f + 0.17f * f;
      float bz = 0.015f - 0.050f * f * f;
      project(bx, by, bz, finX_[k][q], finY_[k][q]);
    }
    project(sg * 0.205f, 0.335f, 0.045f, eyeX_[k], eyeY_[k]);
  }
}

// ------------------------------------------------------------ mô phỏng
void Manta::update(float dt) {
  if (dt < 0.0005f) return;
  if (dt > 0.034f) dt = 0.034f;
  t_ += dt;
  burst_ *= expf(-0.7f * dt);
  flash_ *= expf(-2.2f * dt);

  // nhịp vỗ cánh chậm, biên độ thay đổi dần (lúc vỗ mạnh, lúc lướt)
  float period = 3.6f - 1.6f * burst_;
  ph_ += dt * (2 * PI) / period;
  if (ph_ > 2 * PI) ph_ -= 2 * PI;
  flapAmp_ = 0.33f + 0.07f * sinf(t_ * 0.17f) + 0.08f * burst_;

  // lượn vòng thong thả: đổi hướng chậm, nghiêng cánh khi rẽ
  float rate = 0.24f * sinf(t_ * 0.13f) + 0.13f * sinf(t_ * 0.31f + 1.0f);
  yawRate_ += (rate - yawRate_) * (dt * 1.5f);
  yaw_ += yawRate_ * dt;
  if (yaw_ > PI) yaw_ -= 2 * PI;
  if (yaw_ < -PI) yaw_ += 2 * PI;
  roll_  = 1.35f * yawRate_ + 0.045f * sinf(t_ * 0.6f);
  pitch_ = 0.10f * fsin(ph_ + 0.6f) + 0.05f * sinf(t_ * 0.23f);
  elev_  = 0.86f + 0.14f * sinf(t_ * 0.071f);

  buildMesh();

  // vận tốc bơi trên màn hình (camera bám theo, chỉ đuôi và hạt sáng thấy được chuyển động này)
  float sp = 30.0f + 14.0f * (0.5f + 0.5f * fsin(ph_ - 1.2f)) + 30.0f * burst_;
  velX_ = -sinf(yaw_) * sp;
  velY_ = -cosf(yaw_) * sinE_ * sp;
  camX_ += velX_ * dt; camY_ += velY_ * dt;

  // đuôi roi: chuỗi mềm bám theo gốc đuôi
  float ax, ay;
  project(0, -0.40f, 0.02f, ax, ay);
  float px, py;
  project(0, -0.20f, 0.02f, px, py);
  float rx = ax - px, ry = ay - py;
  float rl = sqrtf(rx * rx + ry * ry);
  if (rl > 0.01f) { rx /= rl; ry /= rl; } else { rx = 0; ry = 1; }
  tx_[0] = ax + camX_; ty_[0] = ay + camY_;
  const float damp = expf(-3.0f * dt), inv = 1.0f / dt;
  for (int i = 1; i < TAIL_NODES; ++i) {
    float x = tx_[i], y = ty_[i];
    float fx = 7.0f * fsin(y * 0.02f + t_ * 0.5f), fy = 4.0f * fcos(x * 0.02f + t_ * 0.37f);
    float vx = (tvx_[i] + fx * dt) * damp, vy = (tvy_[i] + fy * dt) * damp;
    float nx = x + vx * dt, ny = y + vy * dt;
    float sx = i > 1 ? tx_[i - 1] - tx_[i - 2] : rx * TAIL_SEG, sy = i > 1 ? ty_[i - 1] - ty_[i - 2] : ry * TAIL_SEG;
    float kb = (i == 1 ? 14.0f : 5.0f) * dt;
    if (kb > 0.5f) kb = 0.5f;
    nx += (tx_[i - 1] + sx - nx) * kb; ny += (ty_[i - 1] + sy - ny) * kb;
    float ddx = nx - tx_[i - 1], ddy = ny - ty_[i - 1];
    float l = sqrtf(ddx * ddx + ddy * ddy);
    if (l > 0.001f) { float s = TAIL_SEG / l; nx = tx_[i - 1] + ddx * s; ny = ty_[i - 1] + ddy * s; }
    vx = (nx - x) * inv; vy = (ny - y) * inv;
    float v2 = vx * vx + vy * vy;
    if (v2 > 90.0f * 90.0f) { float s = 90.0f / sqrtf(v2); vx *= s; vy *= s; }
    tx_[i] = nx; ty_[i] = ny; tvx_[i] = vx; tvy_[i] = vy;
  }

  // hạt phát quang rơi lại sau hai đầu cánh
  for (int i = 0; i < N_SPARK; ++i) {
    Spark& s = sp_[i];
    if (s.life <= 0) continue;
    s.life -= dt;
    s.vx *= damp; s.vy *= damp;
    s.x += s.vx * dt; s.y += (s.vy + 3.0f) * dt;
  }
  sparkAcc_ += dt * (9.0f + 30.0f * burst_);
  while (sparkAcc_ >= 1.0f) {
    sparkAcc_ -= 1.0f;
    for (int i = 0; i < N_SPARK; ++i) {
      Spark& s = sp_[i];
      if (s.life > 0) continue;
      const Vtx& tip = v_[(frand() < 0.5f ? 0 : NU - 1) * NV + NV / 2];
      s.x = tip.x + camX_ + (frand() - 0.5f) * 5.0f;
      s.y = tip.y + camY_ + (frand() - 0.5f) * 5.0f;
      s.vx = velX_ * 0.35f + (frand() - 0.5f) * 14.0f;
      s.vy = velY_ * 0.35f + (frand() - 0.5f) * 14.0f;
      s.max = s.life = 1.1f + frand() * 1.4f;
      break;
    }
  }
}

// ------------------------------------------------------------ nét sáng
inline void Manta::splatAdd(float x, float y, int r, int g, int b, int rs) {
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

// Đoạn thẳng sáng khử răng cưa: rải mẫu cách đều 1 điểm ảnh (không vẽ điểm cuối để các đoạn nối nhau không chồng)
void Manta::glowLine(float x0, float y0, float x1, float y1, int r, int g, int b, int rs) {
  float dx = x1 - x0, dy = y1 - y0;
  float l = sqrtf(dx * dx + dy * dy);
  int n = (int)l + 1;
  float k = l / n;                      // độ dài mỗi mẫu: giữ năng lượng trên mỗi điểm ảnh không đổi
  int rr = (int)(r * k), gg = (int)(g * k), bb = (int)(b * k);
  float sx = dx / n, sy = dy / n;
  for (int i = 0; i < n; ++i, x0 += sx, y0 += sy) splatAdd(x0, y0, rr, gg, bb, rs);
}

// ------------------------------------------------------------ tô tam giác (cộng sáng, tô màu từng điểm ảnh)
void Manta::tri(const Vtx& a, const Vtx& b, const Vtx& c, int rs) {
  const Vtx* p0 = &a; const Vtx* p1 = &b; const Vtx* p2 = &c;
  int X0 = p0->X, Y0 = p0->Y, X1 = p1->X, Y1 = p1->Y, X2 = p2->X, Y2 = p2->Y;
  // loại sớm tam giác nằm hẳn ngoài màn hình
  if ((X0 < 0 && X1 < 0 && X2 < 0) || (Y0 < 0 && Y1 < 0 && Y2 < 0) || (X0 > W * 16 && X1 > W * 16 && X2 > W * 16) ||
      (Y0 > H * 16 && Y1 > H * 16 && Y2 > H * 16)) return;
  int area = (X1 - X0) * (Y2 - Y0) - (Y1 - Y0) * (X2 - X0);
  if (area == 0) return;
  if (area < 0) {
    const Vtx* tp = p1; p1 = p2; p2 = tp;
    int ti = X1; X1 = X2; X2 = ti; ti = Y1; Y1 = Y2; Y2 = ti;
    area = -area;
  }
  int minX = X0 < X1 ? (X0 < X2 ? X0 : X2) : (X1 < X2 ? X1 : X2);
  int maxX = X0 > X1 ? (X0 > X2 ? X0 : X2) : (X1 > X2 ? X1 : X2);
  int minY = Y0 < Y1 ? (Y0 < Y2 ? Y0 : Y2) : (Y1 < Y2 ? Y1 : Y2);
  int maxY = Y0 > Y1 ? (Y0 > Y2 ? Y0 : Y2) : (Y1 > Y2 ? Y1 : Y2);
  int x0 = (minX + 7) >> 4, x1 = (maxX + 8) >> 4, y0 = (minY + 7) >> 4, y1 = (maxY + 8) >> 4;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > W - 1) x1 = W - 1;
  if (y1 > H - 1) y1 = H - 1;
  if (x0 > x1 || y0 > y1) return;

  // hàm cạnh: w0 ứng với đỉnh 0 (cạnh 1->2), ...; điểm nằm đúng trên cạnh chung chỉ thuộc về một tam giác
  const int dx12 = X2 - X1, dy12 = Y2 - Y1, dx20 = X0 - X2, dy20 = Y0 - Y2, dx01 = X1 - X0, dy01 = Y1 - Y0;
  const int bias0 = (dy12 > 0 || (dy12 == 0 && dx12 < 0)) ? 0 : -1;
  const int bias1 = (dy20 > 0 || (dy20 == 0 && dx20 < 0)) ? 0 : -1;
  const int bias2 = (dy01 > 0 || (dy01 == 0 && dx01 < 0)) ? 0 : -1;
  const int pxc = (x0 << 4) + 8, pyc = (y0 << 4) + 8;
  int w0r = dx12 * (pyc - Y1) - dy12 * (pxc - X1);
  int w1r = dx20 * (pyc - Y2) - dy20 * (pxc - X2);
  int w2r = dx01 * (pyc - Y0) - dy01 * (pxc - X0);
  const int sx0 = -dy12 * 16, sx1 = -dy20 * 16, sx2 = -dy01 * 16;
  const int sy0 = dx12 * 16, sy1 = dx20 * 16, sy2 = dx01 * 16;

  const float inv = 1.0f / (float)area;
  // gradient theo x của từng thuộc tính
  #define GRAD(f) ((sx0 * p0->f + sx1 * p1->f + sx2 * p2->f) * inv)
  const float gu = GRAD(u), gy = GRAD(yy), gL = GRAD(L), gr = GRAD(rim), gs = GRAD(s);
  #undef GRAD
  const Pal& P = s_pal;

  for (int y = y0; y <= y1; ++y, w0r += sy0, w1r += sy1, w2r += sy2) {
    if (skipRow(y, rs)) continue;
    int w0 = w0r, w1 = w1r, w2 = w2r;
    float b0 = w0 * inv, b1 = w1 * inv, b2 = w2 * inv;
    float u = b0 * p0->u + b1 * p1->u + b2 * p2->u;
    float yy = b0 * p0->yy + b1 * p1->yy + b2 * p2->yy;
    float L = b0 * p0->L + b1 * p1->L + b2 * p2->L;
    float rim = b0 * p0->rim + b1 * p1->rim + b2 * p2->rim;
    float s = b0 * p0->s + b1 * p1->s + b2 * p2->s;
    uint16_t* row = fb_ + y * W;
    const uint8_t* bay = BAYER[y & 3];
    for (int x = x0; x <= x1; ++x, w0 += sx0, w1 += sx1, w2 += sx2, u += gu, yy += gy, L += gL, rim += gr, s += gs) {
      if (((w0 + bias0) | (w1 + bias1) | (w2 + bias2)) < 0) continue;
      float au = u < 0 ? -u : u;
      float fr, fg, fb;
      // ---- lưng: xanh thẳm, vệt nắng lung linh chạy qua, đốm phát quang
      float sheen = COS_LUT[(int)(u * 150.0f + yy * 210.0f + P.sheenPh) & 255];
      float Lt = L * (0.78f + 0.34f * sheen);
      float vein = COS_LUT[(int)((yy - 0.30f * au) * 256.0f * 9.0f) & 255];
      if (vein > 0.86f) Lt += (vein - 0.86f) * 2.2f * au;
      float gxf = (u + 2.0f) * 10.5f, gyf = (yy + 2.0f) * 10.5f;
      int gxi = (int)gxf, gyi = (int)gyf;
      uint32_t h = (uint32_t)gxi * 374761393u + (uint32_t)gyi * 668265263u;
      h = (h ^ (h >> 13)) * 1274126177u;
      float spot = 0;
      if (h & 0x100) {                                   // một nửa số ô có đốm
        float jx = (float)((h >> 12) & 63) * (0.5f / 63.0f) + 0.25f;
        float jy = (float)((h >> 18) & 63) * (0.5f / 63.0f) + 0.25f;
        float ddx = gxf - gxi - jx, ddy = gyf - gyi - jy;
        float rr = 0.006f + (float)((h >> 24) & 31) * (0.022f / 31.0f);
        float q = 1.0f - (ddx * ddx + ddy * ddy) / rr;
        if (q > 0) spot = q * (0.55f + 0.45f * COS_LUT[(int)(P.twPh + (float)(h >> 27) * 23.0f) & 255]);
      }
      // hai mảng sáng trên vai
      float shx = au - 0.30f, shy = yy + 0.20f;
      float sh = 1.0f - (shx * shx * 30.0f + shy * shy * 55.0f);
      if (sh > 0) Lt += 0.55f * sh * sh;
      fr = Lt * (P.topR + (P.tipR - P.topR) * au) + spot * P.spR;
      fg = Lt * (P.topG + (P.tipG - P.topG) * au) + spot * P.spG;
      fb = Lt * (P.topB + (P.tipB - P.topB) * au) + spot * P.spB;
      // ---- bụng: nhạt hơn, có các khe mang
      if (s < 0.999f) {
        float Lu = L;
        if (au > 0.07f && au < 0.25f && yy > -0.27f && yy < 0.04f) {
          float gbar = COS_LUT[(int)(yy * 256.0f * 16.0f + au * 300.0f) & 255];
          if (gbar > 0.3f) Lu *= 0.25f;
        }
        float k = 1.0f - s;
        fr = fr * s + Lu * P.unR * k;
        fg = fg * s + Lu * P.unG * k;
        fb = fb * s + Lu * P.unB * k;
      }
      fr += rim * P.rimR; fg += rim * P.rimG; fb += rim * P.rimB;
      int r = (int)fr, g = (int)fg, b = (int)fb;
      if (r > 255) r = 255;
      if (g > 255) g = 255;
      if (b > 255) b = 255;
      addExp(row + x, expand(bay[x & 3], r, g, b));
    }
  }
}

// ------------------------------------------------------------ vẽ
void Manta::draw(int rs) {
  fb_ = g_.buffer();
  for (int y = 0; y < H; ++y)
    if (!skipRow(y, rs)) memset(fb_ + y * W, 0, W * sizeof(uint16_t));

  // bảng màu khung này (cả hai nhân tính ra cùng một giá trị)
  const float m = 0.5f + 0.5f * sinf(t_ * 0.09f);
  const float gain = 1.0f + 1.2f * flash_;
  Pal& P = s_pal;
  P.topR = lerp(22, 60, m) * gain;   P.topG = lerp(28, 20, m) * gain;   P.topB = lerp(190, 200, m) * gain;
  P.tipR = lerp(0, 40, m) * gain;    P.tipG = lerp(190, 120, m) * gain; P.tipB = 255 * gain;
  P.spR  = lerp(90, 190, m) * gain;  P.spG  = lerp(245, 170, m) * gain; P.spB  = 255 * gain;
  P.rimR = lerp(30, 160, m) * gain;  P.rimG = lerp(240, 110, m) * gain; P.rimB = 255 * gain;
  P.unR  = lerp(70, 110, m) * gain;  P.unG  = lerp(150, 120, m) * gain; P.unB  = 235 * gain;
  P.sheenPh = -t_ * 26.0f;
  P.twPh = t_ * 34.0f;

  // thân: lưới tam giác trong mờ
  for (int i = 0; i < NU - 1; ++i)
    for (int j = 0; j < NV - 1; ++j) {
      const Vtx& a = v_[i * NV + j];
      const Vtx& b = v_[(i + 1) * NV + j];
      const Vtx& c = v_[i * NV + j + 1];
      const Vtx& d = v_[(i + 1) * NV + j + 1];
      tri(a, b, c, rs);
      tri(b, d, c, rs);
    }

  // viền mép cánh: nét sáng mảnh, có luồng sáng chạy từ thân ra đầu cánh
  const int er = (int)P.rimR, eg = (int)P.rimG, eb = (int)P.rimB;
  for (int i = 0; i < NU - 1; ++i) {
    float a = fabsf(-1.0f + 2.0f * (i + 0.5f) / (NU - 1));
    float w = COS_LUT[(int)(a * 330.0f - t_ * 52.0f) & 255];
    float I = 0.50f + 0.50f * (w > 0 ? w * w : 0);
    const Vtx& l0 = v_[i * NV]; const Vtx& l1 = v_[(i + 1) * NV];
    const Vtx& t0 = v_[i * NV + NV - 1]; const Vtx& t1 = v_[(i + 1) * NV + NV - 1];
    glowLine(l0.x, l0.y, l1.x, l1.y, (int)(er * I), (int)(eg * I), (int)(eb * I), rs);
    glowLine(t0.x, t0.y, t1.x, t1.y, (int)(er * I * 0.8f), (int)(eg * I * 0.8f), (int)(eb * I * 0.8f), rs);
  }

  // vây đầu và mắt
  for (int k = 0; k < 2; ++k) {
    for (int q = 0; q < 3; ++q) {
      float I = 1.0f - 0.22f * q;
      for (int o = -1; o <= 1; ++o) {
        float ox = o * 0.9f * (1.0f - 0.25f * q);
        glowLine(finX_[k][q] + ox, finY_[k][q], finX_[k][q + 1] + ox, finY_[k][q + 1], (int)(er * I * 0.6f), (int)(eg * I * 0.6f),
                 (int)(eb * I * 0.6f), rs);
      }
    }
    splatAdd(eyeX_[k], eyeY_[k], 255, 255, 255, rs);
    splatAdd(eyeX_[k] + 0.6f, eyeY_[k] + 0.4f, 160, 220, 255, rs);
  }

  // đuôi roi
  const float ox = -camX_, oy = -camY_;
  for (int i = 0; i < TAIL_NODES - 1; ++i) {
    int i0 = i > 0 ? i - 1 : 0, i3 = i + 2 < TAIL_NODES ? i + 2 : TAIL_NODES - 1;
    float x0 = tx_[i0], y0 = ty_[i0], x1 = tx_[i], y1 = ty_[i], x2 = tx_[i + 1], y2 = ty_[i + 1], x3 = tx_[i3], y3 = ty_[i3];
    float ax = x1 + ox, bx = 0.5f * (x2 - x0), cx = 0.5f * (2 * x0 - 5 * x1 + 4 * x2 - x3), dx = 0.5f * (3 * x1 - x0 - 3 * x2 + x3);
    float ay = y1 + oy, by = 0.5f * (y2 - y0), cy = 0.5f * (2 * y0 - 5 * y1 + 4 * y2 - y3), dy = 0.5f * (3 * y1 - y0 - 3 * y2 + y3);
    const int steps = (int)TAIL_SEG + 1;
    float u = 0, du = 1.0f / steps;
    for (int k = 0; k < steps; ++k, u += du) {
      float x = ax + u * (bx + u * (cx + u * dx)), y = ay + u * (by + u * (cy + u * dy));
      float s = (i + u) / (TAIL_NODES - 1);
      float I = (1.0f - 0.85f * s) * 0.95f;
      splatAdd(x, y, (int)(er * I), (int)(eg * I), (int)(eb * I), rs);
      if (s < 0.25f) splatAdd(x + 0.7f, y, (int)(er * I * 0.6f), (int)(eg * I * 0.6f), (int)(eb * I * 0.6f), rs);
    }
  }

  // hạt phát quang
  for (int i = 0; i < N_SPARK; ++i) {
    const Spark& s = sp_[i];
    if (s.life <= 0) continue;
    float f = s.life / s.max;
    float I = f * f * (0.7f + 0.3f * COS_LUT[(int)(t_ * 300.0f + i * 41.0f) & 255]);
    splatAdd(s.x + ox, s.y + oy, (int)(P.spR * I), (int)(P.spG * I), (int)(P.spB * I), rs);
  }
}

} // namespace manta
