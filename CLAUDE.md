# Cyber Aquarium (ESP32-S3 + ST7789 240x240, ESP-IDF 5.5)

Mô tả đầy đủ ở `README.md`. File này ghi các lệnh hay dùng.

**Bắt đầu phiên mới thì đọc `TODO.md` trước**: trạng thái hiện tại, việc đang dở, bản đồ mã cảnh bể cá. Làm xong việc nào thì cập nhật file đó.

## "Nạp S3 mini"

Khi người dùng nói "nạp S3 mini" (hoặc "flash S3 mini"), chạy:

```
powershell -ExecutionPolicy Bypass -File tools\flash_s3mini.ps1
```

- Nạp file build sẵn `firmware/s3mini-v1.bin` ở địa chỉ 0x0, không cần build.
- Tự tìm cổng COM của board (USB VID 303A). Nếu có nhiều board hoặc không tìm thấy, thêm `-Port COMx`; số cổng đổi theo máy và theo lần cắm.
- Cần `esptool` (`pip install esptool`) hoặc ESP-IDF cài ở `C:\Espressif`.
- Nạp xong không kiểm tra được màn hình từ máy tính; hỏi người dùng xem hình đã lên chưa.

Board S3 mini là ESP32-S3 Super Mini, đi dây màn hình ST7789:

| ST7789 | GPIO |
|---|---|
| SCL | 12 |
| SDA | 11 |
| RST | 13 |
| DC | 8 |
| CS | 9 |
| BL | 10 |

Nút là BOOT (GPIO0). Màn hình xoay 180° (`TFT_ROTATION 2`) vì board gắn trong vỏ hộp.

## Hai board, đừng nạp nhầm

Có hai board, cả hai đều hiện là cổng USB VID 303A nên **không phân biệt được bằng cổng COM**:

- **S3 mini** (ESP32-S3 Super Mini, dây mới ở bảng trên): build mặc định, thư mục `build/`.
- **Kit cũ** (dây ban đầu: RST 5, DC 6, CS 7, BL 15): build riêng bằng `idf.py -B build_kit -DBOARD_S3_MINI=0 build`, nạp bằng `idf.py -B build_kit -p COMx flash`.

Nạp bản của board này vào board kia thì màn hình tối. Trước khi nạp, nếu người dùng chưa nói rõ thì hỏi board đang cắm là board nào. Cả hai đều xoay màn hình 180°.

## Build từ mã nguồn

Cấu hình board nằm ở `main/board_config.h`: `BOARD_S3_MINI 1` (mặc định) là S3 mini, `0` là board cũ với dây ban đầu (RST 5, DC 6, CS 7, BL 15, cũng xoay 180°). `SCENE_DEFAULT` chọn cảnh khởi động.

Trong PowerShell thường (không phải cửa sổ ESP-IDF), `C:\Espressif\Initialize-Idf.ps1` không chạy được; dùng:

```
$env:IDF_TOOLS_PATH = 'C:\Espressif'
$env:IDF_PATH = 'C:\Espressif\frameworks\esp-idf-v5.5.6'
$env:PATH = "C:\Espressif\python_env\idf5.5_py3.11_env\Scripts;$env:PATH"
. $env:IDF_PATH\export.ps1
python $env:IDF_PATH\tools\idf.py build
python $env:IDF_PATH\tools\idf.py -p COMx flash
```

Lần đầu sau khi clone cần `idf.py set-target esp32s3`.

Tạo lại file gộp cho S3 mini sau khi build:

```
python -m esptool --chip esp32s3 merge_bin -o firmware\s3mini-v1.bin --flash_mode dio --flash_freq 80m --flash_size 4MB 0x0 build\bootloader\bootloader.bin 0x8000 build\partition_table\partition-table.bin 0x10000 build\cyber_aquarium.bin
```

## Kiểm tra sau khi nạp

Firmware in ra cổng nối tiếp (115200) mỗi 5 giây một dòng `canh N: xx FPS, tinh+ve yy ms/khung`. Cảnh nào cũng phải giữ 60 FPS.
