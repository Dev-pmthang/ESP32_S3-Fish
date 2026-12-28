// ============================================================
//  CYBER AQUARIUM  -  ESP-IDF
//  ESP32-S3 + ST7789 1.54" 240x240 SPI (esp_lcd + DMA)
//
//  Bốn cảnh: bể cá cyber (0), sứa biển (1), cá đuối manta (2), hệ mặt trời (3), 12 cung hoàng đạo (4). Cảnh khởi động: SCENE_DEFAULT.
//  Nút BOOT (GPIO0):  nhấn ngắn  -> chạm vào sứa / cá đuối (loé sáng, bơi nhanh) hoặc cho cá ăn
//                     giữ > 0.8s -> đổi sang cảnh kế tiếp
// ============================================================
#include <stdio.h>
#include <string.h>
#include "aquarium.hpp"
#include "board_config.h"
#include "display.h"
#include "gfx.h"
#include "jellyfish.hpp"
#include "manta.hpp"
#include "solar.hpp"
#include "zodiac.hpp"

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char* TAG = "aquarium";

static constexpr size_t FB_BYTES = LCD_H_RES * LCD_V_RES * sizeof(uint16_t);

static uint16_t* s_fb[2] = {nullptr, nullptr};
static int       s_nfb   = 0;
static int       s_cur   = 0;

static Gfx            s_gfx(LCD_H_RES, LCD_V_RES);
static aqua::Aquarium   s_tank(s_gfx);
static jelly::Jellyfish s_jelly(s_gfx);
static manta::Manta     s_manta(s_gfx);
static solar::System    s_solar(s_gfx);
static zodiac::Zodiac   s_zodiac(s_gfx);
extern const uint8_t    zodiac_art_start[] asm("_binary_zodiac_art_bin_start");
static volatile int     s_scene = SCENE_DEFAULT;

static SemaphoreHandle_t s_go = nullptr, s_done = nullptr;

static inline uint32_t millis() { return (uint32_t)(esp_timer_get_time() / 1000); }

// Lấy framebuffer kế tiếp để vẽ (double buffer: vẽ A trong lúc DMA gửi B)
static void beginFrame() {
  if (s_nfb == 1) display::waitDone();
  s_gfx.setBuffer(s_fb[s_cur]);
}
static void endFrame() {
  display::flush(s_fb[s_cur]);
  if (s_nfb == 2) s_cur ^= 1;
}

static void bootSplash() {
  static const char* lines[] = {
    "> CYBER AQUARIUM v1.0",
    "> MCU   : ESP32-S3",
    "> SDK   : ESP-IDF",
    "> PANEL : ST7789 240x240",
    "> BUS   : SPI + DMA",
    "> LOADING BIO-SIM...",
  };
  const uint16_t green = Gfx::rgb(0, 255, 160), cyan = Gfx::rgb(0, 220, 255);
  const int nLines = sizeof(lines) / sizeof(lines[0]);
  char part[32];
  int bl = 0;

  // Gõ chữ từng ký tự
  for (int li = 0; li < nLines; ++li) {
    int n = strlen(lines[li]);
    for (int i = 1; i <= n; i += 2) {
      beginFrame();
      s_gfx.fill(Gfx::BLACK);
      for (int k = 0; k < li; ++k) s_gfx.text(lines[k], 16, 34 + k * 14, green);
      int m = i < n ? i : n;
      memcpy(part, lines[li], m); part[m] = 0;
      s_gfx.text(part, 16, 34 + li * 14, green);
      s_gfx.fillRect(16 + m * 6, 34 + li * 14, 5, 8, green);
      endFrame();
      if (bl < TFT_BRIGHTNESS) display::setBrightness(bl += 6);
    }
    vTaskDelay(pdMS_TO_TICKS(60));
  }

  // Thanh tiến trình
  const int bx = 20, by = 150, bw = 200, bh = 10;
  for (int p = 0; p <= 100; p += 4) {
    beginFrame();
    s_gfx.fill(Gfx::BLACK);
    for (int k = 0; k < nLines; ++k) s_gfx.text(lines[k], 16, 34 + k * 14, green);
    s_gfx.rect(bx, by, bw, bh, cyan);
    s_gfx.fillRect(bx + 2, by + 2, (bw - 4) * p / 100, bh - 4, cyan);
    snprintf(part, sizeof(part), "%d%%", p);
    s_gfx.text(part, 120, by + 16, cyan, Gfx::TC);
    if (p == 100) s_gfx.text("SYSTEM ONLINE", 120, 190, Gfx::rgb(255, 60, 220), Gfx::TC, 2);
    endFrame();
    vTaskDelay(pdMS_TO_TICKS(15));
  }
  display::setBrightness(TFT_BRIGHTNESS);
  vTaskDelay(pdMS_TO_TICKS(700));
}

