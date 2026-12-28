#pragma once
#include <stdint.h>
#include "board_config.h"
#include "gfx.h"

// Cảnh cá đuối manta: tấm thân 3D vỗ cánh, chiếu lên màn hình và tô từng điểm ảnh
// bằng lưới tam giác pha màu cộng sáng (trong mờ, phát quang) trên nền đen.
namespace manta {

constexpr int W = LCD_H_RES;
constexpr int H = LCD_V_RES;

constexpr int NU = 29;          // số đỉnh theo sải cánh
constexpr int NV = 9;          // số đỉnh theo chiều dọc thân
constexpr int TAIL_NODES = 11;
constexpr int N_SPARK = 48;     // hạt phát quang rơi lại sau đầu cánh

struct Vtx { float x, y, u, yy, L, rim, s; int X, Y; };   // toạ độ màn hình (+ dạng 28.4) và thuộc tính tô màu
struct Spark { float x, y, vx, vy, life, max; };

class Manta {
public:
  explicit Manta(Gfx& g) : g_(g) {}
  void begin();
  void update(float dt);
  // rs < 0: vẽ cả khung; rs = 0/1: chỉ vẽ hàng chẵn/lẻ (gọi đồng thời từ hai nhân CPU)
  void draw(int rs = -1);
  void poke();                  // giật mình: vỗ cánh nhanh + loé sáng

private:
  void project(float bx, float by, float bz, float& sx, float& sy) const;
  void buildMesh();
  void tri(const Vtx& a, const Vtx& b, const Vtx& c, int rs);
  void splatAdd(float x, float y, int r, int g, int b, int rs);
  void glowLine(float x0, float y0, float x1, float y1, int r, int g, int b, int rs);

  Gfx&      g_;
  uint16_t* fb_ = nullptr;

  float t_ = 0, ph_ = 0, flapAmp_ = 0.36f;
  float yaw_ = 0, yawRate_ = 0, roll_ = 0, pitch_ = 0, elev_ = 0.9f;
  float camX_ = 0, camY_ = 0, velX_ = 0, velY_ = 0;
  float flash_ = 0, burst_ = 0;
  float m_[9];                  // ma trận xoay thân -> thế giới
  float sinE_ = 0.77f, cosE_ = 0.64f, heave_ = 0;

  Vtx   v_[NU * NV];
  float finX_[2][4], finY_[2][4];   // hai vây đầu (4 điểm mỗi bên)
  float eyeX_[2], eyeY_[2];
  float tx_[TAIL_NODES], ty_[TAIL_NODES], tvx_[TAIL_NODES], tvy_[TAIL_NODES];
  Spark sp_[N_SPARK];
  float sparkAcc_ = 0;
};

} // namespace manta
