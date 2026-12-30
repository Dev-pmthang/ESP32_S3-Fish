# Nạp firmware build sẵn cho ESP32-S3 Super Mini (không cần build).
#
#   powershell -ExecutionPolicy Bypass -File tools\flash_s3mini.ps1            # tự tìm cổng COM
#   powershell -ExecutionPolicy Bypass -File tools\flash_s3mini.ps1 -Port COM31
#   powershell -ExecutionPolicy Bypass -File tools\flash_s3mini.ps1 -Bin firmware\ten-khac.bin
#
# Cần Python có esptool (pip install esptool), hoặc ESP-IDF đã cài ở C:\Espressif.
param(
  [string]$Port = "",
  [string]$Bin  = ""
)
$ErrorActionPreference = "Continue"
$repo = Split-Path -Parent $PSScriptRoot
if ($Bin -eq "") { $Bin = Join-Path $repo "firmware\s3mini-v1.bin" }
if (-not (Test-Path $Bin)) { Write-Host "Khong thay file firmware: $Bin"; exit 1 }

# Cong USB cua ESP32-S3 (USB-Serial/JTAG san trong chip) co VID 303A
if ($Port -eq "") {
  $found = @(Get-CimInstance Win32_SerialPort | Where-Object { $_.PNPDeviceID -like "USB\VID_303A*" })
  if ($found.Count -eq 0) { Write-Host "Khong thay board ESP32-S3 nao (USB VID 303A). Cam board, hoac chi ro -Port COMx."; exit 1 }
  if ($found.Count -gt 1) { Write-Host ("Co nhieu board: " + (($found | ForEach-Object { $_.DeviceID }) -join ", ") + ". Chi ro -Port COMx."); exit 1 }
  $Port = $found[0].DeviceID
}

# Tim Python co esptool: python tren PATH truoc, roi moi truong cua ESP-IDF
$py = $null
foreach ($cand in @("python", "py")) {
  if (Get-Command $cand -ErrorAction SilentlyContinue) {
    cmd /c "$cand -c ""import esptool"" >nul 2>nul"
    if ($LASTEXITCODE -eq 0) { $py = $cand; break }
  }
}
if (-not $py) {
  $idfPy = Get-ChildItem "C:\Espressif\python_env\*\Scripts\python.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
  if ($idfPy) { $py = $idfPy.FullName }
}
if (-not $py) { Write-Host "Khong thay esptool. Chay: pip install esptool"; exit 1 }

Write-Host "Nap $Bin vao $Port ..."
& $py -m esptool --chip esp32s3 -p $Port -b 460800 --before default_reset --after hard_reset write_flash 0x0 $Bin
exit $LASTEXITCODE
