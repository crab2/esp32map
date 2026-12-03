#include "bsp_display.h"
#include "bsp_pins.h"
#include "bsp_tca9554.h"
#include "esp_lcd_st77916.h"

#include <Arduino.h>
#include <lvgl.h>
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

namespace bsp {

constexpr uint32_t BL_PWM_FREQ_HZ   = 20000;
constexpr uint8_t  BL_PWM_RES_BITS  = 10;
constexpr uint64_t LCD_OPCODE_READ  = 0x0BULL;
constexpr size_t   LVGL_BUF_LINES   = 45;  // 360 * 45 * 2 = 32.4 KB per DMA buffer (x2 = 64.8 KB)

// Official Waveshare Case 2 panel init sequence (register 0x04 == 00 02 7F 7F)
static const st77916_lcd_init_cmd_t s_vendorInitNew[] = {
    {0xF0, (uint8_t[]){0x28}, 1, 0}, {0xF2, (uint8_t[]){0x28}, 1, 0},
    {0x73, (uint8_t[]){0xF0}, 1, 0}, {0x7C, (uint8_t[]){0xD1}, 1, 0},
    {0x83, (uint8_t[]){0xE0}, 1, 0}, {0x84, (uint8_t[]){0x61}, 1, 0},
    {0xF2, (uint8_t[]){0x82}, 1, 0}, {0xF0, (uint8_t[]){0x00}, 1, 0},
    {0xF0, (uint8_t[]){0x01}, 1, 0}, {0xF1, (uint8_t[]){0x01}, 1, 0},
    {0xB0, (uint8_t[]){0x56}, 1, 0}, {0xB1, (uint8_t[]){0x4D}, 1, 0},
    {0xB2, (uint8_t[]){0x24}, 1, 0}, {0xB4, (uint8_t[]){0x87}, 1, 0},
    {0xB5, (uint8_t[]){0x44}, 1, 0}, {0xB6, (uint8_t[]){0x8B}, 1, 0},
    {0xB7, (uint8_t[]){0x40}, 1, 0}, {0xB8, (uint8_t[]){0x86}, 1, 0},
    {0xBA, (uint8_t[]){0x00}, 1, 0}, {0xBB, (uint8_t[]){0x08}, 1, 0},
    {0xBC, (uint8_t[]){0x08}, 1, 0}, {0xBD, (uint8_t[]){0x00}, 1, 0},
    {0xC0, (uint8_t[]){0x80}, 1, 0}, {0xC1, (uint8_t[]){0x10}, 1, 0},
    {0xC2, (uint8_t[]){0x37}, 1, 0}, {0xC3, (uint8_t[]){0x80}, 1, 0},
    {0xC4, (uint8_t[]){0x10}, 1, 0}, {0xC5, (uint8_t[]){0x37}, 1, 0},
    {0xC6, (uint8_t[]){0xA9}, 1, 0}, {0xC7, (uint8_t[]){0x41}, 1, 0},
    {0xC8, (uint8_t[]){0x01}, 1, 0}, {0xC9, (uint8_t[]){0xA9}, 1, 0},
    {0xCA, (uint8_t[]){0x41}, 1, 0}, {0xCB, (uint8_t[]){0x01}, 1, 0},
    {0xD0, (uint8_t[]){0x91}, 1, 0}, {0xD1, (uint8_t[]){0x68}, 1, 0},
    {0xD2, (uint8_t[]){0x68}, 1, 0}, {0xF5, (uint8_t[]){0x00, 0xA5}, 2, 0},
    {0xDD, (uint8_t[]){0x4F}, 1, 0}, {0xDE, (uint8_t[]){0x4F}, 1, 0},
    {0xF1, (uint8_t[]){0x10}, 1, 0}, {0xF0, (uint8_t[]){0x00}, 1, 0},
    {0xF0, (uint8_t[]){0x02}, 1, 0},
    {0xE0, (uint8_t[]){0xF0, 0x0A, 0x10, 0x09, 0x09, 0x36, 0x35, 0x33, 0x4A, 0x29, 0x15, 0x15, 0x2E, 0x34}, 14, 0},
    {0xE1, (uint8_t[]){0xF0, 0x0A, 0x0F, 0x08, 0x08, 0x05, 0x34, 0x33, 0x4A, 0x39, 0x15, 0x15, 0x2D, 0x33}, 14, 0},
    {0xF0, (uint8_t[]){0x10}, 1, 0}, {0xF3, (uint8_t[]){0x10}, 1, 0},
    {0xE0, (uint8_t[]){0x07}, 1, 0}, {0xE1, (uint8_t[]){0x00}, 1, 0},
    {0xE2, (uint8_t[]){0x00}, 1, 0}, {0xE3, (uint8_t[]){0x00}, 1, 0},
    {0xE4, (uint8_t[]){0xE0}, 1, 0}, {0xE5, (uint8_t[]){0x06}, 1, 0},
    {0xE6, (uint8_t[]){0x21}, 1, 0}, {0xE7, (uint8_t[]){0x01}, 1, 0},
    {0xE8, (uint8_t[]){0x05}, 1, 0}, {0xE9, (uint8_t[]){0x02}, 1, 0},
    {0xEA, (uint8_t[]){0xDA}, 1, 0}, {0xEB, (uint8_t[]){0x00}, 1, 0},
    {0xEC, (uint8_t[]){0x00}, 1, 0}, {0xED, (uint8_t[]){0x0F}, 1, 0},
    {0xEE, (uint8_t[]){0x00}, 1, 0}, {0xEF, (uint8_t[]){0x00}, 1, 0},
    {0xF8, (uint8_t[]){0x00}, 1, 0}, {0xF9, (uint8_t[]){0x00}, 1, 0},
    {0xFA, (uint8_t[]){0x00}, 1, 0}, {0xFB, (uint8_t[]){0x00}, 1, 0},
    {0xFC, (uint8_t[]){0x00}, 1, 0}, {0xFD, (uint8_t[]){0x00}, 1, 0},
    {0xFE, (uint8_t[]){0x00}, 1, 0}, {0xFF, (uint8_t[]){0x00}, 1, 0},
    {0x60, (uint8_t[]){0x40}, 1, 0}, {0x61, (uint8_t[]){0x04}, 1, 0},
    {0x62, (uint8_t[]){0x00}, 1, 0}, {0x63, (uint8_t[]){0x42}, 1, 0},
    {0x64, (uint8_t[]){0xD9}, 1, 0}, {0x65, (uint8_t[]){0x00}, 1, 0},
    {0x66, (uint8_t[]){0x00}, 1, 0}, {0x67, (uint8_t[]){0x00}, 1, 0},
    {0x68, (uint8_t[]){0x00}, 1, 0}, {0x69, (uint8_t[]){0x00}, 1, 0},
    {0x6A, (uint8_t[]){0x00}, 1, 0}, {0x6B, (uint8_t[]){0x00}, 1, 0},
    {0x70, (uint8_t[]){0x40}, 1, 0}, {0x71, (uint8_t[]){0x03}, 1, 0},
    {0x72, (uint8_t[]){0x00}, 1, 0}, {0x73, (uint8_t[]){0x42}, 1, 0},
    {0x74, (uint8_t[]){0xD8}, 1, 0}, {0x75, (uint8_t[]){0x00}, 1, 0},
    {0x76, (uint8_t[]){0x00}, 1, 0}, {0x77, (uint8_t[]){0x00}, 1, 0},
    {0x78, (uint8_t[]){0x00}, 1, 0}, {0x79, (uint8_t[]){0x00}, 1, 0},
    {0x7A, (uint8_t[]){0x00}, 1, 0}, {0x7B, (uint8_t[]){0x00}, 1, 0},
    {0x80, (uint8_t[]){0x48}, 1, 0}, {0x81, (uint8_t[]){0x00}, 1, 0},
    {0x82, (uint8_t[]){0x06}, 1, 0}, {0x83, (uint8_t[]){0x02}, 1, 0},
    {0x84, (uint8_t[]){0xD6}, 1, 0}, {0x85, (uint8_t[]){0x04}, 1, 0},
    {0x86, (uint8_t[]){0x00}, 1, 0}, {0x87, (uint8_t[]){0x00}, 1, 0},
    {0x88, (uint8_t[]){0x48}, 1, 0}, {0x89, (uint8_t[]){0x00}, 1, 0},
    {0x8A, (uint8_t[]){0x08}, 1, 0}, {0x8B, (uint8_t[]){0x02}, 1, 0},
    {0x8C, (uint8_t[]){0xD8}, 1, 0}, {0x8D, (uint8_t[]){0x04}, 1, 0},
    {0x8E, (uint8_t[]){0x00}, 1, 0}, {0x8F, (uint8_t[]){0x00}, 1, 0},
    {0x90, (uint8_t[]){0x48}, 1, 0}, {0x91, (uint8_t[]){0x00}, 1, 0},
    {0x92, (uint8_t[]){0x0A}, 1, 0}, {0x93, (uint8_t[]){0x02}, 1, 0},
    {0x94, (uint8_t[]){0xDA}, 1, 0}, {0x95, (uint8_t[]){0x04}, 1, 0},
    {0x96, (uint8_t[]){0x00}, 1, 0}, {0x97, (uint8_t[]){0x00}, 1, 0},
    {0x98, (uint8_t[]){0x48}, 1, 0}, {0x99, (uint8_t[]){0x00}, 1, 0},
    {0x9A, (uint8_t[]){0x0C}, 1, 0}, {0x9B, (uint8_t[]){0x02}, 1, 0},
    {0x9C, (uint8_t[]){0xDC}, 1, 0}, {0x9D, (uint8_t[]){0x04}, 1, 0},
    {0x9E, (uint8_t[]){0x00}, 1, 0}, {0x9F, (uint8_t[]){0x00}, 1, 0},
    {0xA0, (uint8_t[]){0x48}, 1, 0}, {0xA1, (uint8_t[]){0x00}, 1, 0},
    {0xA2, (uint8_t[]){0x05}, 1, 0}, {0xA3, (uint8_t[]){0x02}, 1, 0},
    {0xA4, (uint8_t[]){0xD5}, 1, 0}, {0xA5, (uint8_t[]){0x04}, 1, 0},
    {0xA6, (uint8_t[]){0x00}, 1, 0}, {0xA7, (uint8_t[]){0x00}, 1, 0},
    {0xA8, (uint8_t[]){0x48}, 1, 0}, {0xA9, (uint8_t[]){0x00}, 1, 0},
    {0xAA, (uint8_t[]){0x07}, 1, 0}, {0xAB, (uint8_t[]){0x02}, 1, 0},
    {0xAC, (uint8_t[]){0xD7}, 1, 0}, {0xAD, (uint8_t[]){0x04}, 1, 0},
    {0xAE, (uint8_t[]){0x00}, 1, 0}, {0xAF, (uint8_t[]){0x00}, 1, 0},
    {0xB0, (uint8_t[]){0x48}, 1, 0}, {0xB1, (uint8_t[]){0x00}, 1, 0},
    {0xB2, (uint8_t[]){0x09}, 1, 0}, {0xB3, (uint8_t[]){0x02}, 1, 0},
    {0xB4, (uint8_t[]){0xD9}, 1, 0}, {0xB5, (uint8_t[]){0x04}, 1, 0},
    {0xB6, (uint8_t[]){0x00}, 1, 0}, {0xB7, (uint8_t[]){0x00}, 1, 0},
    {0xB8, (uint8_t[]){0x48}, 1, 0}, {0xB9, (uint8_t[]){0x00}, 1, 0},
    {0xBA, (uint8_t[]){0x0B}, 1, 0}, {0xBB, (uint8_t[]){0x02}, 1, 0},
    {0xBC, (uint8_t[]){0xDB}, 1, 0}, {0xBD, (uint8_t[]){0x04}, 1, 0},
    {0xBE, (uint8_t[]){0x00}, 1, 0}, {0xBF, (uint8_t[]){0x00}, 1, 0},
    {0xC0, (uint8_t[]){0x10}, 1, 0}, {0xC1, (uint8_t[]){0x47}, 1, 0},
    {0xC2, (uint8_t[]){0x56}, 1, 0}, {0xC3, (uint8_t[]){0x65}, 1, 0},
    {0xC4, (uint8_t[]){0x74}, 1, 0}, {0xC5, (uint8_t[]){0x88}, 1, 0},
    {0xC6, (uint8_t[]){0x99}, 1, 0}, {0xC7, (uint8_t[]){0x01}, 1, 0},
    {0xC8, (uint8_t[]){0xBB}, 1, 0}, {0xC9, (uint8_t[]){0xAA}, 1, 0},
    {0xD0, (uint8_t[]){0x10}, 1, 0}, {0xD1, (uint8_t[]){0x47}, 1, 0},
    {0xD2, (uint8_t[]){0x56}, 1, 0}, {0xD3, (uint8_t[]){0x65}, 1, 0},
    {0xD4, (uint8_t[]){0x74}, 1, 0}, {0xD5, (uint8_t[]){0x88}, 1, 0},
    {0xD6, (uint8_t[]){0x99}, 1, 0}, {0xD7, (uint8_t[]){0x01}, 1, 0},
    {0xD8, (uint8_t[]){0xBB}, 1, 0}, {0xD9, (uint8_t[]){0xAA}, 1, 0},
    {0xF3, (uint8_t[]){0x01}, 1, 0}, {0xF0, (uint8_t[]){0x00}, 1, 0},
    {0x21, (uint8_t[]){0x00}, 1, 0}, {0x11, (uint8_t[]){0x00}, 1, 120},
    {0x29, (uint8_t[]){0x00}, 1, 0},
};

static esp_lcd_panel_handle_t s_panel = nullptr;
static lv_disp_draw_buf_t s_drawBuf;
static lv_disp_drv_t s_dispDrv;
static lv_disp_t* s_lvDisp = nullptr;
static lv_color_t* s_buf1 = nullptr;
static lv_color_t* s_buf2 = nullptr;

static uint8_t s_brightness = 80;
static bool s_dimmed = false;
static uint8_t s_rotation = 0;

static bool IRAM_ATTR onColorTransDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* userCtx) {
    auto* drv = static_cast<lv_disp_drv_t*>(userCtx);
    lv_disp_flush_ready(drv);
    return false;
}

