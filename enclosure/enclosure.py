"""
Hop Cyber Aquarium - LCD 1.54" ST7789 (module "1.54TFT-SPI-ST7789 Ver1.1") + ESP32-S3 Super Mini
Chay:  .venv\\Scripts\\python.exe enclosure.py
Xuat:  out/base.stl, out/lid.stl      (de in)
       out/assembly.step              (hop + man hinh + ESP32 de xem thu)
       out/preview.png

Bo cuc (man hinh ngua len, goc toa do = tam PCB man hinh, z=0 = day hop):
  - Day hop: ESP32 nam tren san, cong USB-C thong ra vach -X
  - PCB man hinh dat len 4 tru goc, vach hop dinh vi 4 canh PCB
  - Nap: che het vien man hinh, chi chua o vuong de dat lang kinh len mat kinh
  - Khong han header: han day truc tiep tu hang pad 2.54 cua man hinh (dau -X)
    xuong pad cua ESP32 nam ngay ben duoi.

LUU Y: kich thuoc man hinh lay tu trang ban hang + uoc luong tu anh san pham.
       Cac so co ghi (DO LAI!) can do bang thuoc kep truoc khi in.
"""
from pathlib import Path
from build123d import (Align, Axis, Box, Color, Compound, Cylinder, Pos,
                       export_step, export_stl, fillet)

HERE = Path(__file__).parent

# ====================== THAM SO (mm) ======================
# --- Lang kinh ---
PRISM_SIDE = 30.0     # canh day lang kinh lap phuong 30x30x30 (nguoi dung cung cap)
PRISM_CLR  = 0.3      # khe ho tong quanh lang kinh

# --- Man hinh 1.54" ST7789 pho thong (8 pad, khong header) ---
PCB_L, PCB_W = 43.79, 32.11       # (DO LAI!) theo trang ban hang
PCB_T      = 1.6      # day PCB (DO LAI! co ban 1.2)
GLASS_L, GLASS_W = 33.72, 31.52   # tam kinh + den nen
LCD_T      = 1.8      # kinh + den nen + bang keo nho len khoi mat PCB (DO LAI!)
GLASS_X0   = 5.2      # tu mep PCB phia hang pad den mep kinh (DO LAI! uoc luong tu anh)
AA         = 27.72    # vung hien thi
AA_IN_GLASS = 1.45    # tu mep kinh (phia hang pad) den vung hien thi
HOLE_D, HOLE_EDGE = 2.0, 2.5      # 4 lo vit goc (chi de ve mo hinh, hop khong dung)
# Tam vung hien thi lech so voi tam PCB (+ = ve phia cap FPC, - = ve phia hang pad)
AA_OFF_X   = GLASS_X0 + AA_IN_GLASS + AA / 2 - PCB_L / 2
AA_OFF_Y   = 0.0

# --- ESP32-S3 Super Mini (mo hinh gia lap - DO LAI board that) ---
ESP_L, ESP_W, ESP_T = 23.5, 18.0, 1.2
USB_W, USB_H = 9.8, 4.2           # lo cong USB-C tren vach

# --- Vo hop ---
WALL  = 2.0           # day vach
FLOOR = 1.6           # day san
LID_T = 3.0           # day nap (thanh o vuong giu lang kinh)
CLR   = 0.3           # khe ho quanh PCB
GAP   = 0.3           # khe giua mat kinh va mat duoi nap
CAV_H = 8.0           # khoang trong duoi PCB (ESP32 cao ~4.4 + day han)
POST  = 5.0           # canh tru do PCB o 4 goc
R_OUT = 3.0           # bo goc ngoai
# ==========================================================

BOT = (Align.CENTER, Align.CENTER, Align.MIN)

