/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "cmd_lcd.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "display_arbiter.h"
#include "esp_board_manager_includes.h"
#include "esp_check.h"
#include "esp_console.h"
#include "esp_heap_caps.h"
#include "esp_io_expander.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "periph_ledc.h"
#include "periph_spi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lcd_direct.h"

/* Lichuang official parrot image (RGB565 320x240, 153600 bytes).
 * Included for hardware comparison test only. */
#include "D:/code/espclaw/lichuang-dev/06-lcd/main/yingwu.h"

/* Minimal 8x16 ASCII font (characters 32-127, 96 chars, 16 bytes each).
 * Each byte is a row, MSB=leftmost pixel. Public domain. */
static const uint8_t s_font8x16[96][16] = {
    /* space */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* ! */ {0x00,0x00,0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x18,0x00,0x00,0x00,0x00,0x00,0x00},
    /* " */ {0x00,0x66,0x66,0x66,0x24,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* # */ {0x00,0x00,0x00,0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0x00,0x00,0x00,0x00,0x00,0x00},
    /* $ */ {0x18,0x3C,0x60,0x60,0x3C,0x06,0x06,0x3C,0x18,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* % */ {0x00,0x00,0x00,0x00,0x66,0x66,0x0C,0x18,0x30,0x60,0x66,0x66,0x00,0x00,0x00,0x00},
    /* & */ {0x00,0x00,0x38,0x6C,0x6C,0x38,0x76,0xDC,0xCC,0xCC,0x76,0x00,0x00,0x00,0x00,0x00},
    /* ' */ {0x00,0x30,0x30,0x30,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* ( */ {0x00,0x00,0x0C,0x18,0x30,0x30,0x30,0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00,0x00},
    /* ) */ {0x00,0x00,0x30,0x18,0x0C,0x0C,0x0C,0x0C,0x18,0x30,0x00,0x00,0x00,0x00,0x00,0x00},
    /* * */ {0x00,0x00,0x00,0x00,0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00,0x00,0x00,0x00,0x00},
    /* + */ {0x00,0x00,0x00,0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* , */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00},
    /* - */ {0x00,0x00,0x00,0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* . */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x00,0x00},
    /* / */ {0x00,0x00,0x00,0x06,0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x06,0x00,0x00,0x00,0x00},
    /* 0 */ {0x00,0x00,0x3C,0x66,0xC3,0xC3,0xDB,0xDB,0xC3,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* 1 */ {0x00,0x00,0x0C,0x1C,0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00,0x00,0x00,0x00},
    /* 2 */ {0x00,0x00,0x3C,0x66,0xC3,0x03,0x06,0x0C,0x18,0x30,0x60,0xFF,0x00,0x00,0x00,0x00},
    /* 3 */ {0x00,0x00,0x3C,0x66,0xC3,0x03,0x1C,0x03,0x03,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* 4 */ {0x00,0x00,0x06,0x0E,0x1E,0x36,0x66,0xC6,0xFF,0x06,0x06,0x06,0x00,0x00,0x00,0x00},
    /* 5 */ {0x00,0x00,0xFF,0xC0,0xC0,0xFC,0x06,0x03,0x03,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* 6 */ {0x00,0x00,0x3C,0x66,0xC0,0xC0,0xFC,0xC3,0xC3,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* 7 */ {0x00,0x00,0xFF,0x03,0x06,0x0C,0x18,0x30,0x30,0x30,0x30,0x30,0x00,0x00,0x00,0x00},
    /* 8 */ {0x00,0x00,0x3C,0x66,0xC3,0xC3,0x3C,0xC3,0xC3,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* 9 */ {0x00,0x00,0x3C,0x66,0xC3,0xC3,0xC3,0x3F,0x03,0x03,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* : */ {0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x00,0x00},
    /* ; */ {0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00,0x00,0x18,0x18,0x30,0x00,0x00,0x00,0x00},
    /* < */ {0x00,0x00,0x00,0x06,0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x06,0x00,0x00,0x00,0x00},
    /* = */ {0x00,0x00,0x00,0x00,0x00,0x7E,0x00,0x00,0x7E,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* > */ {0x00,0x00,0x00,0x60,0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x60,0x00,0x00,0x00,0x00},
    /* ? */ {0x00,0x00,0x3C,0x66,0xC3,0x03,0x06,0x0C,0x0C,0x00,0x0C,0x0C,0x00,0x00,0x00,0x00},
    /* @ */ {0x00,0x00,0x3C,0x66,0xC3,0xDB,0xDB,0xDB,0xDB,0xC0,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* A */ {0x00,0x00,0x18,0x3C,0x66,0x66,0xC3,0xFF,0xC3,0xC3,0xC3,0xC3,0x00,0x00,0x00,0x00},
    /* B */ {0x00,0x00,0xFC,0x66,0x66,0x66,0x7C,0x66,0x66,0x66,0x66,0xFC,0x00,0x00,0x00,0x00},
    /* C */ {0x00,0x00,0x3C,0x66,0xC3,0xC0,0xC0,0xC0,0xC0,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* D */ {0x00,0x00,0xF8,0x6C,0x66,0x66,0x66,0x66,0x66,0x66,0x6C,0xF8,0x00,0x00,0x00,0x00},
    /* E */ {0x00,0x00,0xFF,0x66,0x62,0x68,0x78,0x68,0x60,0x62,0x66,0xFF,0x00,0x00,0x00,0x00},
    /* F */ {0x00,0x00,0xFF,0x66,0x62,0x68,0x78,0x68,0x60,0x60,0x60,0xF0,0x00,0x00,0x00,0x00},
    /* G */ {0x00,0x00,0x3C,0x66,0xC3,0xC0,0xC0,0xDF,0xC3,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* H */ {0x00,0x00,0xC3,0xC3,0xC3,0xC3,0xFF,0xC3,0xC3,0xC3,0xC3,0xC3,0x00,0x00,0x00,0x00},
    /* I */ {0x00,0x00,0x3C,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3C,0x00,0x00,0x00,0x00},
    /* J */ {0x00,0x00,0x0F,0x06,0x06,0x06,0x06,0x06,0x06,0x66,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* K */ {0x00,0x00,0xC3,0xC6,0xCC,0xD8,0xF0,0xD8,0xCC,0xC6,0xC3,0xC3,0x00,0x00,0x00,0x00},
    /* L */ {0x00,0x00,0xF0,0x60,0x60,0x60,0x60,0x60,0x60,0x62,0x66,0xFF,0x00,0x00,0x00,0x00},
    /* M */ {0x00,0x00,0xC3,0xE7,0xFF,0xFF,0xDB,0xC3,0xC3,0xC3,0xC3,0xC3,0x00,0x00,0x00,0x00},
    /* N */ {0x00,0x00,0xC3,0xC3,0xE3,0xF3,0xFB,0xDB,0xCF,0xC7,0xC3,0xC3,0x00,0x00,0x00,0x00},
    /* O */ {0x00,0x00,0x3C,0x66,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* P */ {0x00,0x00,0xFC,0x66,0x66,0x66,0x7C,0x60,0x60,0x60,0x60,0xF0,0x00,0x00,0x00,0x00},
    /* Q */ {0x00,0x00,0x3C,0x66,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0x66,0x3C,0x06,0x06,0x00,0x00},
    /* R */ {0x00,0x00,0xFC,0x66,0x66,0x66,0x7C,0x6C,0x66,0x66,0x66,0xE6,0x00,0x00,0x00,0x00},
    /* S */ {0x00,0x00,0x3C,0x66,0xC3,0x60,0x30,0x18,0x0C,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* T */ {0x00,0x00,0xFF,0xDB,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3C,0x00,0x00,0x00,0x00},
    /* U */ {0x00,0x00,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* V */ {0x00,0x00,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0x66,0x3C,0x18,0x00,0x00,0x00,0x00},
    /* W */ {0x00,0x00,0xC3,0xC3,0xC3,0xC3,0xDB,0xDB,0xFF,0xFF,0xE7,0xC3,0x00,0x00,0x00,0x00},
    /* X */ {0x00,0x00,0xC3,0xC3,0x66,0x66,0x3C,0x3C,0x66,0x66,0xC3,0xC3,0x00,0x00,0x00,0x00},
    /* Y */ {0x00,0x00,0xC3,0xC3,0x66,0x66,0x3C,0x18,0x18,0x18,0x18,0x3C,0x00,0x00,0x00,0x00},
    /* Z */ {0x00,0x00,0xFF,0xC3,0x86,0x0C,0x18,0x30,0x60,0xC2,0xC3,0xFF,0x00,0x00,0x00,0x00},
    /* [ */ {0x00,0x00,0x3C,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x3C,0x00,0x00,0x00,0x00},
    /* \ */ {0x00,0x00,0x00,0x60,0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x60,0x00,0x00,0x00,0x00},
    /* ] */ {0x00,0x00,0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00,0x00,0x00,0x00},
    /* ^ */ {0x00,0x00,0x00,0x00,0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* _ */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0x00,0x00,0x00},
    /* ` */ {0x00,0x30,0x30,0x18,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    /* a */ {0x00,0x00,0x00,0x00,0x00,0x3C,0x06,0x3E,0x66,0x66,0x66,0x3B,0x00,0x00,0x00,0x00},
    /* b */ {0x00,0x00,0xF0,0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x66,0xFC,0x00,0x00,0x00,0x00},
    /* c */ {0x00,0x00,0x00,0x00,0x00,0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* d */ {0x00,0x00,0x0F,0x06,0x06,0x3E,0x66,0x66,0x66,0x66,0x66,0x3B,0x00,0x00,0x00,0x00},
    /* e */ {0x00,0x00,0x00,0x00,0x00,0x3C,0x66,0x66,0x7E,0x60,0x60,0x3C,0x00,0x00,0x00,0x00},
    /* f */ {0x00,0x00,0x1C,0x36,0x30,0x30,0x78,0x30,0x30,0x30,0x30,0x78,0x00,0x00,0x00,0x00},
    /* g */ {0x00,0x00,0x00,0x00,0x00,0x3B,0x66,0x66,0x66,0x3E,0x06,0x3C,0x60,0x60,0x3C,0x00},
    /* h */ {0x00,0x00,0xF0,0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x66,0xE6,0x00,0x00,0x00,0x00},
    /* i */ {0x00,0x00,0x18,0x18,0x00,0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00,0x00,0x00,0x00},
    /* j */ {0x00,0x00,0x0C,0x0C,0x00,0x1C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x38,0x00,0x00},
    /* k */ {0x00,0x00,0xF0,0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x66,0xE6,0x00,0x00,0x00,0x00},
    /* l */ {0x00,0x00,0x38,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3C,0x00,0x00,0x00,0x00},
    /* m */ {0x00,0x00,0x00,0x00,0x00,0xEC,0xFE,0xD6,0xD6,0xD6,0xC6,0xC6,0x00,0x00,0x00,0x00},
    /* n */ {0x00,0x00,0x00,0x00,0x00,0xFC,0x66,0x66,0x66,0x66,0x66,0x66,0x00,0x00,0x00,0x00},
    /* o */ {0x00,0x00,0x00,0x00,0x00,0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* p */ {0x00,0x00,0x00,0x00,0x00,0xFC,0x66,0x66,0x66,0x7C,0x60,0x60,0x60,0xF0,0x00,0x00},
    /* q */ {0x00,0x00,0x00,0x00,0x00,0x3B,0x66,0x66,0x66,0x3E,0x06,0x06,0x06,0x0F,0x00,0x00},
    /* r */ {0x00,0x00,0x00,0x00,0x00,0xEC,0x76,0x60,0x60,0x60,0x60,0xF0,0x00,0x00,0x00,0x00},
    /* s */ {0x00,0x00,0x00,0x00,0x00,0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00,0x00,0x00,0x00},
    /* t */ {0x00,0x00,0x30,0x30,0x30,0x78,0x30,0x30,0x30,0x30,0x36,0x1C,0x00,0x00,0x00,0x00},
    /* u */ {0x00,0x00,0x00,0x00,0x00,0x66,0x66,0x66,0x66,0x66,0x66,0x3B,0x00,0x00,0x00,0x00},
    /* v */ {0x00,0x00,0x00,0x00,0x00,0xC3,0xC3,0xC3,0xC3,0x66,0x3C,0x18,0x00,0x00,0x00,0x00},
    /* w */ {0x00,0x00,0x00,0x00,0x00,0xC3,0xC3,0xDB,0xDB,0xFF,0x66,0x66,0x00,0x00,0x00,0x00},
    /* x */ {0x00,0x00,0x00,0x00,0x00,0xC3,0x66,0x3C,0x3C,0x3C,0x66,0xC3,0x00,0x00,0x00,0x00},
    /* y */ {0x00,0x00,0x00,0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x06,0x3C,0x60,0x60,0x3C,0x00},
    /* z */ {0x00,0x00,0x00,0x00,0x00,0xFF,0x86,0x0C,0x18,0x30,0x62,0xFF,0x00,0x00,0x00,0x00},
    /* { */ {0x00,0x00,0x0E,0x18,0x18,0x18,0x70,0x18,0x18,0x18,0x18,0x0E,0x00,0x00,0x00,0x00},
    /* | */ {0x00,0x00,0x18,0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x18,0x18,0x00,0x00,0x00,0x00},
    /* } */ {0x00,0x00,0x70,0x18,0x18,0x18,0x0E,0x18,0x18,0x18,0x18,0x70,0x00,0x00,0x00,0x00},
    /* ~ */ {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x66,0xFF,0x66,0x00,0x00,0x00,0x00},
};

#define FONT_WIDTH  8
#define FONT_HEIGHT 16

static const char *TAG = "cmd_lcd";

/* ---- Display handles (loaded on first use) ---- */
static esp_lcd_panel_handle_t s_panel = NULL;
static esp_lcd_panel_io_handle_t s_io = NULL;
static int s_width = 0;
static int s_height = 0;
static bool s_swap = false;          /* swap RGB565 bytes for SPI/I80 panels */
static uint16_t *s_fb = NULL;        /* framebuffer in PSRAM (drawing target) */
static uint16_t *s_dma_buf = NULL;   /* internal DMA-capable strip buffer */
#define DMA_STRIP_HEIGHT 16
static bool s_owner_acquired = false;

/* ---- Color helpers ---- */

static uint16_t parse_color(const char *str)
{
    if (strcasecmp(str, "red") == 0)     return 0xF800;
    if (strcasecmp(str, "green") == 0)   return 0x07E0;
    if (strcasecmp(str, "blue") == 0)    return 0x001F;
    if (strcasecmp(str, "white") == 0)   return 0xFFFF;
    if (strcasecmp(str, "black") == 0)   return 0x0000;
    if (strcasecmp(str, "yellow") == 0)  return 0xFFE0;
    if (strcasecmp(str, "cyan") == 0)    return 0x07FF;
    if (strcasecmp(str, "magenta") == 0) return 0xF81F;
    if (strcasecmp(str, "orange") == 0)  return 0xFD20;
    if (strcasecmp(str, "gray") == 0)    return 0x8410;
    return (uint16_t)strtol(str, NULL, 0);
}

static inline uint16_t to_lcd_color(uint16_t rgb565)
{
    return s_swap ? (uint16_t)((rgb565 >> 8) | (rgb565 << 8)) : rgb565;
}

/* ---- Backlight control ---- */

static periph_ledc_handle_t s_bl_handle = {0};
static bool s_bl_loaded = false;

static esp_err_t load_backlight_handle(void)
{
    if (s_bl_loaded) {
        return ESP_OK;
    }
    void *hdl = NULL;
    esp_err_t err = esp_board_manager_get_device_handle(ESP_BOARD_DEVICE_NAME_LCD_BRIGHTNESS, &hdl);
    if (err != ESP_OK || !hdl) {
        ESP_LOGW(TAG, "lcd_brightness device not found: %s", esp_err_to_name(err));
        return ESP_ERR_NOT_FOUND;
    }
    s_bl_handle = *((periph_ledc_handle_t *)hdl);
    s_bl_loaded = true;
    return ESP_OK;
}

static esp_err_t set_backlight_percent(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    esp_err_t err = load_backlight_handle();
    if (err != ESP_OK) {
        return err;
    }
    /* 10-bit duty resolution per board config (LEDC_TIMER_10_BIT) */
    uint32_t duty = (uint32_t)percent * 1023 / 100;
    err = ledc_set_duty(s_bl_handle.speed_mode, s_bl_handle.channel, duty);
    if (err != ESP_OK) {
        return err;
    }
    err = ledc_update_duty(s_bl_handle.speed_mode, s_bl_handle.channel);
    return err;
}

/* ---- Lazy initialization ---- */

static esp_err_t ensure_lcd_ready(void)
{
    if (s_panel && s_fb) {
        return ESP_OK;
    }

    void *hdl = NULL;
    void *cfg = NULL;
    esp_err_t err;

    err = esp_board_manager_get_device_handle(ESP_BOARD_DEVICE_NAME_DISPLAY_LCD, &hdl);
    ESP_RETURN_ON_ERROR(err, TAG, "get display_lcd handle failed");
    err = esp_board_manager_get_device_config(ESP_BOARD_DEVICE_NAME_DISPLAY_LCD, &cfg);
    ESP_RETURN_ON_ERROR(err, TAG, "get display_lcd config failed");

    dev_display_lcd_handles_t *handles = (dev_display_lcd_handles_t *)hdl;
    dev_display_lcd_config_t *lcd_cfg = (dev_display_lcd_config_t *)cfg;

    ESP_RETURN_ON_FALSE(handles && handles->panel_handle, ESP_ERR_INVALID_STATE,
                        TAG, "panel handle is NULL");

    s_panel = handles->panel_handle;
    s_io    = handles->io_handle;
    s_width = lcd_cfg->lcd_width;
    s_height = lcd_cfg->lcd_height;

    const char *sub = lcd_cfg->sub_type;
    /* RGB/DSI/MIPI_DSI panels don't need byte swap.
     * SPI/I80 panels need byte swap only when data_endian is LITTLE
     * (BIG endian matches the SPI wire order, no swap needed).
     * This matches the Lichuang reference code behavior. */
    if (sub && (strcmp(sub, "rgb") == 0 ||
                strcmp(sub, "dsi") == 0 ||
                strcmp(sub, "mipi_dsi") == 0)) {
        s_swap = false;
    } else {
        s_swap = (lcd_cfg->data_endian == LCD_RGB_DATA_ENDIAN_LITTLE);
    }

    size_t fb_size = (size_t)s_width * s_height * sizeof(uint16_t);
    s_fb = heap_caps_malloc(fb_size, MALLOC_CAP_SPIRAM);
    ESP_RETURN_ON_FALSE(s_fb, ESP_ERR_NO_MEM, TAG, "failed to allocate framebuffer (%u bytes)", (unsigned)fb_size);
    memset(s_fb, 0, fb_size);

    /* Small DMA-capable strip buffer, used only as fallback for single-row
     * region flushes where direct PSRAM pointer offset would be awkward. */
    size_t dma_size = (size_t)s_width * DMA_STRIP_HEIGHT * sizeof(uint16_t);
    s_dma_buf = heap_caps_malloc(dma_size, MALLOC_CAP_DMA);
    ESP_RETURN_ON_FALSE(s_dma_buf, ESP_ERR_NO_MEM, TAG, "failed to allocate DMA strip buffer (%u bytes)", (unsigned)dma_size);

    ESP_LOGI(TAG, "LCD ready: %dx%d swap=%d fb=%p dma=%p", s_width, s_height, s_swap, s_fb, s_dma_buf);
    return ESP_OK;
}

static esp_err_t acquire_display(void)
{
    if (s_owner_acquired) {
        return ESP_OK;
    }
    esp_err_t err = display_arbiter_acquire(DISPLAY_ARBITER_OWNER_LUA);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "display_arbiter_acquire failed: %s", esp_err_to_name(err));
        return err;
    }
    s_owner_acquired = true;
    return ESP_OK;
}

/* Flush framebuffer to panel. Copy each strip from PSRAM into the internal
 * DMA-capable buffer and wait for the non-blocking SPI transfer to finish
 * before reusing the buffer. This avoids cache-coherency issues with PSRAM
 * and prevents buffer reuse while DMA is still reading it. */
static esp_err_t flush_full(void)
{
    if (!s_panel || !s_fb || !s_dma_buf) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t ret = ESP_OK;
    for (int y = 0; y < s_height; y += DMA_STRIP_HEIGHT) {
        int h = (y + DMA_STRIP_HEIGHT > s_height) ? (s_height - y) : DMA_STRIP_HEIGHT;
        size_t strip_bytes = (size_t)s_width * h * sizeof(uint16_t);
        memcpy(s_dma_buf, &s_fb[y * s_width], strip_bytes);
        esp_err_t err = esp_lcd_panel_draw_bitmap(s_panel, 0, y, s_width, y + h, s_dma_buf);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "draw_bitmap(full y=%d) failed: %s", y, esp_err_to_name(err));
            if (ret == ESP_OK) ret = err;
        }
        /* Wait for the non-blocking SPI transfer to complete */
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return ret;
}

static esp_err_t flush_region(int x1, int y1, int x2, int y2)
{
    if (!s_panel || !s_fb || !s_dma_buf) {
        return ESP_ERR_INVALID_STATE;
    }
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > s_width) x2 = s_width;
    if (y2 > s_height) y2 = s_height;
    if (x2 <= x1 || y2 <= y1) {
        return ESP_OK;
    }
    esp_err_t ret = ESP_OK;
    int region_w = x2 - x1;
    size_t row_bytes = (size_t)region_w * sizeof(uint16_t);
    for (int y = y1; y < y2; y++) {
        memcpy(s_dma_buf, &s_fb[y * s_width + x1], row_bytes);
        esp_err_t err = esp_lcd_panel_draw_bitmap(s_panel, x1, y, x2, y + 1, s_dma_buf);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "draw_bitmap(region y=%d) failed: %s", y, esp_err_to_name(err));
            if (ret == ESP_OK) ret = err;
        }
        /* Wait for the non-blocking SPI transfer to complete */
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return ret;
}

/* ---- Drawing primitives ---- */

static void draw_pixel_raw(int x, int y, uint16_t lcd_color)
{
    if (x < 0 || x >= s_width || y < 0 || y >= s_height) {
        return;
    }
    s_fb[y * s_width + x] = lcd_color;
}

static void draw_pixel(int x, int y, uint16_t rgb565)
{
    draw_pixel_raw(x, y, to_lcd_color(rgb565));
}

/* Bresenham line */
static void draw_line(int x1, int y1, int x2, int y2, uint16_t rgb565)
{
    uint16_t c = to_lcd_color(rgb565);
    int dx = abs(x2 - x1);
    int dy = abs(y2 - y1);
    int sx = x1 < x2 ? 1 : -1;
    int sy = y1 < y2 ? 1 : -1;
    int err = (dx > dy ? dx : -dy) / 2;
    int e2;

    for (;;) {
        draw_pixel_raw(x1, y1, c);
        if (x1 == x2 && y1 == y2) break;
        e2 = err;
        if (e2 > -dx) { err -= dy; x1 += sx; }
        if (e2 <  dy) { err += dx; y1 += sy; }
    }
}

static void draw_rect(int x1, int y1, int x2, int y2, uint16_t rgb565)
{
    draw_line(x1, y1, x2, y1, rgb565);
    draw_line(x2, y1, x2, y2, rgb565);
    draw_line(x2, y2, x1, y2, rgb565);
    draw_line(x1, y2, x1, y1, rgb565);
}

static void draw_text(int x, int y, uint16_t rgb565, const char *text)
{
    uint16_t c = to_lcd_color(rgb565);
    int cx = x;
    for (const char *p = text; *p; p++) {
        uint8_t ch = (uint8_t)*p;
        if (ch < 32 || ch > 127) {
            ch = '?';
        }
        const uint8_t *glyph = s_font8x16[ch - 32];
        for (int row = 0; row < FONT_HEIGHT; row++) {
            uint8_t bits = glyph[row];
            for (int col = 0; col < FONT_WIDTH; col++) {
                if (bits & (0x80 >> col)) {
                    draw_pixel_raw(cx + col, y + row, c);
                }
            }
        }
        cx += FONT_WIDTH;
    }
}

/* ---- CLI command handler ---- */

static int cmd_lcd(int argc, char **argv)
{
    if (argc < 2) {
        printf("Usage:\n");
        printf("  lcd fill <color>            Fill screen\n");
        printf("  lcd pixel <x> <y> <color>   Draw pixel\n");
        printf("  lcd line <x1> <y1> <x2> <y2> <color>  Draw line\n");
        printf("  lcd rect <x1> <y1> <x2> <y2> <color>  Draw rectangle\n");
        printf("  lcd text <x> <y> <color> <text...>    Draw text (8x16 font)\n");
        printf("  lcd on / lcd off            Display on/off\n");
        printf("  lcd bl <0-100>              Set backlight brightness\n");
        printf("  lcd rst                     Software-reset panel\n");
        printf("  lcd info                     Show LCD info\n");
        printf("  lcd diag                     Hardware diagnostic (PCA9557/LEDC/ST7789)\n");
        printf("  lcd raw <cmd> [p1 p2 ...]   Send raw SPI command (hex)\n");
        printf("  lcd gpiotest                 Toggle GPIO42 directly to test backlight hardware\n");
        printf("  lcd direct                   Init LCD via independent driver (mirrors 06-lcd) and draw parrot\n");
        printf("  lcd direct_fill [color]      Fill screen via direct driver (run 'lcd direct' first)\n");
        printf("  lcd release                 Release display to emote\n");
        printf("Colors: red green blue white black yellow cyan magenta orange gray\n");
        printf("        or 0xXXXX (RGB565 hex)\n");
        return 0;
    }

    const char *sub = argv[1];

    if (strcmp(sub, "release") == 0) {
        if (s_owner_acquired) {
            display_arbiter_release(DISPLAY_ARBITER_OWNER_LUA);
            s_owner_acquired = false;
            printf("Display released back to emote\n");
        } else {
            printf("Display not acquired\n");
        }
        return 0;
    }

    if (strcmp(sub, "info") == 0) {
        esp_err_t err = ensure_lcd_ready();
        if (err != ESP_OK) {
            printf("LCD not available: %s\n", esp_err_to_name(err));
            return 1;
        }
        bool bl_ok = (load_backlight_handle() == ESP_OK);
        printf("LCD: %dx%d  swap=%d  panel=%p  io=%p  fb=%p  dma=%p  owner=%s  bl=%s\n",
               s_width, s_height, s_swap, s_panel, s_io, s_fb, s_dma_buf,
               s_owner_acquired ? "lua" : "other",
               bl_ok ? "yes" : "no");
        return 0;
    }

    if (strcmp(sub, "diag") == 0) {
        printf("=== LCD Diagnostic ===\n");
        /* Try to load LCD handles (optional, for ST7789 SPI read) */
        bool lcd_ok = (ensure_lcd_ready() == ESP_OK);
        /* PCA9557 state */
        void *exp_hdl = NULL;
        esp_err_t e1 = esp_board_manager_get_device_handle(ESP_BOARD_DEVICE_NAME_GPIO_EXPANDER, &exp_hdl);
        if (e1 == ESP_OK && exp_hdl) {
            esp_io_expander_handle_t exp = *((esp_io_expander_handle_t *)exp_hdl);
            printf("[PCA9557]\n");
            esp_io_expander_print_state(exp);
        } else {
            printf("[PCA9557] not available: %s\n", esp_err_to_name(e1));
        }
        /* LEDC backlight state */
        printf("[LEDC Backlight]\n");
        esp_err_t e2 = load_backlight_handle();
        if (e2 == ESP_OK) {
            uint32_t cur_duty = ledc_get_duty(s_bl_handle.speed_mode, s_bl_handle.channel);
            void *bl_cfg = NULL;
            int bl_gpio = -1;
            if (esp_board_manager_get_device_config(ESP_BOARD_DEVICE_NAME_LCD_BRIGHTNESS, &bl_cfg) == ESP_OK && bl_cfg) {
                bl_gpio = ((periph_ledc_config_t *)bl_cfg)->gpio_num;
            }
            printf("  speed_mode=%d channel=%d gpio_num=%d (config, may be garbage)\n",
                   s_bl_handle.speed_mode, s_bl_handle.channel, bl_gpio);
            printf("  cur_duty=%lu / 1023 (100%%)\n", (unsigned long)cur_duty);
            if (bl_gpio >= 0 && bl_gpio < 48) {
                int lvl = gpio_get_level(bl_gpio);
                printf("  gpio%d physical level=%d\n", bl_gpio, lvl);
            }
            /* Hardcoded GPIO42 read (lckfb_szpi_esp32s3 backlight pin).
             * Bypasses the broken config struct lookup. */
            int lvl42 = gpio_get_level(42);
            printf("  [hardcoded] gpio42 physical level=%d (expect 0=LOW for backlight ON, output_invert=true)\n", lvl42);
        } else {
            printf("  not loaded: %s\n", esp_err_to_name(e2));
        }
        /* Print SPI panel IO config */
        if (lcd_ok) {
            void *lcd_cfg_v = NULL;
            if (esp_board_manager_get_device_config(ESP_BOARD_DEVICE_NAME_DISPLAY_LCD, &lcd_cfg_v) == ESP_OK && lcd_cfg_v) {
                dev_display_lcd_config_t *lc = (dev_display_lcd_config_t *)lcd_cfg_v;
                esp_lcd_panel_io_spi_config_t *io = &lc->sub_cfg.spi.io_spi_config;
                printf("[SPI IO Config]\n");
                printf("  cs_gpio_num=%d dc_gpio_num=%d spi_mode=%d pclk_hz=%d\n",
                       io->cs_gpio_num, io->dc_gpio_num, io->spi_mode, (int)io->pclk_hz);
                printf("  trans_queue_depth=%d lcd_cmd_bits=%d lcd_param_bits=%d\n",
                       io->trans_queue_depth, io->lcd_cmd_bits, io->lcd_param_bits);
                printf("  flags: dc_high_on_cmd=%d dc_low_on_data=%d dc_low_on_param=%d cs_high_active=%d\n",
                       io->flags.dc_high_on_cmd, io->flags.dc_low_on_data,
                       io->flags.dc_low_on_param, io->flags.cs_high_active);
                /* Check DC pin (GPIO39) physical level */
                int dc_lvl = gpio_get_level(io->dc_gpio_num);
                printf("  [check] gpio%d (DC) physical level=%d (idle state, expect 0=cmd mode)\n",
                       io->dc_gpio_num, dc_lvl);
                /* Check MOSI (GPIO40) and SCK (GPIO41) levels */
                printf("  [check] gpio40 (MOSI) level=%d, gpio41 (SCK) level=%d\n",
                       gpio_get_level(40), gpio_get_level(41));
            }
        }
        /* ST7789 read status via SPI */
        if (lcd_ok && s_io) {
            printf("[ST7789 SPI Read]\n");
            uint8_t rddpm = 0, rddmad = 0, rddcol = 0, rddim = 0, rddsd = 0;
            esp_err_t e_pm  = esp_lcd_panel_io_rx_param(s_io, 0x0A, &rddpm, 1);
            esp_err_t e_mad = esp_lcd_panel_io_rx_param(s_io, 0x0B, &rddmad, 1);
            esp_err_t e_col = esp_lcd_panel_io_rx_param(s_io, 0x0C, &rddcol, 1);
            esp_err_t e_im  = esp_lcd_panel_io_rx_param(s_io, 0x0D, &rddim, 1);
            esp_err_t e_sd  = esp_lcd_panel_io_rx_param(s_io, 0x3E, &rddsd, 1);
            printf("  RDDPM(0x0A)=%02X err=%s  [bit2=DISP_OFF bit3=SLEEP_IN]\n",
                   rddpm, esp_err_to_name(e_pm));
            printf("  RDDMADCTR(0x0B)=%02X err=%s\n", rddmad, esp_err_to_name(e_mad));
            printf("  RDDCOLMOD(0x0C)=%02X err=%s\n", rddcol, esp_err_to_name(e_col));
            printf("  RDDIM(0x0D)=%02X err=%s\n", rddim, esp_err_to_name(e_im));
            printf("  RDDSD(0x3E)=%02X err=%s\n", rddsd, esp_err_to_name(e_sd));
            if (e_pm == ESP_OK && rddpm == 0) {
                printf("  >>> RDDPM=0x00: SPI bus no response (CS/SCK/MOSI not working or panel not powered)\n");
            } else if (e_pm == ESP_OK) {
                printf("  >>> sleep=%d disp_off=%d partial=%d idle=%d boost_off=%d\n",
                       (rddpm >> 3) & 1, (rddpm >> 2) & 1, (rddpm >> 4) & 1, (rddpm >> 5) & 1, (rddpm >> 6) & 1);
            }
        } else {
            printf("[ST7789 SPI Read] skipped (LCD not ready)\n");
        }
        printf("=== End Diagnostic ===\n");
        return 0;
    }

    esp_err_t err = ensure_lcd_ready();
    if (err != ESP_OK) {
        printf("LCD not available: %s\n", esp_err_to_name(err));
        return 1;
    }

    if (strcmp(sub, "bl") == 0) {
        if (argc < 3) {
            printf("Usage: lcd bl <0-100>\n");
            return 1;
        }
        int percent = atoi(argv[2]);
        err = set_backlight_percent(percent);
        if (err != ESP_OK) {
            printf("Backlight set failed: %s\n", esp_err_to_name(err));
            return 1;
        }
        printf("Backlight set to %d%%\n", percent);
        return 0;
    }

    if (strcmp(sub, "raw") == 0) {
        /* Send raw SPI command without acquiring display arbiter.
         * Usage: lcd raw <cmd_hex> [param_hex...]
         * Examples: lcd raw 0x29          (DISPON)
         *           lcd raw 0x11           (SLEEP_OUT)
         *           lcd raw 0x2A 0 0 0x14 0x01 0xEF  (CASET) */
        if (argc < 3) {
            printf("Usage: lcd raw <cmd_hex> [param_hex...]\n");
            return 1;
        }
        int cmd = (int)strtol(argv[2], NULL, 0);
        uint8_t params[16];
        int nparam = 0;
        for (int i = 3; i < argc && nparam < (int)sizeof(params); i++) {
            params[nparam++] = (uint8_t)strtol(argv[i], NULL, 0);
        }
        esp_err_t e = esp_lcd_panel_io_tx_param(s_io, cmd, params, nparam);
        printf("SPI cmd 0x%02X (%d params): %s\n",
               (unsigned)cmd, nparam, e == ESP_OK ? "ok" : esp_err_to_name(e));
        return 0;
    }

    if (strcmp(sub, "gpiotest") == 0) {
        /* Direct GPIO control of backlight pin (bypass LEDC).
         * Tests whether GPIO42 -> backlight LED hardware link is working.
         * WARNING: stops LEDC; power cycle required to restore PWM backlight. */
        printf("=== GPIO42 Direct Backlight Test ===\n");
        printf("This stops LEDC and toggles GPIO42 directly.\n");
        printf("Power cycle required to restore LEDC config.\n\n");

        /* Stop LEDC on the backlight channel */
        load_backlight_handle();
        esp_err_t e_stop = ledc_stop(s_bl_handle.speed_mode, s_bl_handle.channel, 0);
        printf("ledc_stop: %s\n", esp_err_to_name(e_stop));
        vTaskDelay(pdMS_TO_TICKS(100));

        /* Configure GPIO42 as output */
        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << 42),
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        esp_err_t e_cfg = gpio_config(&io_conf);
        printf("gpio_config(42, OUTPUT): %s\n", esp_err_to_name(e_cfg));
        if (e_cfg != ESP_OK) {
            return 1;
        }

        printf("\nToggling GPIO42 6 times (1s each)...\n");
        for (int i = 0; i < 6; i++) {
            int lvl = (i % 2 == 0) ? 0 : 1;
            gpio_set_level(42, lvl);
            printf(">>> [%d/6] GPIO42 = %d (%s) for 1s\n", i + 1, lvl,
                   lvl == 0 ? "LOW, backlight ON" : "HIGH, backlight OFF");
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        /* Leave backlight ON */
        gpio_set_level(42, 0);
        printf(">>> Final: GPIO42 = 0 (backlight ON)\n");

        printf("\nDid the screen brightness toggle 3 times?\n");
        printf("- If YES: backlight hardware OK, problem is in SPI/ST7789 image rendering\n");
        printf("- If NO:  hardware issue (GPIO42 not connected or backlight LED broken)\n");
        return 0;
    }

    if (strcmp(sub, "gpiospi") == 0) {
        /* Bit-bang SPI with self-verification: every set is followed by a read.
         * If read != set, GPIO is still held by SPI peripheral -> bit-bang is无效.
         * Uses GPIO_MODE_INPUT_OUTPUT so get_level reads the actual pin. */
        printf("=== GPIO Bit-Bang SPI Test (self-verify) ===\n");
        printf("Sending 0x21 (INVON) via bit-bang SPI to ST7789.\n\n");

        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << 39) | (1ULL << 40) | (1ULL << 41),
            .mode = GPIO_MODE_INPUT_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        esp_err_t e_cfg = gpio_config(&io_conf);
        printf("gpio_config(39/40/41, INPUT_OUTPUT): %s\n", esp_err_to_name(e_cfg));
        if (e_cfg != ESP_OK) {
            return 1;
        }

        /* Control test: do we actually control the GPIOs?
         * If SPI peripheral still owns them, set/get will mismatch. */
        printf("\n[GPIO control test]\n");
        gpio_set_level(40, 1); int t1 = gpio_get_level(40);
        gpio_set_level(40, 0); int t0 = gpio_get_level(40);
        printf("  GPIO40(MOSI): set=1 -> read=%d, set=0 -> read=%d %s\n",
               t1, t0, (t1==1 && t0==0) ? "OK" : "*** FAIL (still held by SPI) ***");
        gpio_set_level(41, 1); int s1 = gpio_get_level(41);
        gpio_set_level(41, 0); int s0 = gpio_get_level(41);
        printf("  GPIO41(SCK):  set=1 -> read=%d, set=0 -> read=%d %s\n",
               s1, s0, (s1==1 && s0==0) ? "OK" : "*** FAIL (still held by SPI) ***");
        gpio_set_level(39, 0); int d0 = gpio_get_level(39);
        gpio_set_level(39, 1); int d1 = gpio_get_level(39);
        printf("  GPIO39(DC):   set=0 -> read=%d, set=1 -> read=%d %s\n",
               d0, d1, (d0==0 && d1==1) ? "OK" : "*** FAIL ***");

        /* Read PCA9557 input port to verify CS line actually driven low.
         * PCA9557 Input Port Register always reflects actual pin level
         * regardless of direction setting, so this catches "output reg says 0
         * but pin is floating/high". IO0=LCD_CS, IO1=PA_EN, IO2=CAM_RST. */
        void *exp_hdl = NULL;
        esp_err_t e_exp = esp_board_manager_get_device_handle(ESP_BOARD_DEVICE_NAME_GPIO_EXPANDER, &exp_hdl);
        if (e_exp == ESP_OK && exp_hdl) {
            esp_io_expander_handle_t exp = *((esp_io_expander_handle_t *)exp_hdl);
            uint32_t in_val = 0xFFFFFFFF;
            esp_err_t e_in = esp_io_expander_get_level(exp, 0xFF, &in_val);
            printf("\n[PCA9557 Input Port (actual pin levels)]\n");
            printf("  read: %s, raw=0x%02X\n", esp_err_to_name(e_in), (unsigned)in_val);
            printf("  IO0(LCD_CS) = %d  (expect 0=LOW for CS active)\n",
                   (int)(in_val & 0x01));
            printf("  IO1(PA_EN)  = %d  (expect 1=HIGH for power on)\n",
                   (int)((in_val >> 1) & 0x01));
            printf("  IO2(CAM_RST)= %d\n", (int)((in_val >> 2) & 0x01));
        } else {
            printf("\n[PCA9557] not available: %s\n", esp_err_to_name(e_exp));
        }

        /* Set idle: DC=0 (cmd mode), SCK high (mode 2) */
        gpio_set_level(39, 0);
        gpio_set_level(41, 1);
        vTaskDelay(pdMS_TO_TICKS(10));

        /* Send complete init + RAMWR white pixels via bit-bang.
         * This is the definitive test: if screen turns white, ST7789 hardware
         * works and ESP-IDF SPI driver is broken. If not, ST7789 hardware fault.
         *
         * ST7789 SPI mode 2 (CPOL=1, CPHA=0): SCK idle high, sample on rising edge.
         * Bit order: MSB first.
         * DC=0 means command, DC=1 means data. */
        printf("\n[Bit-bang full init + white RAMWR test]\n");
        printf("Sending SWRESET -> SLPOUT -> DISPON -> RAMWR -> 76800 white pixels...\n");

        /* Helper inline: send 1 byte via bit-bang */
        #define BB_SEND(b, dc) do {                                  \
            gpio_set_level(39, (dc));  /* DC: 0=cmd, 1=data */       \
            for (volatile int j = 0; j < 100; j++);                  \
            for (int i = 7; i >= 0; i--) {                           \
                int bit = ((b) >> i) & 1;                            \
                gpio_set_level(40, bit);                             \
                for (volatile int j = 0; j < 100; j++);              \
                gpio_set_level(41, 0);  /* SCK falling */            \
                for (volatile int j = 0; j < 100; j++);              \
                gpio_set_level(41, 1);  /* SCK rising (sample) */    \
                for (volatile int j = 0; j < 100; j++);              \
            }                                                        \
        } while (0)

        /* 1. SWRESET (0x01) - software reset */
        BB_SEND(0x01, 0);
        printf("  SWRESET sent, waiting 200ms...\n");
        vTaskDelay(pdMS_TO_TICKS(200));

        /* 2. SLPOUT (0x11) - exit sleep mode */
        BB_SEND(0x11, 0);
        printf("  SLPOUT sent, waiting 200ms...\n");
        vTaskDelay(pdMS_TO_TICKS(200));

        /* 3. INVON (0x21) - inversion on (lckfb board uses inverted colors) */
        BB_SEND(0x21, 0);
        printf("  INVON sent, waiting 100ms...\n");
        vTaskDelay(pdMS_TO_TICKS(100));

        /* 4. DISPON (0x29) - display on */
        BB_SEND(0x29, 0);
        printf("  DISPON sent, waiting 200ms...\n");
        vTaskDelay(pdMS_TO_TICKS(200));

        /* 5. RAMWR (0x2C) - start frame data write */
        BB_SEND(0x2C, 0);
        printf("  RAMWR sent, now writing 320x240 white pixels (RGB565 0xFFFF)...\n");

        /* 6. Send 320*240 = 76800 white pixels (2 bytes each = 153600 bytes)
         * Total bytes = 153600. Each byte = 8 bits = ~24us per byte.
         * Total time ~= 3.7 seconds. */
        for (int p = 0; p < 320 * 240; p++) {
            BB_SEND(0xFF, 1);  /* high byte */
            BB_SEND(0xFF, 1);  /* low byte */
        }
        printf("  Done writing pixels. Waiting 1s for ST7789 to refresh...\n");
        vTaskDelay(pdMS_TO_TICKS(1000));

        printf("\n[after] gpio39(DC)=%d gpio40(MOSI)=%d gpio41(SCK)=%d\n",
               gpio_get_level(39), gpio_get_level(40), gpio_get_level(41));
        printf("\n>>> FINAL DIAGNOSIS:\n");
        printf(">>> If screen is WHITE: ST7789 hardware OK, problem is in ESP-IDF SPI driver.\n");
        printf(">>> If screen still dark/unchanged: ST7789 hardware FAULT\n");
        printf("    (MOSI/SCK/CS line cold solder, broken trace, or panel damaged).\n");
        printf("    No software fix possible - need hardware inspection/rework.\n");
        printf("Power cycle required to restore SPI driver.\n");
        return 0;
    }

    /* Commands below acquire the display */
    err = acquire_display();
    if (err != ESP_OK) {
        printf("Cannot acquire display: %s\n", esp_err_to_name(err));
        return 1;
    }

    if (strcmp(sub, "on") == 0) {
        err = esp_lcd_panel_disp_on_off(s_panel, true);
        printf("Display ON: %s\n", err == ESP_OK ? "ok" : esp_err_to_name(err));
        return 0;
    }

    if (strcmp(sub, "off") == 0) {
        err = esp_lcd_panel_disp_on_off(s_panel, false);
        printf("Display OFF: %s\n", err == ESP_OK ? "ok" : esp_err_to_name(err));
        return 0;
    }

    if (strcmp(sub, "rst") == 0) {
        err = esp_lcd_panel_reset(s_panel);
        printf("Panel reset: %s\n", err == ESP_OK ? "ok" : esp_err_to_name(err));
        if (err == ESP_OK) {
            err = esp_lcd_panel_init(s_panel);
            printf("Panel init: %s\n", err == ESP_OK ? "ok" : esp_err_to_name(err));
        }
        return 0;
    }

    if (strcmp(sub, "fill") == 0) {
        if (argc < 3) {
            printf("Usage: lcd fill <color>\n");
            return 1;
        }
        uint16_t c = to_lcd_color(parse_color(argv[2]));
        uint32_t total = (uint32_t)s_width * s_height;
        for (uint32_t i = 0; i < total; i++) {
            s_fb[i] = c;
        }
        err = flush_full();
        printf("Filled %dx%d with 0x%04X: %s\n", s_width, s_height, parse_color(argv[2]),
               err == ESP_OK ? "ok" : esp_err_to_name(err));
        return 0;
    }

    if (strcmp(sub, "yingwu") == 0) {
        /* Draw Lichuang official parrot image (RGB565 320x240) for hardware comparison.
         * Transfer in DMA_STRIP_HEIGHT strips via s_dma_buf (DMA-capable).
         * With data_endian=BIG (default), no byte swap is needed. */
        esp_err_t ret = ESP_OK;
        for (int y = 0; y < s_height; y += DMA_STRIP_HEIGHT) {
            int h = (y + DMA_STRIP_HEIGHT > s_height) ? (s_height - y) : DMA_STRIP_HEIGHT;
            size_t strip_bytes = (size_t)s_width * h * sizeof(uint16_t);
            memcpy(s_dma_buf, &gImage_yingwu[y * s_width * 2], strip_bytes);
            err = esp_lcd_panel_draw_bitmap(s_panel, 0, y, s_width, y + h, s_dma_buf);
            if (err != ESP_OK) {
                printf("draw_bitmap(y=%d) failed: %s\n", y, esp_err_to_name(err));
                if (ret == ESP_OK) ret = err;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        printf("Draw yingwu %dx%d: %s\n", s_width, s_height,
               ret == ESP_OK ? "ok" : esp_err_to_name(ret));
        return 0;
    }

    if (strcmp(sub, "direct") == 0) {
        /* Direct LCD init using lcd_direct.c (independent driver mirroring
         * Lichuang 06-lcd). This bypasses board manager completely.
         * It releases board manager's LCD panel/IO and SPI bus, then
         * re-initializes everything from scratch with Lichuang's exact config. */
        (void)argc; (void)argv;

        /* Step 1: Release board manager LCD resources so we can reuse the SPI
         * bus and GPIO40/41/39. Get the panel/io handles and delete them. */
        esp_lcd_panel_handle_t bm_panel = NULL;
        esp_lcd_panel_io_handle_t bm_io = NULL;
        void *bm_dev_handle = NULL;
        int r = esp_board_device_get_handle("display_lcd", &bm_dev_handle);
        if (r == 0 && bm_dev_handle != NULL) {
            /* dev_display_lcd_handles_t { io_handle, panel_handle } */
            esp_lcd_panel_io_handle_t *p_io = (esp_lcd_panel_io_handle_t *)bm_dev_handle;
            esp_lcd_panel_handle_t *p_panel = (esp_lcd_panel_handle_t *)(p_io + 1);
            bm_io = *p_io;
            bm_panel = *p_panel;
            printf("[direct] board manager panel=%p io=%p\n", bm_panel, bm_io);
        }
        if (bm_panel) {
            esp_lcd_panel_del(bm_panel);
            printf("[direct] board manager panel deleted\n");
        }
        if (bm_io) {
            esp_lcd_panel_io_del(bm_io);
            printf("[direct] board manager panel IO deleted\n");
        }
        vTaskDelay(pdMS_TO_TICKS(10));

        /* Step 2: Initialize the independent LCD driver. */
        esp_err_t ret = lcd_direct_init();
        if (ret != ESP_OK) {
            printf("[direct] lcd_direct_init failed: %s\n", esp_err_to_name(ret));
            return 1;
        }

        /* Step 3: Draw the parrot image using Lichuang's logic. */
        lcd_direct_draw_bitmap(0, 0, 320, 240, gImage_yingwu);
        printf("[direct] Draw parrot 320x240: ok\n");
        return 0;
    }

    if (strcmp(sub, "direct_fill") == 0) {
        /* Fill screen with a solid color via the direct driver. */
        (void)argc; (void)argv;
        if (lcd_direct_get_panel() == NULL) {
            printf("Run 'lcd direct' first to initialize the direct driver\n");
            return 1;
        }
        uint16_t color = 0xFFFF;  /* white */
        if (argc >= 3) {
            color = parse_color(argv[2]);
        }
        lcd_direct_set_color(color);
        printf("direct_fill 0x%04X: ok\n", color);
        return 0;
    }

    if (strcmp(sub, "pixel") == 0) {
        if (argc < 5) {
            printf("Usage: lcd pixel <x> <y> <color>\n");
            return 1;
        }
        int x = atoi(argv[2]);
        int y = atoi(argv[3]);
        uint16_t c = parse_color(argv[4]);
        draw_pixel(x, y, c);
        err = flush_region(x, y, x + 1, y + 1);
        printf("Pixel (%d,%d) = 0x%04X: %s\n", x, y, c, err == ESP_OK ? "ok" : esp_err_to_name(err));
        return 0;
    }

    if (strcmp(sub, "line") == 0) {
        if (argc < 7) {
            printf("Usage: lcd line <x1> <y1> <x2> <y2> <color>\n");
            return 1;
        }
        int x1 = atoi(argv[2]);
        int y1 = atoi(argv[3]);
        int x2 = atoi(argv[4]);
        int y2 = atoi(argv[5]);
        uint16_t c = parse_color(argv[6]);
        draw_line(x1, y1, x2, y2, c);
        int minx = x1 < x2 ? x1 : x2;
        int miny = y1 < y2 ? y1 : y2;
        int maxx = x1 > x2 ? x1 : x2;
        int maxy = y1 > y2 ? y1 : y2;
        err = flush_region(minx, miny, maxx + 1, maxy + 1);
        printf("Line (%d,%d)-(%d,%d) = 0x%04X: %s\n", x1, y1, x2, y2, c,
               err == ESP_OK ? "ok" : esp_err_to_name(err));
        return 0;
    }

    if (strcmp(sub, "rect") == 0) {
        if (argc < 7) {
            printf("Usage: lcd rect <x1> <y1> <x2> <y2> <color>\n");
            return 1;
        }
        int x1 = atoi(argv[2]);
        int y1 = atoi(argv[3]);
        int x2 = atoi(argv[4]);
        int y2 = atoi(argv[5]);
        uint16_t c = parse_color(argv[6]);
        draw_rect(x1, y1, x2, y2, c);
        err = flush_region(x1, y1, x2 + 1, y2 + 1);
        printf("Rect (%d,%d)-(%d,%d) = 0x%04X: %s\n", x1, y1, x2, y2, c,
               err == ESP_OK ? "ok" : esp_err_to_name(err));
        return 0;
    }

    if (strcmp(sub, "text") == 0) {
        if (argc < 6) {
            printf("Usage: lcd text <x> <y> <color> <text...>\n");
            return 1;
        }
        int x = atoi(argv[2]);
        int y = atoi(argv[3]);
        uint16_t c = parse_color(argv[4]);
        char buf[256];
        buf[0] = '\0';
        for (int i = 5; i < argc; i++) {
            if (i > 5) {
                strncat(buf, " ", sizeof(buf) - strlen(buf) - 1);
            }
            strncat(buf, argv[i], sizeof(buf) - strlen(buf) - 1);
        }
        draw_text(x, y, c, buf);
        int text_w = (int)strlen(buf) * FONT_WIDTH;
        err = flush_region(x, y, x + text_w, y + FONT_HEIGHT);
        printf("Text at (%d,%d): \"%s\": %s\n", x, y, buf,
               err == ESP_OK ? "ok" : esp_err_to_name(err));
        return 0;
    }

    printf("Unknown subcommand: %s\n", sub);
    return 1;
}

esp_err_t register_lcd_command(void)
{
    const esp_console_cmd_t cmd = {
        .command = "lcd",
        .help = "LCD test: lcd <fill|pixel|line|rect|text|on|off|bl|rst|info|release> ...",
        .hint = NULL,
        .func = &cmd_lcd,
    };
    return esp_console_cmd_register(&cmd);
}
