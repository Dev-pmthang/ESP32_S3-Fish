"""Tạo main/zodiac_art.bin cho cảnh 12 cung hoàng đạo.

Mỗi cung gồm 3 ảnh cường độ sáng 8 bit (0 = tắt, ~1..150 = quầng sáng / mảng sáng mờ, 255 = lõi ống neon):
  linh vật MWxMH, tên cung NWxNH, dòng "ký hiệu + khoảng ngày" DWxDH.

Linh vật là hình tự vẽ (không dùng hình có sẵn), kiểu huy hiệu neon: mảng thân sáng mờ viền ống neon dày,
chi tiết bằng nét mảnh (vân sừng, lông, vảy, nếp áo), ôm phía dưới là vòng nguyệt quế.
Sửa hình ở các hàm aries() .. pisces() (khung 0..100, y hướng xuống; hình vẽ sau đè lên hình vẽ trước).
Chữ: Palatino Linotype (phông có sẵn của Windows) viết hoa, giãn chữ kiểu chữ khắc La Mã; ký hiệu cung: Segoe UI Symbol.

Cần: pip install pillow
Dùng: python tools/make_zodiac_art.py [ảnh_xem_trước.png]
"""
import sys, os, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

MW = MH = 128
NW, NH = 208, 36
DW, DH = 208, 24
FONTS = r"C:\Windows\Fonts"
SS = 6                      # vẽ lớn gấp 6 rồi thu nhỏ cho mịn
SCALE = 1.20                # 100 đơn vị hình -> 120 điểm ảnh
MAIN, THIN = 1.9, 0.95      # bề dày ống neon chính và nét chi tiết (đơn vị hình)
FILL = 62                   # độ sáng của mảng thân

# (tên, ngày, ký hiệu, màu neon linh vật, màu neon tên)
SIGNS = [
    ("Bạch Dương", "21/3 - 19/4",   "\u2648", (255, 60, 60),   (255, 170, 60)),
    ("Kim Ngưu",   "20/4 - 20/5",   "\u2649", (60, 255, 120),  (160, 255, 220)),
    ("Song Tử",    "21/5 - 21/6",   "\u264A", (190, 255, 60),  (60, 220, 255)),
    ("Cự Giải",    "22/6 - 22/7",   "\u264B", (60, 200, 255),  (220, 230, 255)),
    ("Sư Tử",      "23/7 - 22/8",   "\u264C", (255, 130, 30),  (255, 60, 90)),
    ("Xử Nữ",      "23/8 - 22/9",   "\u264D", (120, 255, 180), (255, 120, 220)),
    ("Thiên Bình", "23/9 - 23/10",  "\u264E", (255, 90, 200),  (120, 200, 255)),
    ("Bọ Cạp",     "24/10 - 22/11", "\u264F", (180, 70, 255),  (255, 70, 110)),
    ("Nhân Mã",    "23/11 - 21/12", "\u2650", (255, 100, 60),  (120, 140, 255)),
    ("Ma Kết",     "22/12 - 19/1",  "\u2651", (70, 120, 255),  (90, 255, 200)),
    ("Bảo Bình",   "20/1 - 18/2",   "\u2652", (60, 255, 240),  (150, 120, 255)),
    ("Song Ngư",   "19/2 - 20/3",   "\u2653", (140, 110, 255), (60, 230, 255)),
]

# ---------------------------------------------------------------- công cụ vẽ
# Một nét = (kiểu, điểm, khép kín, bề dày, tô mảng). Kiểu: "S" cong trơn, "L" gấp khúc, "D" chấm sáng.
def S(*p):  return ("S", list(p), False, MAIN, False)     # nét chính cong trơn
def L(*p):  return ("L", list(p), False, MAIN, False)     # nét chính gấp khúc
def F(*p):  return ("S", list(p), True, MAIN, True)       # mảng cong khép kín có viền
def FL(*p): return ("L", list(p), True, MAIN, True)       # mảng đa giác có viền
def T(*p):  return ("S", list(p), False, THIN, False)     # nét chi tiết cong
def TL(*p): return ("L", list(p), False, THIN, False)     # nét chi tiết gấp khúc
def TC(*p): return ("S", list(p), True, THIN, False)      # nét chi tiết khép kín
def D(x, y): return ("D", [(x, y)], False, MAIN, False)   # ngôi sao
def d(x, y): return ("D", [(x, y)], False, THIN, False)   # chấm nhỏ

def circle(cx, cy, r, n=32): return [(cx + r * math.cos(i * 2 * math.pi / n), cy + r * math.sin(i * 2 * math.pi / n)) for i in range(n)]
def O(cx, cy, r):  return ("L", circle(cx, cy, r), True, MAIN, True)
def OT(cx, cy, r): return ("L", circle(cx, cy, r, 20), True, THIN, False)

