# TODO và trạng thái dự án

Cập nhật: 2026-12-30. File này để phiên làm việc sau (kể cả trên máy khác) nắm được dự án đang ở đâu và làm gì tiếp, không cần đọc lại toàn bộ mã nguồn. Lệnh build/nạp ở `CLAUDE.md`, mô tả tính năng ở `README.md`.

## Trạng thái hiện tại

- Firmware có 5 cảnh, giữ nút BOOT hơn 0,8 giây để đổi vòng: bể cá (0, khởi động), sứa biển (1), cá đuối manta (2), hệ mặt trời (3), 12 cung hoàng đạo (4).
- Việc đang làm dở là **cảnh bể cá** (`main/aquarium.cpp`, `main/aquarium.hpp`). Bốn cảnh còn lại coi như xong, không đụng tới.
- Bể cá hiện có: 7 cá neon, sứa nhỏ, cá ngựa, hiệu ứng nước (mặt nước, tia nắng, vân sáng đáy, khúc xạ), phù du 4 loại, đáy cát, san hô cành / não / ống, 2 sao biển, 2 ốc, 6 bụi rong ba kiểu (tảo bẹ, cỏ biển, tảo đỏ). HUD, glitch và nền cyber (thành phố, mưa dữ liệu, máy sủi bọt) đã bỏ theo yêu cầu.
- Đo trên kit cũ: 60 FPS, 11,6 ms mỗi khung (ngân sách 16,6 ms).

### Bản nào đang nằm trên board nào

| Board | Đang chạy | Ghi chú |
|---|---|---|
| Kit cũ (RST 5, DC 6, CS 7, BL 15) | Mã nguồn mới nhất ở `main` | Build bằng `-B build_kit -DBOARD_S3_MINI=0` |
| S3 mini (RST 13, DC 8, CS 9, BL 10) | Bản `s3mini-v1` cũ | Vẫn còn HUD và nền cyber, chưa có phù du mới, san hô, sao biển, ốc, rong mới |

`firmware/s3mini-v1.bin` cũng là bản cũ đó, nên lệnh "nạp S3 mini" hiện nạp ra bể cá cũ.

## Việc cần làm

### 1. Chờ người dùng xem trên màn hình thật

Máy tính không nhìn được màn hình, mọi thứ dưới đây mới chỉ kiểm tra bằng build và FPS. Cần người dùng xác nhận hoặc góp ý:

- [ ] Rong biển mới (thay cho "6 xúc tu" cũ bị chê giả) đã đẹp chưa.
- [ ] San hô, sao biển, ốc, phù du: kích cỡ, màu, vị trí có hợp không.
- [ ] Cả bể kit cũ xoay 180° có đúng chiều không.

### 2. Đưa bể cá mới sang S3 mini

- [ ] Build mặc định (`idf.py build`, thư mục `build/`); `build/` hiện còn là bản cũ.
- [ ] Nạp vào S3 mini, đọc log cổng nối tiếp kiểm tra 60 FPS.
- [ ] Tạo file gộp mới bằng lệnh `merge_bin` trong `CLAUDE.md`. Nên đặt tên và tag mới (ví dụ `s3mini-v2`) thay vì ghi đè `s3mini-v1`, rồi sửa tên file trong `tools/flash_s3mini.ps1`, `CLAUDE.md` và bảng firmware trong `README.md`.
- [ ] `tools/flash_s3mini.ps1` chưa từng nạp thử lên board thật (mới thử trường hợp không có board và sai cổng).

### 3. Vỏ hộp in 3D

- [ ] Bản `enclosure/solidcraft_v2_tilt/` (đáy nghiêng 21,7°, nắp 2,5 mm) chưa in thử. Các kích thước linh kiện là ước lượng, xem mục vỏ hộp trong `README.md`.
- [ ] Sửa file `.sc` cần SolidCraft; MCP SolidCraft chỉ đọc được thư mục tạm của nó nên phải chép file qua lại.

### 4. Dọn dẹp nhỏ