Li, Wi = PCB_L + 2 * CLR, PCB_W + 2 * CLR          # long hop
Lo, Wo = Li + 2 * WALL, Wi + 2 * WALL              # ngoai hop
Z_PCB = FLOOR + CAV_H                              # mat duoi PCB man hinh
Hb = Z_PCB + PCB_T + LCD_T + GAP                   # cao day hop
WIN = PRISM_SIDE + PRISM_CLR
ESP_X0 = -Li / 2 + 0.3                             # mep board ESP phia USB


def rounded_box(l, w, h):
    b = Box(l, w, h, align=BOT)
    return fillet(b.edges().filter_by(Axis.Z), R_OUT)


def make_base():
    base = rounded_box(Lo, Wo, Hb) - Pos(0, 0, FLOOR) * Box(Li, Wi, Hb, align=BOT)

    # 4 tru goc do PCB
    for sx in (-1, 1):
        for sy in (-1, 1):
            base += Pos(sx * (Li - POST) / 2, sy * (Wi - POST) / 2, FLOOR) * Box(
                POST, POST, CAV_H, align=BOT)

    # Khay giu ESP32: 2 thanh doc + 1 chan cuoi
    rail_t, rail_h = 1.2, 3.0
    for sy in (-1, 1):
        y = sy * (ESP_W / 2 + 0.2 + rail_t / 2)
        base += Pos(ESP_X0 + 3 + (ESP_L - 3) / 2, y, FLOOR) * Box(ESP_L - 3, rail_t, rail_h, align=BOT)
    base += Pos(ESP_X0 + ESP_L + 0.3 + rail_t / 2, 0, FLOOR) * Box(rail_t, 10, rail_h, align=BOT)

    # Lo USB-C
    usb_z = FLOOR + ESP_T + 1.7
    base -= Pos(-Lo / 2 + WALL / 2, 0, usb_z) * Box(WALL + 2, USB_W, USB_H)
    return base


def make_lid():
    lid = Pos(0, 0, Hb) * rounded_box(Lo, Wo, LID_T)
    # O vuong cho lang kinh, canh dung tam vung hien thi
    lid -= Pos(AA_OFF_X, AA_OFF_Y, Hb - 1) * Box(WIN, WIN, LID_T + 2, align=BOT)
    # 4 gan o 4 goc: cai vao long hop va de mep PCB xuong tru.
    # Dat o goc de ne hang pad han day (dau -X) va cap FPC (dau +X).
    tab_t, tab_w, tab_h = 1.2, 4.5, LCD_T + GAP - 0.1
    for sx in (-1, 1):
        for sy in (-1, 1):
            x = sx * (Li / 2 - 0.15 - tab_t / 2)
            y = sy * (Wi / 2 - 0.4 - tab_w / 2)
            lid += Pos(x, y, Hb - tab_h) * Box(tab_t, tab_w, tab_h, align=BOT)
    return lid


def make_display():
    """Mo hinh gia lap module LCD 1.54" (hang pad o dau -X, cap FPC o dau +X)."""
    x0, z = -PCB_L / 2, Z_PCB
    LOW = (Align.MIN, Align.CENTER, Align.MIN)
    pcb = Pos(x0, 0, z) * Box(PCB_L, PCB_W, PCB_T, align=LOW)
    for sx in (-1, 1):
        for sy in (-1, 1):
            pcb -= Pos(sx * (PCB_L / 2 - HOLE_EDGE), sy * (PCB_W / 2 - HOLE_EDGE), z - 1) * Cylinder(
                HOLE_D / 2, PCB_T + 2, align=BOT)
    for i in range(8):                                   # 8 pad 2.54
        pcb -= Pos(x0 + 2.5, (i - 3.5) * 2.54, z - 1) * Cylinder(0.5, PCB_T + 2, align=BOT)
    glass = Pos(x0 + GLASS_X0, 0, z + PCB_T) * Box(GLASS_L, GLASS_W, LCD_T, align=LOW)
    aa = Pos(x0 + GLASS_X0 + AA_IN_GLASS, 0, z + PCB_T + LCD_T) * Box(AA, AA, 0.05, align=LOW)
    fpc = Pos(x0 + GLASS_X0 + GLASS_L, 0, z + PCB_T) * Box(2.5, 14, 1.2, align=LOW)
    reg = Pos(x0 + 9, 0, z - 1.6) * Box(4.5, 2.6, 1.6, align=LOW)       # U7 mat sau
    parts = [pcb, glass, aa, fpc, reg]
    for p, c in zip(parts, [(0.05, 0.2, 0.6), (0.1, 0.1, 0.1), (0.3, 0.7, 1.0),
                            (0.8, 0.6, 0.2), (0.1, 0.1, 0.1)]):
        p.color = Color(*c)
    return Compound(children=parts)