def mirror(strokes, cx=50):
    """Thêm bản đối xứng qua trục dọc x = cx."""
    return strokes + [(k, [(2 * cx - x, y) for x, y in p], c, w, f) for k, p, c, w, f in strokes]

def place(strokes, ox, oy, deg=0, sc=1.0):
    """Xoay quanh gốc toạ độ, phóng, rồi dời tới (ox, oy)."""
    a = math.radians(deg); ca, sa = math.cos(a), math.sin(a)
    return [(k, [(ox + sc * (x * ca - y * sa), oy + sc * (x * sa + y * ca)) for x, y in p], c, w, f) for k, p, c, w, f in strokes]

def catmull(pts, closed, n=14):
    m = len(pts)
    if m < 3: return list(pts)
    out = []
    for i in range(m if closed else m - 1):
        p0 = pts[(i - 1) % m] if closed or i > 0 else pts[0]
        p1, p2 = pts[i % m], pts[(i + 1) % m]
        p3 = pts[(i + 2) % m] if closed or i + 2 < m else pts[m - 1]
        for k in range(n):
            t = k / n; t2 = t * t; t3 = t2 * t
            out.append(tuple(0.5 * (2 * p1[j] + (p2[j] - p0[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t2 +
                                    (3 * p1[j] - p0[j] - 3 * p2[j] + p3[j]) * t3) for j in (0, 1)))
    out.append(pts[0] if closed else pts[-1])
    return out

def ribbon(pts, w0, w1, ridges=0, smooth=True):
    """Dải thuôn dần chạy theo đường tâm (sừng, đuôi, chân, dòng nước...), có thể thêm các vân ngang."""
    if smooth: cl = catmull(pts, False, 16)
    else:
        cl = []
        for a, b in zip(pts, pts[1:]): cl += [(a[0] + (b[0] - a[0]) * k / 6, a[1] + (b[1] - a[1]) * k / 6) for k in range(6)]
        cl.append(pts[-1])
    seg = [math.dist(a, b) for a, b in zip(cl, cl[1:])]
    total = sum(seg) or 1.0
    left, right, at, acc = [], [], [], 0.0
    for i, p in enumerate(cl):
        a, b = cl[max(i - 1, 0)], cl[min(i + 1, len(cl) - 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        n = math.hypot(dx, dy) or 1.0
        s = acc / total
        w = (w0 + (w1 - w0) * s) / 2
        left.append((p[0] - dy / n * w, p[1] + dx / n * w)); right.append((p[0] + dy / n * w, p[1] - dx / n * w)); at.append(s)
        if i < len(seg): acc += seg[i]
    out = [("L", left + right[::-1], True, MAIN, True)]
    for r in range(1, ridges + 1):
        i = min(range(len(at)), key=lambda j: abs(at[j] - r / (ridges + 1)))
        out.append(("L", [left[i], right[i]], False, THIN, False))
    return out

def spiral(cx, cy, r0, r1, a0, sweep, n=40):
    """Đường xoắn ốc: bán kính r0 -> r1, góc bắt đầu a0, quay thêm sweep độ."""
    return [(cx + (r0 + (r1 - r0) * i / n) * math.cos(math.radians(a0 + sweep * i / n)),
             cy + (r0 + (r1 - r0) * i / n) * math.sin(math.radians(a0 + sweep * i / n))) for i in range(n + 1)]

def eye(cx, cy, w, h, deg=0, pupil=True):
    """Mắt hình hạnh nhân."""
    out = place([TC((-w / 2, 0), (0, -h / 2), (w / 2, 0), (0, h / 2))], cx, cy, deg)
    return out + ([d(cx, cy)] if pupil else [])

def star(cx, cy, r):
    """Ngôi sao bốn cánh."""
    pts = []
    for i in range(8):
        a = i * math.pi / 4 - math.pi / 2
        rr = r if i % 2 == 0 else r * 0.32
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    return [("L", pts, True, THIN, True)]

def laurel():
    """Vòng nguyệt quế ôm nửa dưới huy hiệu."""
    half = []
    stem = [(50 + 47 * math.cos(math.radians(a)), 50 + 47 * math.sin(math.radians(a))) for a in range(98, 181, 4)]
    half.append(("S", stem, False, THIN, False))
    for a in range(103, 182, 13):
        r = math.radians(a)
        bx, by = 50 + 47 * math.cos(r), 50 + 47 * math.sin(r)
        for side in (-1, 1):                                        # mỗi mắt cành hai lá xoè hai bên
            leaf = [TC((0, 0), (3.5, -2.3 * side), (9.5, -1.6 * side), (5.0, 1.0 * side))]
            half += place(leaf, bx, by, a + 90 + 30 * side)
    return mirror(half) + [d(50, 97.5)]

# ---------------------------------------------------------------- 12 linh vật
def aries():        # đầu cừu đực nhìn thẳng, hai sừng lớn cuộn xoắn ốc có vân
    half = [F((37, 57), (27, 58), (20, 66), (30, 69))]                                          # tai
    out = mirror(half)
    out += [F((50, 94), (41, 82), (36, 62), (40, 44), (50, 38), (60, 44), (64, 62), (59, 82))]  # mặt
    out += mirror(ribbon(spiral(24, 45, 22, 5, -30, -520), 8.5, 2.2, ridges=13))
    out += mirror(eye(42.5, 59, 8, 4.2, 14) + [T((38, 54), (43, 51.5), (48, 55)),               # mắt, mày
                                              T((40, 68), (42, 76), (46, 82)),                  # gò má
                                              T((41, 48.5), (44, 45.5), (47, 48.5))])           # lông trán
    out += [T((47, 48.5), (50, 45.5), (53, 48.5)), T((44, 44), (47, 41), (50, 44)), T((50, 44), (53, 41), (56, 44)),
            FL((46.5, 84), (53.5, 84), (50, 88.5)), TL((50, 88.5), (50, 92)), T((46, 91), (50, 93), (54, 91))]
    return out

def taurus():       # đầu bò đực: sừng cong vút có vân, tai, mõm, khuyên mũi
    out = mirror([F((31, 46), (19, 43), (10, 50), (20, 57), (31, 54)), T((28, 50), (19, 49), (14, 51))])
    out += mirror(ribbon([(35, 38), (22, 37), (11, 27), (9, 7)], 11, 1.2, ridges=6))
    out += [F((50, 34), (34, 39), (30, 56), (36, 74), (44, 87), (50, 90), (56, 87), (64, 74), (70, 56), (66, 39)),
            F((50, 69), (40, 72), (37, 81), (43, 89), (50, 91), (57, 89), (63, 81), (60, 72))]                  # mõm
    out += mirror(eye(40, 56, 8.5, 4.6, 12) + [T((34, 50.5), (40, 49), (46, 53)), TC((42, 80), (44.5, 78), (47, 80.5), (44.5, 82.5)),
                                              T((35, 62), (37, 68), (41, 71))])
    out += [T((50, 39), (46.5, 43), (50, 47.5), (53.5, 43.5), (51, 41.5)), TL((50, 47.5), (50, 60)),            # xoáy lông trán
            T((45, 62), (50, 60), (55, 62)), S((45, 89), (43, 96), (50, 100), (57, 96), (55, 89))]
    return out

def gemini():       # hai anh em song sinh: hai gương mặt nhìn nghiêng đối diện nhau, tóc xoăn đội vòng lá, khoác áo choàng La Mã
    half = [F((37, 22), (40, 30), (40, 34), (45, 41), (41, 44), (43, 47), (41, 49), (42.5, 52), (40, 55), (41, 60), (36, 64), (30, 61),
              (31, 72), (39, 84), (42, 93), (4, 93), (9, 79), (17, 68), (14, 52), (14, 36), (22, 22)),                      # mặt, cổ, vai
            F((9, 79), (20, 72), (31, 74), (39, 84), (42, 93), (4, 93)),                                                    # áo choàng
            T((14, 80), (24, 84), (34, 93)), T((20, 74), (30, 82), (38, 92)), T((9, 86), (16, 88), (22, 93)), OT(31, 76, 2.2),
            F((39, 22), (35, 13), (25, 8), (14, 11), (7, 21), (6, 35), (9, 48), (6, 58), (11, 66), (18, 62), (16, 50), (20, 40),
              (24, 32), (30, 27), (36, 26)),                                                                                # tóc
            T((12, 20), (17, 15), (23, 17)), T((9, 32), (13, 27), (18, 30)), T((10, 46), (13, 41), (17, 44)), T((24, 13), (29, 11), (33, 15)),
            T((9, 58), (12, 54), (15, 58)), T((16, 37), (19, 33), (23, 35)),                                                # lọn tóc
            T((38, 21), (28, 17.5), (16, 22), (9, 31)), T((37, 24.5), (28, 21), (18, 25), (11, 34)),                        # vòng lá trên đầu
            T((34, 30), (38, 28.8), (41, 30)), TL((36, 34), (40, 33)), T((35.5, 35.5), (38, 36.8), (40, 35.3)), d(38.6, 34.6),   # mày, mắt
            T((24, 37), (21, 41), (24, 47), (27, 43)), T((41.5, 49), (38.5, 49.6)), T((30, 61), (27, 66)), d(42.6, 42.6)]    # tai, miệng, cổ
    return mirror(half) + star(50, 22, 8) + [d(50, 37), d(50, 44), OT(50, 70, 3), d(50, 70), TL((50, 73), (50, 92))]

def cancer():       # cua nhìn từ trên: mai rộng có hoa văn, hai càng lớn giơ cao, tám chân có khớp
    half = ribbon([(33, 56), (18, 51), (7, 61)], 4.4, 1.0) + ribbon([(31, 62), (15, 64), (6, 77)], 4.4, 1.0)        # chân
    half += ribbon([(33, 68), (19, 76), (13, 90)], 4.2, 1.0) + ribbon([(38, 72), (29, 84), (28, 96)], 3.8, 1.0)
    half += ribbon([(37, 49), (25, 45), (19, 31)], 5.2, 6.0)                                                         # tay càng
    half += [F((13, 33), (6, 23), (8, 10), (16, 2), (20, 9), (16.5, 15), (20, 20), (26, 9), (30, 18), (27, 29), (21, 35)),   # càng
             T((11, 26), (14, 21)), T((24, 26), (26, 21)), d(18, 27)]
    out = mirror(half)
    out += [F((50, 40), (62, 41), (72, 46), (77, 56), (72, 68), (62, 75), (50, 77), (38, 75), (28, 68), (23, 56), (28, 46), (38, 41)),  # mai
            T((31, 52), (40, 57), (50, 54.5), (60, 57), (69, 52)), T((39, 67), (50, 70.5), (61, 67)), TL((50, 58), (50, 66)),
            T((30, 61), (35, 64), (36, 69)), T((70, 61), (65, 64), (64, 69)),
            T((33, 46.5), (38, 44.5), (43, 46)), T((67, 46.5), (62, 44.5), (57, 46)), d(41, 62), d(59, 62), d(50, 47),
            TL((45, 40.5), (43.5, 34)), TL((55, 40.5), (56.5, 34)), O(43.2, 31.5, 2.3), O(56.8, 31.5, 2.3),          # mắt trên cuống
            T((48, 40), (47.6, 36.5)), T((52, 40), (52.4, 36.5))]
    return out

def leo():          # đầu sư tử nhìn thẳng, bờm hai lớp toả tia như mặt trời
    def rays(n, r_out, r_in, rot):
        return [(50 + (r_out if i % 2 == 0 else r_in) * math.cos(math.radians(rot + i * 180 / n)),
                 52 + (r_out if i % 2 == 0 else r_in) * math.sin(math.radians(rot + i * 180 / n))) for i in range(2 * n)]
    out = [("L", rays(12, 48, 37, -90), True, MAIN, True), ("L", rays(12, 39, 32, -75), True, THIN, False)]
    out += mirror([F((37, 37), (30, 30), (33, 24), (41, 29)), T((35, 34), (33.5, 29), (37.5, 30.5))])               # tai
    out += [F((50, 82), (37, 72), (32, 53), (38, 37), (50, 32), (62, 37), (68, 53), (63, 72))]
    out += mirror(eye(41, 50, 8.5, 4.4, 14) + [T((35.5, 45), (41, 43.5), (47, 47)), T((34, 58), (36, 65), (34, 71)),
                                              T((46, 57), (45, 62), (46.5, 66)), d(42.5, 70.5), d(40, 72.5), d(43.5, 73.5)])
    out += [FL((45.5, 63), (54.5, 63), (50, 68.5)), TL((50, 68.5), (50, 73)), T((50, 73), (46, 77), (41, 75.5)), T((50, 73), (54, 77), (59, 75.5)),
            T((45.5, 79.5), (50, 81.5), (54.5, 79.5)), TL((50, 34), (50, 43)), T((46, 36), (47.5, 41), (50, 43)), T((54, 36), (52.5, 41), (50, 43))]
    return out

def virgo():        # trinh nữ có cánh, tóc dài, mắt khép, đội vòng sao, hai tay nâng bông lúa
    wing = [F((39, 54), (24, 32), (5, 14), (2, 34), (7, 50), (16, 62), (28, 70), (39, 68)),                      # cánh
            T((35, 56), (21, 41), (8, 22)), T((35, 62), (19, 52), (6, 38)), T((36, 66), (24, 62), (12, 54)),
            T((12, 30), (15, 27)), T((10, 44), (14, 42)), T((18, 58), (22, 55))]
    side = [T((50, 15.5), (43, 21), (39.5, 31)), T((34.5, 26), (32.5, 40), (29.5, 54)), T((36.5, 44), (34, 58)),  # tóc rẽ ngôi, lọn tóc
            T((42.5, 27.6), (45.5, 26.4), (48.3, 27.6)), T((43, 31), (45.5, 32.6), (48, 31)),                     # mày, mắt khép
            T((43, 66), (41, 80), (36, 93)), T((46, 86), (44, 93)), d(41, 13.5), d(34, 19)]                       # nếp váy, hạt trên vòng đội đầu
    arm = ribbon([(37, 62), (34, 75), (47.5, 82)], 4.6, 3.2)                                                      # tay
    out = mirror(wing)
    out += [F((50, 7), (38, 10), (31, 22), (30, 38), (26, 52), (30, 65), (40, 63), (60, 63), (70, 65), (74, 52), (70, 38), (69, 22), (62, 10)),  # tóc
            F((46, 44), (54, 44), (55.5, 58), (44.5, 58)),                                                        # cổ
            F((37, 60), (44, 56.5), (50, 60.5), (56, 56.5), (63, 60), (67, 76), (71, 95), (29, 95), (33, 76)),    # váy
            F((50, 15), (58, 18.5), (61, 30), (58, 42), (50, 49), (42, 42), (39, 30), (42, 18.5)),                # mặt
            T((50, 31), (49.2, 36.6), (51, 37.2)), T((47.4, 41.4), (50, 42.6), (52.6, 41.4)),                     # mũi, miệng
            T((39.5, 17.5), (50, 13.2), (60.5, 17.5))]                                                            # vòng đội đầu
    out += mirror(side) + mirror(arm)
    out += [TL((50, 94), (50, 62))]                                                                               # bông lúa
    for k in range(5):
        y = 78 - 3.6 * k
        out += [T((50, y), (46.2, y - 2.2), (46.6, y - 5)), T((50, y), (53.8, y - 2.2), (53.4, y - 5))]
    out += star(50, 5.5, 5.5) + [d(50, 59.5)]
    return out

def libra():        # cái cân: đòn cân uốn cong, hai đĩa treo dây, trụ có đế và chóp sao
    half = [TL((14, 32), (4, 58)), TL((14, 32), (14, 58)), TL((14, 32), (24, 58)),
            F((2, 58), (5, 66), (14, 70.5), (23, 66), (26, 58), (14, 56.5)), T((5, 62), (14, 65.5), (23, 62)),
            T((14, 32), (9, 28.5), (11, 24.5), (15.5, 26.5)), d(14, 32), d(14, 74)]
    out = mirror(half)
    out += [S((14, 32), (30, 27), (50, 31), (70, 27), (86, 32))] + ribbon([(50, 21), (50, 83)], 3, 6, ridges=5, smooth=False)
    out += [F((33, 91), (40, 85), (50, 82.5), (60, 85), (67, 91)), L((29, 92), (71, 92)), O(50, 16, 4.6)] + star(50, 5, 4.5)
    out += [T((43, 37), (46.5, 41.5), (50, 37), (53.5, 41.5), (57, 37)), d(50, 16)]
    return out

def scorpio():      # bọ cạp nhìn từ trên: thân có đốt, đuôi cong vút có ngòi, hai càng
    out = ribbon([(40, 68), (26, 70), (19, 81)], 3.6, 1.2, smooth=False) + ribbon([(42, 77), (30, 84), (26, 95)], 3.6, 1.2, smooth=False) + \
          ribbon([(57, 80), (65, 88), (63, 98)], 3.6, 1.2, smooth=False) + ribbon([(60, 72), (72, 77), (77, 88)], 3.6, 1.2, smooth=False)
    out += ribbon([(56, 60), (70, 54), (82, 41), (84, 25), (75, 13), (64, 15)], 8, 4, ridges=6) + [FL((66, 8.5), (55, 15.5), (66, 21))]
    out += ribbon([(41, 61), (28, 54), (22, 42)], 5, 4, ridges=1) + [F((22, 43), (12, 38), (8, 23), (16, 15), (16, 27), (25, 21), (28, 35))]
    out += ribbon([(46, 57), (41, 45), (45, 35)], 5, 4, ridges=1) + [F((45, 36), (37, 29), (38, 14), (47, 9), (45, 20), (54, 17), (54, 31))]
    out += [F((47, 53), (58, 59), (60, 74), (50, 85), (40, 76), (39, 62)), T((41, 63), (49, 60), (58, 63)), T((40, 69.5), (50, 66.5), (60, 69.5)),
            T((42, 76), (50, 73.5), (58.5, 76)), d(45.5, 57), d(50.5, 57.5), T((13, 31), (12.5, 24), (15, 19)), T((41, 23), (41.5, 17), (44.5, 13))]
    return out

def sagittarius():  # nhân mã chồm hai chân trước, kéo căng cung nhắm về bên phải
    out = ribbon([(21, 57), (11, 53), (5, 62), (8, 76), (3, 88)], 5.5, 0.8)                                        # đuôi bay
    out += [T((17, 57), (10, 59), (8, 68)), T((9, 70), (10, 80), (6, 86))]
    out += ribbon([(34, 68), (31, 80), (37, 88), (36, 97)], 6.5, 2.4) + ribbon([(58, 67), (66, 75), (61, 86)], 5, 2.2)   # chân phía xa
    out += [F((20, 58), (30, 50), (42, 47), (54, 46), (62, 52), (63, 62), (56, 70), (42, 73), (30, 73), (22, 68)),         # thân ngựa
            T((27, 56), (33, 62), (31, 70)), T((48, 52), (54, 58), (52, 67)), T((38, 70), (45, 71.5), (52, 69))]
    out += ribbon([(26, 67), (21, 78), (27, 87), (25, 97)], 7.5, 2.4) + ribbon([(60, 62), (71, 64), (73, 76)], 5.5, 2.2)   # chân phía gần
    out += [FL((22.5, 95), (28, 95), (28.5, 99), (22, 99)), FL((33.5, 95), (38.5, 95), (39, 99), (33, 99)),               # móng
            FL((71, 75), (75.5, 75), (76, 79), (70.5, 79)), FL((58.5, 85), (63.5, 85.5), (63, 89.5), (58, 89))]
    out += [FL((47, 25), (51.5, 22.5), (56, 37), (51.5, 39)), TL((48, 25), (45, 17)), TL((50, 23.5), (48.5, 15)),          # ống tên sau lưng
            F((53, 49), (52, 37), (55, 26), (64, 25), (66, 37), (62, 51)),                                                 # thân người
            T((55, 40), (59, 42), (64, 39)), T((53.5, 47), (58, 49), (62, 48)), TL((55, 27), (62, 40))]
    out += ribbon([(57, 28), (59, 35), (67, 29)], 3.6, 2.6) + ribbon([(63, 28), (72, 27.5), (82, 26.5)], 3.6, 2.6)         # tay kéo dây, tay cầm cung
    out += [O(61, 16, 6.3), T((55, 14.5), (57, 9.5), (62, 8.5), (66.5, 11.5)), T((55.5, 16), (51, 18), (49.5, 23)),        # đầu, tóc bay
            T((54.8, 18.5), (51.5, 21.5), (51.5, 26)), d(63.5, 15), T((64.5, 19.5), (66, 20.3)),
            S((80, 3), (87, 9), (91, 26), (87, 43), (80, 49)), TL((80, 3), (66, 27.5), (80, 49)),                          # cung và dây
            L((63, 27.8), (99, 26)), FL((99.5, 26), (92.5, 22.3), (92.8, 30)), TL((63, 27.8), (59.5, 25)), TL((63, 27.8), (59.8, 31))]
    return out

def capricorn():    # đầu dê núi: sừng dài cong ra sau có vân, tai, râu
    out = mirror([F((37, 55), (24, 52), (16, 58), (27, 63), (37, 61)), T((34, 58), (25, 56.5), (20, 58.5))])
    out += mirror(ribbon([(44, 43), (38, 26), (26, 12), (7, 5)], 8.5, 1.2, ridges=9))
    out += [FL((45.5, 87), (50, 100), (54.5, 87)),
            F((50, 89), (41, 76), (37, 58), (42, 44), (50, 40), (58, 44), (63, 58), (59, 76))]
    out += mirror(eye(42.5, 58, 7.5, 4, 16, pupil=False) + [TL((40.5, 58), (44.5, 58)), T((38.5, 53.5), (43, 51.5), (47.5, 54.5)),
                                                          T((41, 66), (43, 72), (46, 76))])
    out += [FL((46.5, 79), (53.5, 79), (50, 83)), TL((50, 83), (50, 86)), T((46.5, 86.5), (50, 88), (53.5, 86.5)),
            T((47, 45), (50, 42), (53, 45)), T((45, 49), (48, 46.5), (50, 49.5), (52, 46.5), (55, 49)), TL((50, 91), (50, 97))]
    return out

def aquarius():     # bình hai quai nghiêng rót nước thành dòng xuống sóng
    jar = mirror([S((-7, -20), (-19, -16), (-15, -3))], 0) + [
        FL((-6, 28), (6, 28), (8, 33), (-8, 33)),
        F((0, -12), (13, -7), (17, 6), (11, 22), (4, 28), (-4, 28), (-11, 22), (-17, 6), (-13, -7)),
        FL((-6, -12), (-7, -22), (7, -22), (6, -12)), FL((-10, -22), (10, -22), (9, -26), (-9, -26)),
        T((-15, -1), (0, 2), (15, -1)), T((-16.5, 8), (0, 11), (16.5, 8)), TL((-13, 3), (-9, 7), (-5, 3), (-1, 7), (3, 3), (7, 7), (11, 3), (14, 6)),
        T((-12, 15), (0, 18), (12, 15)), T((-6, -16), (0, -15), (6, -16))]
    out = place(jar, 33, 33, 120, 1.12)
    out += ribbon([(58, 47), (67, 56), (62, 66), (70, 77)], 3.6, 1.6) + ribbon([(63, 43), (74, 52), (70, 64), (79, 75)], 3.6, 1.6)
    out += [T((54, 51), (61, 60), (56, 70), (62, 79)), d(84, 66), d(52, 62), d(75, 82)]
    for y, w, ph in ((85, MAIN, 0), (92, THIN, 0.6), (98, THIN, 0)):
        pts = [(x, y + 2.2 * math.sin((x - 28) * 0.52 + ph * math.pi)) for x in range(28, 99, 2)]
        out.append(("S", pts, False, w, False))
    return out

def pisces():       # hai con cá chép uốn mình đuổi nhau thành vòng tròn (âm dương), giữa là ngôi sao
    R, WMAX = 29.0, 17.5
    def pt(th, r):                                    # điểm trên vòng tròn tâm (0, 0): góc th (độ), bán kính r
        return (r * math.cos(math.radians(th)), r * math.sin(math.radians(th)))
    def th_at(s): return 322 - 124 * s                # s = 0 ở mõm .. 1 ở cuống đuôi
    def width(s):                                     # đầu tròn, bụng phình, thuôn dần về đuôi
        return WMAX * max(0.20 if s > 0.5 else 0.0, math.sin(math.pi * s ** 0.58) ** 0.75)
    n = 40
    outer = [pt(th_at(i / n), R + width(i / n) / 2) for i in range(n + 1)]
    inner = [pt(th_at(i / n), R - width(i / n) / 2) for i in range(n + 1)]
    t1 = th_at(1)
    fish = [F(pt(t1 + 3, R + 1.8), pt(t1 - 14, R + 9), pt(t1 - 31, R + 13), pt(t1 - 22, R + 4.5), pt(t1 - 17, R),
              pt(t1 - 23, R - 5), pt(t1 - 29, R - 12), pt(t1 - 13, R - 8), pt(t1 + 3, R - 1.8)),                    # đuôi xoè hai thuỳ
            T(pt(t1 - 2, R + 1), pt(t1 - 14, R + 6), pt(t1 - 25, R + 9.5)), T(pt(t1 - 2, R - 1), pt(t1 - 13, R - 5), pt(t1 - 24, R - 8.5)),
            T(pt(t1 - 3, R), pt(t1 - 10, R + 2), pt(t1 - 18, R + 3.5)), T(pt(t1 - 3, R), pt(t1 - 10, R - 2), pt(t1 - 18, R - 3.5)),
            F(pt(th_at(0.26), R + 6), pt(th_at(0.36), R + 14), pt(th_at(0.52), R + 14.5), pt(th_at(0.66), R + 4.5)),  # vây lưng
            T(pt(th_at(0.37), R + 8.5), pt(th_at(0.43), R + 13)), T(pt(th_at(0.47), R + 8), pt(th_at(0.53), R + 13)),
            F(pt(th_at(0.27), R - 5.5), pt(th_at(0.40), R - 14), pt(th_at(0.47), R - 5)),                           # vây bụng
            F(pt(th_at(0.62), R - 3), pt(th_at(0.72), R - 9), pt(th_at(0.78), R - 2)),
            ("L", outer + inner[::-1], True, MAIN, True)]                                                           # thân
    for i, sv in enumerate((0.33, 0.45, 0.57, 0.69)):                                             # vảy
        w = width(sv)
        for off in ((-5, 0, 5) if i % 2 == 0 else (-2.6, 2.6)):
            if abs(off) < w / 2 - 2.2:
                th = th_at(sv)
                fish.append(T(pt(th + 4.5, R + off - 2.4), pt(th - 2.0, R + off), pt(th + 4.5, R + off + 2.4)))
    tg, te = th_at(0.21), th_at(0.10)
    fish += [T(pt(tg + 1, R + 7), pt(tg - 5, R), pt(tg + 1, R - 7)),                                            # mang
             ("L", [(pt(te, R + 2.2)[0] + 2.1 * math.cos(k * math.pi / 8), pt(te, R + 2.2)[1] + 2.1 * math.sin(k * math.pi / 8)) for k in range(16)],
              True, THIN, False), d(*pt(te, R + 2.2)),
             T(pt(th_at(0.012), R - 1.5), pt(th_at(0.03), R - 0.5), pt(th_at(0.05), R - 1.8)),                      # miệng
             T(pt(th_at(0.02), R - 2.5), pt(th_at(-0.03), R - 6), pt(th_at(-0.01), R - 9.5))]                       # râu
    out = place(fish, 50, 50, 0) + place(fish, 50, 50, 180)
    out += star(50, 50, 8) + [OT(50, 50, 12.5), d(17, 84), d(13, 79.5), d(83, 16), d(87, 20.5)]
    return out

ART = [aries, taurus, gemini, cancer, leo, virgo, libra, scorpio, sagittarius, capricorn, aquarius, pisces]

# ---------------------------------------------------------------- dựng ảnh
def neon(core, blur, glow_gain):
    """Lõi sáng + quầng sáng quanh nó, gộp vào một kênh."""
    glow = core.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: min(150, int(v * glow_gain)))
    return ImageChops.lighter(core, glow)

def mascot(strokes):
    # linh vật thu nhỏ một chút, đặt hơi cao để nhường chỗ cho vòng nguyệt quế
    strokes = laurel() + place(strokes, 50 - 50 * 0.80, 45 - 50 * 0.80, 0, 0.80)
    k = SCALE * SS
    ox, oy = (MW * SS - 100 * k) / 2, (MH * SS - 100 * k) / 2
    im = Image.new("L", (MW * SS, MH * SS), 0)
    dr = ImageDraw.Draw(im)
    def dot(x, y, r): dr.ellipse((ox + x * k - r, oy + y * k - r, ox + x * k + r, oy + y * k + r), fill=255)
    for kind, pts, closed, wt, fill in strokes:
        w = wt * k
        if kind == "D":
            dot(pts[0][0], pts[0][1], w * 0.95); continue
        pl = catmull(pts, closed) if kind == "S" else (pts + [pts[0]] if closed else pts)
        xy = [(ox + x * k, oy + y * k) for x, y in pl]
        if fill: dr.polygon(xy, fill=FILL)                          # mảng thân che các nét vẽ trước đó
        dr.line(xy, fill=255, width=max(1, round(w)), joint="curve")
        for x, y in pl: dot(x, y, w / 2 - 0.5)                      # bo tròn mọi khớp và đầu nét
        if not closed and wt == MAIN:                               # ngôi sao ở hai đầu nét chính hở
            dot(pl[0][0], pl[0][1], w * 0.85); dot(pl[-1][0], pl[-1][1], w * 0.85)
    im = im.resize((MW, MH), Image.LANCZOS)
    core = im.point(lambda v: 0 if v <= FILL + 8 else v)
    return ImageChops.lighter(im, neon(core, 2.6, 1.5))

def spaced(img, font, s, x, y, track):
    """Viết từng chữ với khoảng giãn `track` (kiểu chữ khắc); trả về toạ độ x cuối."""
    dr = ImageDraw.Draw(img)
    for ch in s:
        dr.text((x, y), ch, font=font, fill=255, anchor="ls")
        x += dr.textlength(ch, font=font) + track
    return x - track

def text(font, s, w, h, track, base):
    tw = spaced(Image.new("L", (4, 4), 0), font, s, 0, 0, track)
    box = Image.new("L", (w, h), 0)
    spaced(box, font, s, (w - tw) / 2, base, track)
    return neon(box, 2.0, 1.3)

def date_line(font, fsym, sym, s, w, h):
    probe = Image.new("L", (4, 4), 0)
    sw = ImageDraw.Draw(probe).textlength(sym, font=fsym)
    tw = spaced(probe, font, s, 0, 0, 1.0)
    x = (w - (sw + 8 + tw)) / 2
    box = Image.new("L", (w, h), 0)
    ImageDraw.Draw(box).text((x, 18), sym, font=fsym, fill=255, anchor="ls")
    spaced(box, font, s, x + sw + 8, 18, 1.0)
    return neon(box, 2.0, 1.3)

def main():
    fname = ImageFont.truetype(os.path.join(FONTS, "palab.ttf"), 24)
    fdate = ImageFont.truetype(os.path.join(FONTS, "palab.ttf"), 17)
    fsym = ImageFont.truetype(os.path.join(FONTS, "seguisym.ttf"), 17)
    out = bytearray()
    Z = 2                                                          # ảnh xem trước phóng to cho dễ soát
    sheet = Image.new("RGB", (4 * 216 * Z, 3 * 200 * Z), (0, 0, 0))
    for i, (name, date, sym, c1, c2) in enumerate(SIGNS):
        m = mascot(ART[i]())
        n = text(fname, name.upper(), NW, NH, 2.5, 27)
        dl = date_line(fdate, fsym, sym, date.replace(" - ", " \u2013 "), DW, DH)
        out += m.tobytes() + n.tobytes() + dl.tobytes()
        def tint(im, c):
            lut = []
            for ch_ in range(3):
                lut += [min(255, int(c[ch_] * (min(v, 150) / 150.0) ** 1.6 * 0.55) if v < 200 else int(c[ch_] + (255 - c[ch_]) * 0.72)) for v in range(256)]
            im = Image.merge("RGB", (im, im, im)).point(lut)
            return im.resize((im.width * Z, im.height * Z), Image.NEAREST)
        ox, oy = ((i % 4) * 216 + 4) * Z, ((i // 4) * 200 + 4) * Z
        sheet.paste(tint(m, c1), (ox + 40 * Z, oy))
        sheet.paste(tint(n, c2), (ox, oy + 130 * Z))
        sheet.paste(tint(dl, (230, 240, 255)), (ox, oy + 166 * Z))
    dst = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "main", "zodiac_art.bin")
    open(dst, "wb").write(out)
    print("wrote", os.path.normpath(dst), len(out), "bytes")
    if len(sys.argv) > 1: sheet.save(sys.argv[1])

main()