static void lvglFlushCb(lv_disp_drv_t* dispDrv, const lv_area_t* area, lv_color_t* colorP) {
    if (!s_panel) {
        lv_disp_flush_ready(dispDrv);
        return;
    }
    int x1 = area->x1;
    int y1 = area->y1;
    int x2 = area->x2 + 1;
    int y2 = area->y2 + 1;
    if (x2 > LCD_WIDTH) x2 = LCD_WIDTH;
    if (y2 > LCD_HEIGHT) y2 = LCD_HEIGHT;
    // LV_COLOR_16_SWAP == 1 already produces big-endian RGB565 matching ST77916.
    esp_lcd_panel_draw_bitmap(s_panel, x1, y1, x2, y2, colorP);
}

static void applyBacklightPwm(uint8_t percent) {
    uint32_t duty = (percent >= 100) ? 1023 : static_cast<uint32_t>(percent) * 10;
    ledcWrite(PIN_LCD_BL, duty);
}

void displaySetBrightness(uint8_t percent) {
    if (percent < 5) percent = 5;
    if (percent > 100) percent = 100;
    s_brightness = percent;
    if (!s_dimmed) {
        applyBacklightPwm(s_brightness);
    }
}

uint8_t displayGetBrightness() {
    return s_brightness;
}

void displaySetDimmed(bool dimmed) {
    s_dimmed = dimmed;
    applyBacklightPwm(s_dimmed ? 0 : s_brightness);
}