def make_esp32():
    """Mo hinh gia lap ESP32-S3 Super Mini (khong header), USB-C quay ve -X."""
    z = FLOOR
    pcb = Pos(ESP_X0 + ESP_L / 2, 0, z) * Box(ESP_L, ESP_W, ESP_T, align=BOT)
    usb = Pos(ESP_X0 - 1.0 + 7.35 / 2, 0, z + ESP_T) * Box(7.35, 8.94, 3.2, align=BOT)
    soc = Pos(ESP_X0 + 13.5, 0, z + ESP_T) * Box(7, 7, 0.9, align=BOT)
    ant = Pos(ESP_X0 + ESP_L - 2.0, 0, z + ESP_T) * Box(2.0, 7, 1.2, align=BOT)
    btn = [Pos(ESP_X0 + 5.5, sy * 6.5, z + ESP_T) * Box(3, 2.5, 1.6, align=BOT) for sy in (-1, 1)]
    return Compound(children=[pcb, usb, soc, ant, *btn])


def clash(a, b):
    """The tich giao nhau (mm3) giua 2 khoi."""
    total = 0.0
    for s in a.solids():
        bb, cc = s.bounding_box(), b.bounding_box()
        if (bb.min.X > cc.max.X or bb.max.X < cc.min.X or bb.min.Y > cc.max.Y or
                bb.max.Y < cc.min.Y or bb.min.Z > cc.max.Z or bb.max.Z < cc.min.Z):
            continue
        r = s & b
        if r is not None:
            total += sum(x.volume for x in r.solids())
    return total


if __name__ == "__main__":
    out = HERE / "out"
    out.mkdir(exist_ok=True)
    base, lid, disp, esp = make_base(), make_lid(), make_display(), make_esp32()
    base.label, lid.label, disp.label, esp.label = "base", "lid", "display", "esp32"
    base.color, lid.color = Color(0.17, 0.42, 0.69), Color(0.88, 0.63, 0.19)
    esp.color = Color(0.1, 0.1, 0.1)

    export_stl(base, str(out / "base.stl"))
    # Nap in up nguoc (mat tren ap ban in) -> khong can support
    export_stl(lid.rotate(Axis.X, 180), str(out / "lid.stl"))
    export_step(Compound(label="assembly", children=[base, lid, disp, esp]),
                str(out / "assembly.step"))

    print(f"Kich thuoc ngoai: {Lo:.1f} x {Wo:.1f} x {Hb + LID_T:.1f} mm")
    print(f"O vuong lang kinh: {WIN:.2f} mm, lech tam {AA_OFF_X:+.2f} mm | "
          f"base valid={base.is_valid} lid valid={lid.is_valid}")
    print("--- Kiem tra va cham (mm3, 0 = khong cham) ---")
    for na, a in (("man hinh", disp), ("ESP32", esp)):
        for nb, b in (("day hop", base), ("nap", lid)):
            print(f"  {na:9s} x {nb:8s}: {clash(a, b):.3f}")
    print(f"  man hinh  x ESP32   : {clash(disp, esp):.3f}")
    eb, db = esp.bounding_box(), disp.bounding_box()
    print(f"Khe ho dung: dinh ESP32 z={eb.max.Z:.2f} -> linh kien mat sau man hinh z={db.min.Z:.2f} "
          f"/ mat duoi PCB z={Z_PCB:.2f}")
