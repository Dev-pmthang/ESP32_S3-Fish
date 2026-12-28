#include "display.h"
#include "board_config.h"

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace display {

static const char* TAG = "display";
static constexpr spi_host_device_t LCD_HOST = SPI2_HOST;

static esp_lcd_panel_handle_t s_panel = nullptr;
static SemaphoreHandle_t      s_done  = nullptr;   // "khung trước đã gửi xong"

static bool IRAM_ATTR on_trans_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*,
                                    void*) {
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(s_done, &woken);
  return woken == pdTRUE;
}

static void backlight_init() {
#if PIN_TFT_BL >= 0
  ledc_timer_config_t t = {};
  t.speed_mode      = LEDC_LOW_SPEED_MODE;
  t.duty_resolution = LEDC_TIMER_8_BIT;
  t.timer_num       = LEDC_TIMER_0;
  t.freq_hz         = 20000;
  t.clk_cfg         = LEDC_AUTO_CLK;
  ESP_ERROR_CHECK(ledc_timer_config(&t));

  ledc_channel_config_t c = {};
  c.gpio_num   = PIN_TFT_BL;
  c.speed_mode = LEDC_LOW_SPEED_MODE;
  c.channel    = LEDC_CHANNEL_0;
  c.timer_sel  = LEDC_TIMER_0;
  c.duty       = 0;
  ESP_ERROR_CHECK(ledc_channel_config(&c));
#endif
}

void setBrightness(uint8_t level) {
#if PIN_TFT_BL >= 0
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, level);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
#else
  (void)level;
#endif
}

esp_err_t init() {
  backlight_init();

  s_done = xSemaphoreCreateBinary();
  xSemaphoreGive(s_done);

  spi_bus_config_t bus = {};
  bus.sclk_io_num     = PIN_TFT_SCLK;
  bus.mosi_io_num     = PIN_TFT_MOSI;
  bus.miso_io_num     = -1;
  bus.quadwp_io_num   = -1;
  bus.quadhd_io_num   = -1;
  bus.max_transfer_sz = LCD_H_RES * LCD_V_RES * sizeof(uint16_t);
  ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi bus");

  esp_lcd_panel_io_handle_t io = nullptr;
  esp_lcd_panel_io_spi_config_t io_cfg = {};
  io_cfg.dc_gpio_num         = PIN_TFT_DC;
  io_cfg.cs_gpio_num         = PIN_TFT_CS;
  io_cfg.pclk_hz             = TFT_SPI_FREQ_HZ;
  io_cfg.lcd_cmd_bits        = 8;
  io_cfg.lcd_param_bits      = 8;
  io_cfg.spi_mode            = TFT_SPI_MODE;
  io_cfg.trans_queue_depth   = 10;
  io_cfg.on_color_trans_done = on_trans_done;
  ESP_RETURN_ON_ERROR(
      esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_cfg, &io), TAG, "panel io");

  esp_lcd_panel_dev_config_t pcfg = {};
  pcfg.reset_gpio_num = PIN_TFT_RST;
  pcfg.rgb_ele_order  = LCD_RGB_ELEMENT_ORDER_RGB;
  pcfg.bits_per_pixel = 16;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io, &pcfg, &s_panel), TAG, "st7789");

  ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
  ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, TFT_INVERT));

  // Panel 240x240 nằm trong RAM 240x320 của ST7789 -> bù offset khi xoay
  bool swap = false, mx = false, my = false;
  int gx = 0, gy = 0;
  switch (TFT_ROTATION & 3) {
    case 1: swap = true;  mx = true;              break;
    case 2: mx = true;    my = true;   gy = 80;   break;
    case 3: swap = true;  my = true;   gx = 80;   break;
    default: break;
  }
  ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(s_panel, swap));
  ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, mx, my));
  ESP_ERROR_CHECK(esp_lcd_panel_set_gap(s_panel, gx, gy));
  ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));

  ESP_LOGI(TAG, "ST7789 %dx%d @ %d MHz, SPI mode %d", LCD_H_RES, LCD_V_RES,
           TFT_SPI_FREQ_HZ / 1000000, TFT_SPI_MODE);
  return ESP_OK;
}

void flush(const uint16_t* fb) {
  xSemaphoreTake(s_done, portMAX_DELAY);
  esp_lcd_panel_draw_bitmap(s_panel, 0, 0, LCD_H_RES, LCD_V_RES, fb);
}

void waitDone() {
  xSemaphoreTake(s_done, portMAX_DELAY);
  xSemaphoreGive(s_done);
}

} // namespace display
