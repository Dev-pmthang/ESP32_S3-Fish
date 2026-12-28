"""Tạo main/zodiac_art.bin cho cảnh 12 cung hoàng đạo.

Mỗi cung gồm 3 ảnh cường độ sáng 8 bit (0 = tắt, ~1..150 = quầng sáng, 255 = lõi ống neon):
  linh vật MWxMH, tên cung NWxNH, dòng "ký hiệu + khoảng ngày" DWxDH.

Linh vật là hình tự vẽ (không dùng hình có sẵn): mỗi con là vài nét ống neon uốn cong trong khung 100x100,
đầu mỗi nét hở có một "ngôi sao" - phong cách chòm sao neon. Sửa hình ở các hàm aries() .. pisces() bên dưới.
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
SCALE = 1.12                # 100 đơn vị hình -> 112 điểm ảnh
STROKE = 2.3                # bề dày ống neon (đơn vị hình)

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

# ---------------------------------------------------------------- công cụ vẽ nét
def S(*p):  return ("S", list(p), False)      # đường cong trơn qua các điểm
def SC(*p): return ("S", list(p), True)       # đường cong trơn khép kín
def L(*p):  return ("L", list(p), False)      # đường gấp khúc
def LC(*p): return ("L", list(p), True)       # đa giác
def O(cx, cy, r): return ("O", [(cx, cy)], r) # vòng tròn
def D(x, y): return ("D", [(x, y)], None)     # ngôi sao (chấm sáng)

def mirror(strokes, cx=50):
    """Thêm bản đối xứng qua trục dọc x = cx."""
    return strokes + [(k, [(2 * cx - x, y) for x, y in p], c) for k, p, c in strokes]

def place(strokes, ox, oy, deg=0, sc=1.0):
    """Xoay quanh gốc toạ độ rồi dời tới (ox, oy)."""
    a = math.radians(deg); ca, sa = math.cos(a), math.sin(a)
    return [(k, [(ox + sc * (x * ca - y * sa), oy + sc * (x * sa + y * ca)) for x, y in p], c * sc if k == "O" else c)
            for k, p, c in strokes]

def catmull(pts, closed, n=14):
    m = len(pts)
    if m < 3: return pts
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

# ---------------------------------------------------------------- 12 linh vật (khung 0..100, y hướng xuống)
def aries():        # đầu cừu đực nhìn thẳng, hai sừng cuộn xoắn ốc
    half = [S((43, 35), (31, 22), (16, 22), (7, 36), (10, 54), (23, 62), (33, 55), (32, 43), (24, 40), (20, 47)),
            S((35, 57), (27, 62), (30, 68)),                       # tai
            L((40, 52), (46, 55))]                                  # mắt
    return mirror(half) + [SC((50, 90), (40, 74), (36, 54), (41, 38), (50, 33), (59, 38), (64, 54), (60, 74)),
                           L((45, 78), (50, 83), (55, 78)), L((50, 83), (50, 87))]

def taurus():       # đầu bò đực: sừng lưỡi liềm rộng, khuyên mũi
    half = [SC((37, 33), (24, 31), (13, 21), (11, 6), (4, 22), (13, 37), (32, 43)),
            S((31, 46), (19, 46), (13, 53), (23, 56), (31, 52)),   # tai
            L((38, 55), (45, 58)), D(45, 77)]
    return mirror(half) + [SC((50, 34), (33, 40), (30, 58), (38, 78), (50, 86), (62, 78), (70, 58), (67, 40)),
                           S((44, 85), (43, 92), (50, 96), (57, 92), (56, 85))]

def gemini():       # hai anh em song sinh nắm tay, giữa là một ngôi sao
    half = [O(31, 20, 9),
            L((21, 37), (42, 37), (45, 90), (14, 90), (21, 37)),   # áo choàng
            L((18, 62), (44, 62)),                                  # thắt lưng
            S((21, 40), (11, 32), (8, 18)),                         # tay ngoài giơ lên
            S((42, 41), (47, 47), (50, 50))]                        # tay trong nắm nhau
    return mirror(half) + [D(50, 50), D(50, 8)]

def cancer():       # cua nhìn từ trên: mai tròn, hai càng lớn, sáu chân
    half = [S((31, 49), (20, 42), (15, 31)),
            SC((16, 32), (6, 26), (5, 11), (16, 5), (14, 16), (23, 11), (25, 24)),
            L((26, 60), (13, 58), (6, 66)), L((28, 67), (15, 71), (10, 81)), L((34, 73), (25, 82), (23, 92)),
            L((44, 45), (43, 37)), D(43, 35)]
    return mirror(half) + [SC((50, 44), (69, 48), (76, 60), (66, 72), (50, 76), (34, 72), (24, 60), (31, 48)),
                           S((42, 62), (50, 66), (58, 62))]

def leo():          # đầu sư tử nhìn thẳng, bờm toả tia như mặt trời
    mane = []
    for i in range(16):
        a = math.radians(-90 + i * 22.5)
        r = 46 if i % 2 == 0 else 35
        mane.append((50 + r * math.cos(a), 51 + r * math.sin(a)))
    half = [L((39, 47), (46, 50)), S((38, 34), (33, 28), (40, 29))]
    return mirror(half) + [LC(*mane), SC((50, 80), (37, 70), (32, 51), (38, 35), (50, 31), (62, 35), (68, 51), (63, 70)),
                           LC((45, 61), (55, 61), (50, 67)), S((50, 67), (50, 72), (44, 75)), S((50, 72), (56, 75))]

def virgo():        # thiếu nữ: tóc dài buông, mắt nhắm, đội sao
    half = [S((50, 13), (31, 16), (23, 38), (25, 62), (13, 88)),   # tóc ngoài
            S((37, 30), (33, 50), (35, 66)),                        # tóc trong
            S((41, 37), (44, 39), (47, 37)),                        # mắt nhắm
            S((50, 69), (38, 72), (30, 90))]                        # vai
    return mirror(half) + [SC((50, 19), (61, 25), (63, 41), (50, 56), (37, 41), (39, 25)),
                           S((46, 47), (50, 49), (54, 47)), L((45, 56), (45, 66)), L((55, 56), (55, 66)),
                           D(50, 5), D(38, 9), D(62, 9)]

def libra():        # cái cân
    half = [L((16, 30), (5, 58)), L((16, 30), (27, 58)), L((3, 58), (29, 58)), S((3, 58), (8, 69), (16, 72), (24, 69), (29, 58))]
    return mirror(half) + [L((16, 30), (84, 30)), L((50, 19), (50, 84)), O(50, 14, 4.5),
                           S((33, 90), (42, 85), (50, 83), (58, 85), (67, 90)), L((29, 90), (71, 90))]

def scorpio():      # bọ cạp nhìn từ trên: đuôi cong vút có ngòi
    return [SC((47, 54), (58, 60), (59, 74), (49, 84), (40, 75), (40, 62)),
            S((57, 58), (71, 52), (83, 39), (84, 23), (74, 12), (63, 15)), L((66, 9), (57, 16), (67, 21)),
            D(70, 52), D(82, 40), D(84, 24), D(75, 12),
            S((41, 60), (27, 53), (21, 41)), SC((21, 41), (11, 37), (8, 23), (16, 16), (16, 27), (24, 22), (27, 35)),
            S((46, 56), (41, 44), (45, 34)), SC((45, 34), (37, 28), (38, 14), (47, 10), (45, 20), (53, 18), (53, 30)),
            L((40, 68), (26, 70), (20, 80)), L((42, 77), (30, 83), (26, 93)), L((56, 80), (64, 88), (62, 97)), L((60, 72), (72, 77), (76, 87))]

def sagittarius():  # nhân mã giương cung (quay mặt sang trái)
    return [SC((34, 54), (52, 50), (68, 53), (75, 63), (70, 73), (52, 75), (36, 73), (29, 64)),       # thân ngựa
            L((36, 72), (30, 82), (33, 93)), L((44, 74), (46, 84), (42, 93)),                           # chân trước
            L((64, 74), (60, 84), (64, 94)), L((72, 70), (78, 80), (76, 93)),                           # chân sau
            S((75, 60), (86, 58), (92, 70), (88, 84)),                                                  # đuôi
            S((33, 56), (33, 44), (36, 33)), S((45, 52), (46, 42), (44, 33)), L((36, 33), (44, 33)),    # thân người
            O(40, 23, 7),
            S((22, 9), (9, 33), (22, 57)), L((22, 9), (22, 57)),                                        # cung và dây
            L((2, 33), (42, 35)), L((9, 27), (2, 33), (9, 39))]                                         # mũi tên

def capricorn():    # đầu dê núi: sừng dài cong ra sau, có râu
    half = [SC((45, 42), (38, 23), (24, 9), (7, 5), (20, 18), (30, 32), (38, 47)),
            S((37, 55), (24, 53), (18, 59), (28, 63), (37, 61)),
            L((40, 56), (46, 60))]
    return mirror(half) + [SC((50, 88), (41, 75), (37, 57), (42, 43), (50, 40), (58, 43), (63, 57), (59, 75)),
                           L((46, 77), (50, 81), (54, 77)), L((46, 88), (50, 99), (54, 88))]

def aquarius():     # bình nước nghiêng rót thành dòng, bên dưới là sóng
    jar = mirror([S((-9, -18), (-20, -14), (-15, -2))], 0) + [
        SC((0, -10), (14, -4), (16, 12), (8, 26), (-8, 26), (-16, 12), (-14, -4)),
        L((-7, -10), (-9, -22), (9, -22), (7, -10))]
    return place(jar, 33, 31, 125, 1.25) + [
        S((58, 44), (66, 54), (60, 63), (67, 72)), S((66, 40), (75, 51), (69, 61), (76, 70)),
        L((38, 82), (46, 76), (54, 82), (62, 76), (70, 82), (78, 76), (86, 82), (94, 76)),
        L((38, 94), (46, 88), (54, 94), (62, 88), (70, 94), (78, 88), (86, 94), (94, 88))]

def pisces():       # hai con cá bơi ngược chiều, nối nhau bằng một sợi dây
    fish = [SC((-22, 0), (-8, -11), (10, -9), (22, 0), (10, 9), (-8, 11)),
            L((-22, 0), (-35, -11), (-31, 0), (-35, 11), (-22, 0)),
            S((-3, -10), (2, -18), (9, -9)), S((9, -7), (6, 0), (9, 7)), D(15, -2)]
    return place(fish, 42, 28, 18) + place(fish, 58, 72, 198) + [S((11, 21), (30, 50), (50, 50), (70, 50), (89, 79))]

ART = [aries, taurus, gemini, cancer, leo, virgo, libra, scorpio, sagittarius, capricorn, aquarius, pisces]

# ---------------------------------------------------------------- dựng ảnh
def neon(core, blur, glow_gain):
    """Lõi sáng + quầng sáng quanh nó, gộp vào một kênh."""
    glow = core.filter(ImageFilter.GaussianBlur(blur)).point(lambda v: min(150, int(v * glow_gain)))
    return ImageChops.lighter(core, glow)

def mascot(strokes):
    k = SCALE * SS
    ox, oy = (MW * SS - 100 * k) / 2, (MH * SS - 100 * k) / 2
    im = Image.new("L", (MW * SS, MH * SS), 0)
    d = ImageDraw.Draw(im)
    w = STROKE * k
    def dot(x, y, r): d.ellipse((ox + x * k - r, oy + y * k - r, ox + x * k + r, oy + y * k + r), fill=255)
    for kind, pts, c in strokes:
        if kind == "D":
            dot(pts[0][0], pts[0][1], w * 0.95); continue
        if kind == "O":
            cx, cy = pts[0]
            pl = [(cx + c * math.cos(i * math.pi / 24), cy + c * math.sin(i * math.pi / 24)) for i in range(49)]
            closed = True
        else:
            closed = c
            pl = catmull(pts, closed) if kind == "S" else (pts + [pts[0]] if closed else pts)
        d.line([(ox + x * k, oy + y * k) for x, y in pl], fill=255, width=round(w), joint="curve")
        for x, y in pl: dot(x, y, w / 2 - 0.5)                    # bo tròn mọi khớp và đầu nét
        if not closed:                                            # ngôi sao ở hai đầu nét hở
            dot(pl[0][0], pl[0][1], w * 0.80); dot(pl[-1][0], pl[-1][1], w * 0.80)
    return neon(im.resize((MW, MH), Image.LANCZOS), 3.0, 1.5)

def spaced(img, font, s, x, y, track):
    """Viết từng chữ với khoảng giãn `track` (kiểu chữ khắc); trả về toạ độ x cuối."""
    d = ImageDraw.Draw(img)
    for ch in s:
        d.text((x, y), ch, font=font, fill=255, anchor="ls")
        x += d.textlength(ch, font=font) + track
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
    sheet = Image.new("RGB", (4 * 216, 3 * 200), (0, 0, 0))
    for i, (name, date, sym, c1, c2) in enumerate(SIGNS):
        m = mascot(ART[i]())
        n = text(fname, name.upper(), NW, NH, 2.5, 27)
        d = date_line(fdate, fsym, sym, date.replace(" - ", " \u2013 "), DW, DH)
        out += m.tobytes() + n.tobytes() + d.tobytes()
        def tint(im, c):
            lut = []
            for ch_ in range(3):
                lut += [min(255, int(c[ch_] * (v / 150.0) ** 1.6 * 0.55) if v < 200 else int(c[ch_] + (255 - c[ch_]) * 0.75)) for v in range(256)]
            return Image.merge("RGB", (im, im, im)).point(lut)
        ox, oy = (i % 4) * 216 + 4, (i // 4) * 200 + 4
        sheet.paste(tint(m, c1), (ox + 40, oy))
        sheet.paste(tint(n, c2), (ox, oy + 130))
        sheet.paste(tint(d, (230, 240, 255)), (ox, oy + 166))
    dst = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "main", "zodiac_art.bin")
    open(dst, "wb").write(out)
    print("wrote", os.path.normpath(dst), len(out), "bytes")
    if len(sys.argv) > 1: sheet.save(sys.argv[1])

main()