// Nhân 0: vẽ các hàng chẵn của cảnh sứa / cá đuối song song với render_task (nhân 1)
static void worker_task(void*) {
  for (;;) {
    xSemaphoreTake(s_go, portMAX_DELAY);
    if (s_scene == 4) s_zodiac.draw(0); else if (s_scene == 3) s_solar.draw(0); else if (s_scene == 2) s_manta.draw(0); else s_jelly.draw(0);
    xSemaphoreGive(s_done);
  }
}

static void render_task(void*) {
  bootSplash();
  s_tank.begin();
  s_jelly.begin();
  s_manta.begin();
  s_solar.begin();
  s_zodiac.begin(zodiac_art_start);
  int scene = SCENE_DEFAULT;

  uint32_t last = millis(), fpsT = last;
  int frames = 0;
  int64_t lastUs = esp_timer_get_time(), nextUs = lastUs, drawUs = 0;
  uint32_t logT = last;
  int logFrames = 0;
  bool prev = true, longFired = false;
  uint32_t pressAt = 0;

  for (;;) {
    uint32_t now = millis();
    int64_t nowUs = esp_timer_get_time();
    float dt = (nowUs - lastUs) * 1e-6f;
    if (dt > 0.05f) dt = 0.05f;
    lastUs = nowUs;
    last = now;

    // ---- Nút bấm: ngắn = chạm sứa / cho cá ăn, giữ = đổi cảnh
    bool btn = gpio_get_level((gpio_num_t)PIN_BTN_FEED);
    if (!btn && prev) { pressAt = now; longFired = false; }
    if (!btn && !longFired && now - pressAt > 800) { scene = (scene + 1) % 5; s_scene = scene; longFired = true; }
    if (btn && !prev && !longFired && now - pressAt > 30) {
      if (scene == 1) s_jelly.poke(); else if (scene == 2) s_manta.poke(); else if (scene == 3) s_solar.poke(); else if (scene == 4) s_zodiac.poke(); else s_tank.feed(now);
    }
    prev = btn;

    int64_t t0 = esp_timer_get_time();
    if (scene == 1) s_jelly.update(dt); else if (scene == 2) s_manta.update(dt); else if (scene == 3) s_solar.update(dt); else if (scene == 4) s_zodiac.update(dt); else s_tank.update(dt, now);
    beginFrame();
    if (scene != 0) {
      // Hai nhân cùng vẽ một khung: nhân 0 vẽ hàng chẵn, nhân 1 vẽ hàng lẻ
      xSemaphoreGive(s_go);
      if (scene == 4) s_zodiac.draw(1); else if (scene == 3) s_solar.draw(1); else if (scene == 2) s_manta.draw(1); else s_jelly.draw(1);
      xSemaphoreTake(s_done, portMAX_DELAY);
    } else s_tank.draw(now);
    drawUs += esp_timer_get_time() - t0;
    endFrame();

    ++frames;
    if (now - fpsT >= 1000) {
      s_tank.setFps(frames * 1000.0f / (now - fpsT));
      frames = 0;
      fpsT = now;
    }
    if (++logFrames, now - logT >= 5000) {
      ESP_LOGI(TAG, "canh %d: %.1f FPS, tinh+ve %.2f ms/khung", scene, logFrames * 1000.0f / (now - logT),
               drawUs / 1000.0f / logFrames);
      logFrames = 0; drawUs = 0; logT = now;
    }

    // Giữ nhịp 60 khung/giây (panel cũng quét 60 Hz)
    nextUs += 1000000 / TARGET_FPS;
    int64_t slack = nextUs - esp_timer_get_time();
    if (slack < -20000) { nextUs = esp_timer_get_time(); slack = 0; }
    vTaskDelay(slack > 1000 ? pdMS_TO_TICKS(slack / 1000) : 1);   // luôn nhường CPU cho IDLE (watchdog)
  }
}

extern "C" void app_main(void) {
  gpio_config_t btn = {};
  btn.pin_bit_mask = 1ULL << PIN_BTN_FEED;
  btn.mode         = GPIO_MODE_INPUT;
  btn.pull_up_en   = GPIO_PULLUP_ENABLE;
  ESP_ERROR_CHECK(gpio_config(&btn));

  // Framebuffer phải nằm trong RAM nội có DMA. Thử 2 buffer, thiếu RAM thì dùng 1.
  for (int i = 0; i < 2; ++i) {
    s_fb[i] = (uint16_t*)heap_caps_malloc(FB_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_fb[i]) break;
    ++s_nfb;
  }
  if (s_nfb == 0) {
    ESP_LOGE(TAG, "Khong du RAM cho framebuffer (%u bytes)", (unsigned)FB_BYTES);
    return;
  }
  ESP_LOGI(TAG, "Framebuffer: %d x %u bytes, free internal heap: %u", s_nfb, (unsigned)FB_BYTES,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));

  ESP_ERROR_CHECK(display::init());
  display::setBrightness(0);

  s_go   = xSemaphoreCreateBinary();
  s_done = xSemaphoreCreateBinary();
  xTaskCreatePinnedToCore(worker_task, "render0", 8192, nullptr, 5, nullptr, 0);
  xTaskCreatePinnedToCore(render_task, "render", 8192, nullptr, 5, nullptr, 1);
}
