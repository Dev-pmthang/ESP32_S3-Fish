# Cyber Aquarium – ESP32-S3 + ST7789 1.54" (ESP-IDF)

Bể cá phong cách cyberpunk chạy trên màn hình ST7789 240x240 giao tiếp SPI.
Viết thuần ESP-IDF (không dùng Arduino), dùng driver `esp_lcd` có sẵn và bộ vẽ đồ hoạ tự viết.

## Tính năng
- 7 con cá neon dạng wireframe: bơi theo steering, uốn thân/vẫy đuôi, có "xung dữ liệu" chạy dọc thân
- Cá đuổi theo và ăn mồi; tự cho ăn mỗi 90 giây
- Một con sứa nhỏ bơi lên bằng từng nhịp co chuông rồi thả mình chìm dần, và một con cá ngựa đứng thẳng trôi chậm, vây lưng rung, tự quay đầu theo hướng bơi
- Hiệu ứng nước: mặt nước gợn sóng sát mép trên, tia nắng xiên lay động, vân sáng chạy trên đáy cát, cả cảnh lung linh do khúc xạ, nước xanh ngọc gần mặt và tối dần xuống đáy
- Sinh vật phù du bốn loại trôi theo dòng nước: đốm sáng lấp lánh, giáp xác chân chèo bơi giật từng nhịp, tảo silic tròn, trùng tia thở sáng
- Đáy cát nhấp nhô có san hô cành (đỏ và tím, đầu nhánh lấp lánh), san hô não, cụm san hô ống có xúc tu vẫy, hai con sao biển và hai con ốc bò chậm
- Rong biển ba kiểu đung đưa theo dòng nước: tảo bẹ lá dải có gân giữa, bụi cỏ biển lá mảnh, tảo đỏ có nhánh con mọc so le
- Bong bóng do cá nhả
- Bể cá không hiện thông số nào; nền cyber cũ (thành phố chìm, sàn lưới neon, mưa dữ liệu, máy sủi bọt, HUD, glitch) đã bỏ, còn trong các bản firmware từ `zodiac-v1` trở về trước
- Màn hình khởi động gõ chữ kiểu terminal và thanh tiến trình

## Nối dây (sửa trong `main/board_config.h`)

| ST7789     | ESP32-S3 Super Mini |
|------------|----------|
| GND        | GND      |
| VCC        | 3V3      |
| SCL/SCK    | GPIO12   |
| SDA/MOSI   | GPIO11   |
| RES        | GPIO13   |
| DC         | GPIO8    |
| CS         | GPIO9    |
| BLK        | GPIO10   |

Nút **BOOT (GPIO0)**: nhấn ngắn để cho ăn, giữ hơn 0,8 giây để đổi sang cảnh kế tiếp.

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

### Vỏ hộp V2 (nắp dày vát mép)

Thư mục `enclosure/solidcraft_v2/` (`hologram_box_v2.sc`, `.step`, `base.stl`, `lid.stl`, `preview.png`) là một kiểu dáng khác, cùng linh kiện và cùng cách lắp như V1:

- Thân 54 × 54 mm bo tròn bốn góc bán kính 6 mm, cao 18,3 mm.
- Nắp dày 5 mm, mép trên vát 45° cao 3 mm; ô lăng kính 30,4 mm sâu 5 mm nên lăng kính được giữ bốn phía.
- 4 vít M2.5 × 10 nắp–đáy dời vào giữa hai vách dày (x = ±13 mm), không nằm ở góc.
- Nắp in úp ngược (mặt trên nằm xuống bàn in), mép vát 45° tự đỡ, không cần support.

Cũng chưa kiểm chứng trên linh kiện thật; các số cần đo lại giống V1.

**Bản V2 có nút nhấn** nằm ở `enclosure/solidcraft_v2_buttons/` (`hologram_box_v2_buttons.sc`, `.step`, `base.stl`, `lid.stl`, `button_cap.stl`, `preview.png`). Khác bản trên ở vách đối diện ESP32: 3 lỗ Ø3,7 mm cách nhau 10 mm, tâm cao 5,6 mm, và 3 nắp nút rời (trụ Ø3,3 mm nhô ra 1 mm, vành trong Ø6 × 1 mm; in 3 cái `button_cap.stl`, vành nằm xuống bàn). Nắp hộp giống hệt bản không nút. Chưa có chỗ gá công tắc phía trong.

