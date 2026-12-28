# Cyber Aquarium – ESP32-S3 + ST7789 1.54" (ESP-IDF)

Bể cá phong cách cyberpunk chạy trên màn hình ST7789 240x240 giao tiếp SPI.
Viết thuần ESP-IDF (không dùng Arduino), dùng driver `esp_lcd` có sẵn và bộ vẽ đồ hoạ tự viết.

## Tính năng
- 7 con cá neon dạng wireframe: bơi theo steering, uốn thân/vẫy đuôi, có "xung dữ liệu" chạy dọc thân
- Cá đuổi theo và ăn mồi; tự cho ăn mỗi 90 giây
- Thành phố cyber chìm với cửa sổ nhấp nháy, sàn lưới neon kiểu synthwave
- Mưa dữ liệu, sinh vật phù du, rong biển đung đưa, máy sủi bọt
- HUD: nhiệt độ (giả lập), FPS, số cá/mồi, thời gian chạy; hiệu ứng glitch ngẫu nhiên
- Màn hình khởi động gõ chữ kiểu terminal và thanh tiến trình

## Nối dây (sửa trong `main/board_config.h`)

| ST7789     | ESP32-S3 |
|------------|----------|
| GND        | GND      |
| VCC        | 3V3      |
| SCL/SCK    | GPIO12   |
| SDA/MOSI   | GPIO11   |
| RES        | GPIO5    |
| DC         | GPIO6    |
| CS         | GPIO7    |
| BLK        | GPIO15   |

Nút **BOOT (GPIO0)**: nhấn ngắn để cho ăn, giữ hơn 0.8 s để bật/tắt HUD.

## Build & nạp

Mở **ESP-IDF 5.5 PowerShell/CMD**, sau đó chạy:

```
cd C:\CTY_AUTONOMUS\Project\SW\Prj_Fish
idf.py set-target esp32s3      # chỉ cần lần đầu
idf.py build
idf.py -p COMx flash monitor
```

## Cấu trúc

```
main/
  board_config.h   Chân GPIO, tần số SPI, xoay, invert, độ sáng
  display.*        Driver ST7789 (esp_lcd SPI + DMA, đèn nền LEDC PWM)
  gfx.*            Vẽ trên framebuffer RGB565: line, triangle, circle, font 5x7
  aquarium.*       Mô phỏng và vẽ bể cá
  main.cpp         app_main, double buffer, task render ở core 1
```

Framebuffer 240x240x16 bit (~113 KB) nằm trong RAM nội có DMA. Chương trình cấp 2 buffer:
CPU vẽ buffer này trong lúc DMA gửi buffer kia. Nếu thiếu RAM, chương trình tự chuyển về 1 buffer.

## Xử lý sự cố
- **Màu bị đảo (nền trắng/âm bản):** đổi `TFT_INVERT` thành `0`.
- **Màn hình đen, module không có chân CS:** đặt `PIN_TFT_CS -1`, khi đó SPI tự chuyển sang mode 3.
- **Hình bị lệch hoặc có dải rác sau khi xoay:** kiểm tra offset (gap) trong `display.cpp`.
- **Hình bị nhiễu:** giảm `TFT_SPI_FREQ_HZ` xuống 26 hoặc 20 MHz. Nếu dây ngắn, có thể thử 80 MHz.

## Vỏ hộp hologram (in 3D)

Thư mục `enclosure/solidcraft/` chứa thiết kế vỏ hộp cho màn hình 1.54" + ESP32-S3 Super Mini + lăng kính 30×30×30 mm:

| File | Nội dung |
|---|---|
| `hologram_box.sc` | Bản thiết kế SolidCraft có tham số (nguồn chính) |
| `hologram_box.step` | Hộp + nắp + mô hình màn hình và ESP32 |
| `base.stl`, `lid.stl` | File in, đã đặt sẵn tư thế in (nắp úp ngược), không cần support |

