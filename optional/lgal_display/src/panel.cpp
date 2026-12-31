// SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
// SPDX-License-Identifier: GPL-3.0-or-later

#include "panel.h"

#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_st7796.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace lgal::display {
namespace {

constexpr const char* TAG = "display";
constexpr size_t kBuffer = kWidth * 24 * sizeof(uint16_t);  // so many lines at once

// The status light has timer 0 and the channels 0 to 2 (lgal/led.h). Slow enough for a small transistor to follow
// also the short pulses of a dark display, and too fast to be seen
constexpr ledc_mode_t kMode = LEDC_LOW_SPEED_MODE;
constexpr ledc_timer_t kTimer = LEDC_TIMER_1;
constexpr ledc_channel_t kChannel = LEDC_CHANNEL_3;
constexpr uint32_t kFullDuty = 1 << 12, kLightHz = 500;

bool sent(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* task) {
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(static_cast<TaskHandle_t>(task), &woken);
    return woken == pdTRUE;
}

esp_err_t start_light(gpio_num_t pin) {
    ledc_timer_config_t timer{};
    timer.speed_mode = kMode;
    timer.duty_resolution = LEDC_TIMER_12_BIT;
    timer.timer_num = kTimer;
    timer.freq_hz = kLightHz;
    timer.clk_cfg = LEDC_AUTO_CLK;
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "timer of the light");
    ledc_channel_config_t channel{};
    channel.gpio_num = pin;
    channel.speed_mode = kMode;
    channel.channel = kChannel;
    channel.timer_sel = kTimer;
    channel.flags.output_invert = 1;
    return ledc_channel_config(&channel);
}

}  // namespace

esp_err_t Panel::begin(const Pins& pins) {
    turned_ = pins.turned;
    ESP_RETURN_ON_ERROR(start_light(pins.backlight), TAG, "light");

    spi_bus_config_t bus{};
    bus.sclk_io_num = pins.sclk;
    bus.mosi_io_num = pins.mosi;
    bus.miso_io_num = pins.miso;
    bus.quadwp_io_num = bus.quadhd_io_num = GPIO_NUM_NC;
    bus.max_transfer_sz = kBuffer;
    ESP_RETURN_ON_ERROR(spi_bus_initialize(pins.host, &bus, SPI_DMA_CH_AUTO), TAG, "SPI bus");

    esp_lcd_panel_io_spi_config_t io_config{};
    io_config.cs_gpio_num = pins.cs;
    io_config.dc_gpio_num = pins.dc;
    io_config.pclk_hz = static_cast<unsigned>(pins.clock_mhz) * 1000 * 1000;
    io_config.trans_queue_depth = 4;
    io_config.on_color_trans_done = sent;
    io_config.user_ctx = xTaskGetCurrentTaskHandle();
    io_config.lcd_cmd_bits = io_config.lcd_param_bits = 8;
    esp_lcd_panel_io_handle_t io = nullptr;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(pins.host, &io_config, &io), TAG, "SPI device");

    esp_lcd_panel_dev_config_t config{};
    config.reset_gpio_num = pins.reset;
    config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR;
    config.bits_per_pixel = 16;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7796(io, &config, &panel_), TAG, "panel");
    ESP_RETURN_ON_ERROR(wake(), TAG, "start of the panel");

    void* buffer = heap_caps_malloc(kBuffer, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    ESP_RETURN_ON_FALSE(buffer, ESP_ERR_NO_MEM, TAG, "buffer");
    lv_display_t* d = lv_display_create(kWidth, kHeight);
    lv_display_set_buffers(d, buffer, nullptr, kBuffer, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_user_data(d, this);
    lv_display_set_flush_cb(d, flush);
    lv_display_set_flush_wait_cb(d, [](lv_display_t*) { ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100)); });
    return ESP_OK;
}

esp_err_t Panel::wake() {
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel_), TAG, "reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel_), TAG, "settings");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel_, true), TAG, "colours");  // IPS
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(panel_, true), TAG, "landscape");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(panel_, turned_, turned_), TAG, "direction");
    return esp_lcd_panel_disp_on_off(panel_, true);
}

void Panel::restart() {
    light(0);
    if (const esp_err_t err = wake(); err != ESP_OK) ESP_LOGW(TAG, "Restart: %s", esp_err_to_name(err));
    lv_obj_invalidate(lv_screen_active());
}

void Panel::light(float duty) {
    ledc_set_duty(kMode, kChannel, static_cast<uint32_t>(duty * kFullDuty + 0.5f));
    ledc_update_duty(kMode, kChannel);
}

void Panel::flush(lv_display_t* d, const lv_area_t* area, uint8_t* pixels) {
    lv_draw_rgb565_swap(pixels, lv_area_get_size(area));  // the panel wants the upper byte first
    ulTaskNotifyTake(pdTRUE, 0);
    const auto* self = static_cast<Panel*>(lv_display_get_user_data(d));
    esp_lcd_panel_draw_bitmap(self->panel_, area->x1, area->y1, area->x2 + 1, area->y2 + 1, pixels);
}

}  // namespace lgal::display