bool displayIsDimmed() {
    return s_dimmed;
}

void displaySetRotation(uint8_t rot0to3) {
    s_rotation = rot0to3 & 0x03;
    if (!s_panel) return;
    switch (s_rotation) {
        case 0:
            esp_lcd_panel_swap_xy(s_panel, false);
            esp_lcd_panel_mirror(s_panel, false, false);
            break;
        case 1:
            esp_lcd_panel_swap_xy(s_panel, true);
            esp_lcd_panel_mirror(s_panel, true, false);
            break;
        case 2:
            esp_lcd_panel_swap_xy(s_panel, false);
            esp_lcd_panel_mirror(s_panel, true, true);
            break;
        case 3:
            esp_lcd_panel_swap_xy(s_panel, true);
            esp_lcd_panel_mirror(s_panel, false, true);
            break;
    }
    if (s_lvDisp) {
        lv_obj_invalidate(lv_scr_act());
    }
}

uint8_t displayGetRotation() {
    return s_rotation;
}

bool displayInit() {
    // 1. Backlight off during reset/init to prevent white flash
    ledcAttach(PIN_LCD_BL, BL_PWM_FREQ_HZ, BL_PWM_RES_BITS);
    ledcWrite(PIN_LCD_BL, 0);

    // 2. Hardware reset via TCA9554 EXIO2
    exioSetPin(EXIO_LCD_RST, false);
    delay(15);
    exioSetPin(EXIO_LCD_RST, true);
    delay(60);

    pinMode(PIN_LCD_TE, INPUT);

    // 3. Configure QSPI bus
    spi_bus_config_t busCfg{};
    busCfg.data0_io_num = PIN_LCD_DATA0;
    busCfg.data1_io_num = PIN_LCD_DATA1;
    busCfg.sclk_io_num = PIN_LCD_SCK;
    busCfg.data2_io_num = PIN_LCD_DATA2;
    busCfg.data3_io_num = PIN_LCD_DATA3;
    busCfg.data4_io_num = -1;
    busCfg.data5_io_num = -1;
    busCfg.data6_io_num = -1;
    busCfg.data7_io_num = -1;
    busCfg.max_transfer_sz = LCD_WIDTH * LVGL_BUF_LINES * sizeof(uint16_t) + 64;
    busCfg.flags = SPICOMMON_BUSFLAG_MASTER;

    if (spi_bus_initialize(SPI2_HOST, &busCfg, SPI_DMA_CH_AUTO) != ESP_OK) {
        Serial.println("[LCD] spi_bus_initialize failed");
        return false;
    }

    // 4. Probe panel glass revision (register 0x04 at 5 MHz)
    esp_lcd_panel_io_spi_config_t ioCfg{};
    ioCfg.cs_gpio_num = PIN_LCD_CS;
    ioCfg.dc_gpio_num = -1;
    ioCfg.spi_mode = 0;
    ioCfg.pclk_hz = 5 * 1000 * 1000;
    ioCfg.trans_queue_depth = 10;
    ioCfg.lcd_cmd_bits = 32;
    ioCfg.lcd_param_bits = 8;
    ioCfg.flags.quad_mode = 1;

    esp_lcd_panel_io_handle_t probeIo = nullptr;
    uint8_t idReg[4] = {0};
    if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &ioCfg, &probeIo) == ESP_OK) {
        int readCmd = (int)((LCD_OPCODE_READ << 24) | (0x04 << 8));
        if (esp_lcd_panel_io_rx_param(probeIo, readCmd, idReg, sizeof(idReg)) == ESP_OK) {
            Serial.printf("[LCD] ST77916 ID 0x04: %02X %02X %02X %02X\n", idReg[0], idReg[1], idReg[2], idReg[3]);
        }
        esp_lcd_panel_io_del(probeIo);
    }

    // 5. Re-open QSPI at high speed (40 MHz stable across all board revisions)
    ioCfg.pclk_hz = 40 * 1000 * 1000;
    ioCfg.on_color_trans_done = onColorTransDone;
    ioCfg.user_ctx = &s_dispDrv;

    esp_lcd_panel_io_handle_t ioHandle = nullptr;
    if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &ioCfg, &ioHandle) != ESP_OK) {
        Serial.println("[LCD] esp_lcd_new_panel_io_spi failed");
        return false;
    }

    st77916_vendor_config_t vendorCfg{};
    vendorCfg.flags.use_qspi_interface = 1;
    if (idReg[0] == 0x00 && idReg[1] == 0x02 && idReg[2] == 0x7F && idReg[3] == 0x7F) {
        Serial.println("[LCD] Using Waveshare ST77916 init table Case 2 (new glass)");
        vendorCfg.init_cmds = s_vendorInitNew;
        vendorCfg.init_cmds_size = sizeof(s_vendorInitNew) / sizeof(s_vendorInitNew[0]);
    } else {
        Serial.println("[LCD] Using Waveshare ST77916 init table Case 1 (default glass)");
    }

    esp_lcd_panel_dev_config_t panelCfg{};
    panelCfg.reset_gpio_num = -1;  // Handled via TCA9554 EXIO2
    panelCfg.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panelCfg.bits_per_pixel = 16;
    panelCfg.vendor_config = &vendorCfg;

    if (esp_lcd_new_panel_st77916(ioHandle, &panelCfg, &s_panel) != ESP_OK) {
        Serial.println("[LCD] esp_lcd_new_panel_st77916 failed");
        return false;
    }

    esp_lcd_panel_reset(s_panel);
    esp_lcd_panel_init(s_panel);
    esp_lcd_panel_disp_on_off(s_panel, true);

    // 6. Initialize LVGL with DMA-capable double buffers
    lv_init();
    const size_t bufPixels = LCD_WIDTH * LVGL_BUF_LINES;
    s_buf1 = static_cast<lv_color_t*>(heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    s_buf2 = static_cast<lv_color_t*>(heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (!s_buf1) {
        s_buf1 = static_cast<lv_color_t*>(heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM));
    }
    if (!s_buf2) {
        s_buf2 = static_cast<lv_color_t*>(heap_caps_malloc(bufPixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM));
    }

    lv_disp_draw_buf_init(&s_drawBuf, s_buf1, s_buf2, bufPixels);
    lv_disp_drv_init(&s_dispDrv);
    s_dispDrv.hor_res = LCD_WIDTH;
    s_dispDrv.ver_res = LCD_HEIGHT;
    s_dispDrv.flush_cb = lvglFlushCb;
    s_dispDrv.draw_buf = &s_drawBuf;
    s_lvDisp = lv_disp_drv_register(&s_dispDrv);

    displaySetBrightness(s_brightness);
    return true;
}

void displayLvglTick() {
    lv_timer_handler();
}

}  // namespace bsp