- Kích thước ngoài 50,4 × 50,4 × 15,3 mm, ô lăng kính 30,4 mm nằm giữa nắp.
- Màn hình bắt vào nắp bằng 4 vít M2 × 4 tự ren, từ dưới lên.
- Nắp bắt vào hộp bằng 4 vít M2.5 × 10 từ đáy lên, trụ đồng M2.5 cấy vào trụ dưới nắp.
- Cổng USB-C của ESP32 nằm ngang mặt ngoài vách.

**Chưa kiểm chứng trên linh kiện thật.** Các số sau là ước lượng, cần đo lại trước khi in: vị trí và đường kính 4 lỗ góc PCB màn hình, vị trí và độ dày kính, đường kính ngoài trụ đồng, độ nhô cổng USB-C khỏi mép board.

`enclosure/enclosure.py` là bản nháp đầu bằng build123d, đã cũ so với bản SolidCraft.

## Cảnh sứa biển (mặc định)

`main/jellyfish.cpp` vẽ một con sứa phát quang trên nền đen, 60 khung/giây:

- Chuông sứa tô từng điểm ảnh (khử răng cưa, dither), co bóp theo nhịp co nhanh – thả chậm, vành chuông co trễ hơn đỉnh.
- 14 xúc tu và 4 tay miệng là chuỗi mềm mô phỏng lực cản nước, trôi theo thân.
- Hai nhân CPU cùng vẽ một khung: nhân 0 vẽ hàng chẵn, nhân 1 vẽ hàng lẻ.
- SPI chạy 80 MHz (`TFT_SPI_FREQ_HZ`); ở 40 MHz màn hình chỉ nhận được tối đa khoảng 43 khung/giây.

Nút BOOT: nhấn ngắn để chạm vào sứa (co mạnh, loé sáng), giữ hơn 0,8 giây để đổi sang cảnh bể cá.

Tuỳ chỉnh trong `main/jellyfish.cpp`: `R0`, `H0` (cỡ sứa), `OCEAN_BG` (`true` để bật nền xanh đại dương, tia nắng và tuyết biển). Cảnh khởi động chọn bằng `SCENE_DEFAULT` trong `main/board_config.h`.

## Các bản firmware build sẵn

Mỗi phiên bản có một tag git (mã nguồn) và một file gộp trong `firmware/` (bootloader + bảng phân vùng + chương trình), nạp thẳng ở địa chỉ 0x0, không cần build:

```
python -m esptool --chip esp32s3 -p COM28 -b 460800 write_flash 0x0 firmware/<tên-bản>.bin
```

| Bản | Nội dung |
|---|---|
| `aquarium-v1` | Bể cá cyber đầu tiên: 7 con cá neon, HUD, SPI 40 MHz (nút BOOT: cho ăn, giữ để bật/tắt HUD) |
| `jellyfish-v1` | Sứa biển neon trên nền đen, 60 khung/giây, SPI 80 MHz (giữ nút BOOT để đổi sang bể cá) |
| `jellyfish-v2` | Như `jellyfish-v1`, tay miệng ở giữa thân uốn lượn, xoắn và xoè/khép theo nhịp co |
| `solar-v1` | Hệ mặt trời: Mặt Trời + 8 hành tinh quay 3D, vành đai Sao Thổ, Mặt Trăng, tiểu hành tinh, sao chổi; 60 khung/giây. Bốn cảnh trong một bản (giữ nút BOOT để đổi vòng: bể cá → sứa → cá đuối manta → hệ mặt trời; nhấn ngắn ở hệ mặt trời để tua nhanh) |
| `zodiac-v1` | 12 cung hoàng đạo kiểu đèn neon: linh vật huy hiệu tự vẽ, tên cung chữ hoa kiểu La Mã, ký hiệu và ngày tháng, chòm sao lấp lánh. Năm cảnh trong một bản (giữ nút BOOT để đổi vòng). Chi tiết ở mục "Ghi chú bản zodiac-v1" bên dưới |