- [ ] Các file chưa theo dõi, cố ý không commit (chỉ có trên máy cũ): `debug.log`, `enclosure/solidcraft_v2/debug.log`, `enclosure/solidcraft_v2_tilt/5mm.png`, `enclosure/solidcraft_v2_tilt/Screenshot 2026-12-30 111327.png`. Hỏi người dùng xoá hay đưa vào `.gitignore`.

## Bản đồ mã cảnh bể cá

Đủ để sửa mà không phải đọc hết `main/aquarium.cpp` (khoảng 1000 dòng).

Hằng số chính (`aquarium.hpp`): màn hình 240×240, `HUD_H = 0`, `SURF_Y = HUD_H + 7` (mặt nước), `FLOOR_Y = 204` (mép trên đáy cát), `MAX_PLANKTON 44`.

Thứ tự vẽ trong `Aquarium::draw()`, từ sau ra trước:

| Hàm | Vẽ gì |
|---|---|
| `drawBackground` | Nước chuyển màu từ xanh ngọc xuống tối |
| `drawLightRays` | Tia nắng xiên |
| `drawFloor` | Đáy cát, đường nhấp nhô lấy từ `dune_[W]` |
| `drawCaustics` | Vân sáng trên cát |
| `drawCorals` | San hô cành (sinh bằng `growCoral` trong `begin()`: đỏ ở (62, FLOOR_Y+10), tím ở (234, FLOOR_Y+16)), san hô não ở x=128, 5 san hô ống quanh x≈196 |
| `drawStarfish` | Hai con: (98, FLOOR_Y+22) R8 cam, (160, FLOOR_Y+27) R6 hồng |
| `drawSnail` | Hai con ốc bò chậm (`Snail`) |
| `drawPlankton` | 4 loại theo `Plankton::type`: đốm, chân chèo, tảo silic, trùng tia |
| `drawWeed` | Rong, theo `Weed::type`: 0 tảo bẹ, 1 cỏ biển, 2 tảo đỏ |
| mồi, `drawSeahorse`, `drawJelly`, `drawFish`, bong bóng | Sinh vật bơi |
| `applyRefraction` | Dịch ngang từng hàng cho cảnh lung linh |
| `drawSurface` | Mặt nước gợn sóng |

Vị trí rong nằm trong bảng `WD` (x, y gốc, kiểu, cao): `{20,232,0,66}, {46,224,1,26}, {106,229,2,44}, {150,236,1,20}, {172,222,0,52}, {222,230,1,30}`. Độ lắc: `5.5*u^1.5*sin(t*1.1+ph-u*2.2) + 2*u*sin(t*0.37+ph*1.7)` với `u` là 0 ở gốc, 1 ở ngọn.

Quy tắc hiệu năng (đã trả giá mới biết):

- `sinf` tốn khoảng 3 µs một lần gọi. Trong vòng lặp theo điểm ảnh hoặc theo hàng phải dùng macro `FSIN` / `FCOS` (tra bảng `sinT_[256]`, đặt ở đầu `aquarium.cpp`).
- Cộng sáng dùng `addLight(px, r5, g6, b5)`. Framebuffer là RGB565 đã đảo byte.
- Hình tròn tô đặc vẽ theo dải ngang số nguyên, không tính khoảng cách từng điểm.
- Cảnh bể cá chạy một nhân. Lần trước tụt xuống 53 FPS, các khâu nặng nhất là tia nắng, khúc xạ, vân sáng, cá ngựa, mặt nước.
- Thêm gì vào bể cũng phải đọc lại dòng log `canh 0: xx FPS, tinh+ve yy ms/khung` và giữ 60 FPS.

## Lưu ý môi trường

- Hai board đều hiện là USB VID 303A, không phân biệt được bằng cổng COM. Nạp nhầm bản thì màn hình tối. Chưa rõ board nào đang cắm thì hỏi người dùng. Số cổng (COM28, COM31 trên máy cũ) đổi theo máy.
- Không có trình biên dịch C++ trên máy tính để chạy thử cảnh. Cách đã dùng: dựng thử hình bằng Python + Pillow trước, rồi chuyển sang C++.
- Thư mục `build_kit/` và `build/` không nằm trong git; máy mới phải `idf.py set-target esp32s3` rồi build lại.
- Người dùng nói tiếng Việt. Chỉ commit và push khi được yêu cầu.
