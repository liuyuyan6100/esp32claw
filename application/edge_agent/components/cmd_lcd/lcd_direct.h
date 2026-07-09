/*
 * lcd_direct.h - Independent LCD driver mirroring Lichuang 06-lcd reference.
 *
 * This driver is self-contained: it reuses the board manager's I2C bus
 * (driver_ng) to control PCA9557 (LCD_CS), re-initializes the SPI bus with
 * Lichuang's exact parameters, and creates a new ST7789 panel. The logic is
 * 1:1 with D:\code\espclaw\lichuang-dev\06-lcd\main\esp32_s3_szp.c.
 */
#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "esp_lcd_panel_ops.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize the LCD: I2C(PCA9557 CS) -> backlight -> SPI -> ST7789.
 * Mirrors bsp_display_new() + bsp_lcd_init() from 06-lcd.
 * Call lcd_direct_release_board_manager() first to free board manager resources. */
esp_err_t lcd_direct_init(void);

/* Get the panel handle created by lcd_direct_init(). */
esp_lcd_panel_handle_t lcd_direct_get_panel(void);

/* Pull LCD_CS low (0=select ST7789) or high (1=deselect). Mirrors lcd_cs(). */
void lcd_direct_cs(uint8_t level);

/* Set backlight brightness 0-100 percent. Mirrors bsp_display_brightness_set(). */
esp_err_t lcd_direct_set_brightness(int brightness_percent);

/* Fill the whole screen with a solid RGB565 color. Mirrors lcd_set_color(). */
void lcd_direct_set_color(uint16_t color);

/* Draw a bitmap region using Lichuang's lcd_draw_pictrue logic:
 * allocate full buffer in SPIRAM, memcpy, single draw_bitmap call. */
void lcd_direct_draw_bitmap(int x_start, int y_start, int x_end, int y_end,
                            const uint8_t *data);

#ifdef __cplusplus
}
#endif