Cấu hình chân trong `main/board_config.h` nằm sẵn trong file `.bin`; đổi dây nối thì phải build lại từ tag tương ứng.

## Ghi chú bản zodiac-v1

Cảnh 12 cung hoàng đạo (cảnh số 4, cũng là cảnh khởi động). Mỗi cung hiện 8 giây rồi tự sang cung kế; nhấn ngắn nút BOOT để sang ngay, giữ hơn 0,8 giây để đổi cảnh. Board không có đồng hồ thật nên chỉ chạy vòng 12 cung, không tự chọn cung theo ngày.

Màn hình mỗi cung, từ trên xuống:

1. **Linh vật** kiểu huy hiệu neon, tự vẽ hoàn toàn (không dùng hình có sẵn): mảng thân sáng mờ viền ống neon dày, chi tiết nét mảnh (vân sừng, lông, vảy, nếp áo), ôm phía dưới là vòng nguyệt quế. Linh vật trôi nhẹ lên xuống.
2. **Tên cung** tiếng Việt có dấu, chữ hoa Palatino Linotype giãn rộng kiểu chữ khắc La Mã.
3. **Ký hiệu cung** (♈ … ♓) và **khoảng ngày**.
4. **Chòm sao** của cung: sao hiện lần lượt, nét nối mọc dài ra, sao nhấp nháy và thỉnh thoảng loé thành tia, có đốm sáng chạy dọc nét nối. Hình chòm sao là hình que cách điệu, không theo toạ độ thiên văn.

Hiệu ứng neon: linh vật, tên, ngày lần lượt bật chập chờn rồi sáng đều, thở nhẹ, thỉnh thoảng nháy; hết lượt thì tắt dần. Mỗi cung có hai màu neon riêng (linh vật và tên).

| Cung | Ngày | Linh vật |
|---|---|---|
| Bạch Dương | 21/3 – 19/4 | đầu cừu đực, sừng xoắn ốc có vân |
| Kim Ngưu | 20/4 – 20/5 | đầu bò đực, sừng cong, khuyên mũi |
| Song Tử | 21/5 – 21/6 | hai anh em song sinh nhìn nghiêng quay mặt vào nhau, khoác áo choàng La Mã |
| Cự Giải | 22/6 – 22/7 | cua nhìn từ trên |
| Sư Tử | 23/7 – 22/8 | đầu sư tử, bờm hai lớp tia |
| Xử Nữ | 23/8 – 22/9 | thiếu nữ tóc dài, vương miện sao, bông lúa |
| Thiên Bình | 23/9 – 23/10 | cái cân hai đĩa |
| Bọ Cạp | 24/10 – 22/11 | bọ cạp đuôi cong có ngòi |
| Nhân Mã | 23/11 – 21/12 | nhân mã chồm hai chân trước, kéo căng cung |
| Ma Kết | 22/12 – 19/1 | đầu dê núi, sừng dài, có râu |
| Bảo Bình | 20/1 – 18/2 | bình hai quai rót nước xuống sóng |
| Song Ngư | 19/2 – 20/3 | hai cá chép đuổi nhau quanh ngôi sao |

Tệp liên quan:

- `main/zodiac.cpp`, `main/zodiac.hpp`: cảnh hoàng đạo; bảng chòm sao `CST` và màu neon `COL_M`, `COL_N` nằm trong `zodiac.cpp`.
- `tools/make_zodiac_art.py`: vẽ linh vật (các hàm `aries()` … `pisces()`), tên và dòng ngày, xuất ra `main/zodiac_art.bin` (346 KB, nhúng vào firmware). Chạy lại bằng `python tools/make_zodiac_art.py [ảnh_xem_trước.png]`; cần Pillow và hai phông có sẵn của Windows (Palatino Linotype, Segoe UI Symbol).
- Đo trên board: 60 khung/giây, khoảng 4 ms mỗi khung.

Tag `zodiac-v1` đã được dời từ commit `165880e` (bộ linh vật nét đơn đầu tiên, có vòng neon quanh màn hình) sang bản này.