**Bản V2 đáy nghiêng** nằm ở `enclosure/solidcraft_v2_tilt/` (`hologram_box_v2_tilt.sc`, `.step`, `base.stl`, `lid.stl`, `preview.png`). Nhìn thẳng từ phía trước không thấy rõ hình trong lăng kính, phải kê cạnh đối diện cổng USB-C lên 20 mm; bản này làm sẵn độ nghiêng đó vào đáy hộp:

- Đáy hộp kéo dài xuống thành một khối đế liền, mặt dưới vát nghiêng 21,7° (tương đương kê cạnh đối diện USB-C lên 20 mm trên thân 54 mm). Cạnh có cổng USB-C là cạnh thấp.
- Cạnh thấp được nâng thêm 12 mm để đầu cắm USB-C (chúc xuống theo độ nghiêng) không chạm mặt bàn; tâm cổng cách mặt bàn khoảng 15 mm. Đế cao 12 mm ở cạnh USB-C và 33,5 mm ở cạnh đối diện.
- 4 vít M2.5 × 10 vẫn bắt từ dưới lên: lỗ Ø5,5 mm chạy xuyên khối đế tới hốc đầu vít cũ, sâu 17,6 mm (phía USB-C) và 27,9 mm (phía đối diện), cần tua vít thân nhỏ hơn 5,5 mm và dài trên 32 mm.
- Nắp mỏng lại còn 2,5 mm (V2 là 5 mm), mép trên vát 45° cao 1 mm (tham số `LID_T` 1,5 mm, `COLLAR_H` 1 mm). Lăng kính tựa lên mặt kính màn hình nên chìm 2,8 mm thay vì 5,3 mm. Phía trên lỗ vít màn hình còn 1,3 mm nhựa, phía trên lỗ trụ đồng còn 1,5 mm. `lid.stl` ở thư mục này là nắp mới, lắp vừa cả đáy V2.
- Khoang trong và cách lắp linh kiện giống hệt V2. Vát mép 0,5 mm ở đáy cũ đã bỏ.
- `base.stl` đã xoay sẵn để mặt vát nằm xuống bàn in, không cần support; khối đế đặc, khoảng 83 cm³ (in infill thưa).
- Đổi độ nghiêng bằng tham số `RISE` (mức kê, 20 mm) và `LIFT` (độ nâng cạnh thấp, 12 mm) trong file `.sc`.

Chưa in thử. Số 12 mm tính cho đầu cắm USB-C dài khoảng 22 mm, dày 6,5 mm; đầu cắm dài hơn thì tăng `LIFT`.

## Cảnh sứa biển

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
| `s3mini-v1` | Bản cho **ESP32-S3 Super Mini** với dây mới (RST 13, DC 8, CS 9, BL 10), màn hình xoay 180°. Năm cảnh như `zodiac-v1`, khởi động vào bể cá; bể cá có thêm hiệu ứng nước, sứa nhỏ và cá ngựa; Cự Giải và Xử Nữ đã vẽ lại. Nạp bằng `tools\flash_s3mini.ps1` |

Cấu hình chân trong `main/board_config.h` nằm sẵn trong file `.bin`; đổi dây nối thì phải build lại từ tag tương ứng. Các bản trước `s3mini-v1` dùng dây ban đầu (RST 5, DC 6, CS 7, BL 15).

### Nạp cho ESP32-S3 Super Mini

```
powershell -ExecutionPolicy Bypass -File tools\flash_s3mini.ps1
```

Script tự tìm cổng COM của board (thêm `-Port COMx` nếu có nhiều board) và nạp `firmware/s3mini-v1.bin`. Cần `pip install esptool` hoặc ESP-IDF cài ở `C:\Espressif`. Trong `main/board_config.h`, `BOARD_S3_MINI 1` (mặc định) chọn bộ chân này, `0` chọn dây ban đầu.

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
