/*
 * lcd_direct.c - Independent LCD driver mirroring Lichuang 06-lcd reference.
 *
 * Hardware: Lichuang SZPI-ESP32S3 (ESP32-S3 + ST7789 320x240 SPI LCD)
 *
 * Pinout (identical to Lichuang 06-lcd):
 *   I2C:  SDA=GPIO1, SCL=GPIO2  (reused from board manager's i2c_master bus)
 *   PCA9557: 7-bit addr 0x19, IO0=LCD_CS, IO1=PA_EN, IO2=DVP_PWDN
 *   SPI:  MOSI=GPIO40, SCK=GPIO41, CS=NC (PCA9557 IO0), DC=GPIO39
 *   RST:  NC (software reset only)
 *   BL:   GPIO42 (LEDC, active-low via output_invert)
 *
 * SPI config (identical to 06-lcd):
 *   SPI3_HOST, PCLK=80MHz, spi_mode=2, trans_queue_depth=10
 *   max_transfer_sz = 320*240*2 = 153600 (full frame)
 *   data_endian = default BIG (no swap)
 *
 * Init sequence (1:1 with bsp_display_new + bsp_lcd_init):
 *   1. backlight_init (LEDC, output_invert=true)
 *   2. spi_bus_initialize(SPI3_HOST, max=153600, SPI_DMA_CH_AUTO)
 *   3. esp_lcd_new_panel_io_spi (dc=39, cs=NC, mode=2, 80MHz)
 *   4. esp_lcd_new_panel_st7789 (reset=NC, RGB, 16bpp, endian=default)
 *   5. esp_lcd_panel_reset
 *   6. lcd_cs(0)  <-- pull LCD_CS LOW to select ST7789
 *   7. esp_lcd_panel_init
 *   8. esp_lcd_panel_invert_color(true)
 *   9. esp_lcd_panel_swap_xy(true)
 *  10. esp_lcd_panel_mirror(true, false)
 *  11. lcd_set_color(0x0000)  <-- clear screen black
 *  12. esp_lcd_panel_disp_on_off(true)
 *  13. backlight_on (duty=1023)
 *
 * I2C/PCA9557 strategy:
 *   Board manager already initialized I2C bus with driver_ng. We reuse that
 *   bus handle via esp_board_manager_get_periph_handle("i2c_master"), then
 *   i2c_master_bus_add_device() to add our own PCA9557 device at 0x19. This
 *   avoids the old i2c.h driver conflict and lets us control LCD_CS directly.
 */
#include "lcd_direct.h"

#include <string.h>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_board_manager.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "lcd_direct";

/* ---- Pin definitions (identical to 06-lcd esp32_s3_szp.h) ---- */
#define BSP_LCD_PIXEL_CLOCK_HZ  (80 * 1000 * 1000)
#define BSP_LCD_SPI_NUM         (SPI3_HOST)
#define BSP_LCD_H_RES           (320)
#define BSP_LCD_V_RES           (240)
#define BSP_LCD_BITS_PER_PIXEL  (16)
#define LCD_CMD_BITS            (8)
#define LCD_PARAM_BITS          (8)
#define BSP_LCD_SPI_MOSI        (GPIO_NUM_40)
#define BSP_LCD_SPI_CLK         (GPIO_NUM_41)
#define BSP_LCD_SPI_CS          (GPIO_NUM_NC)
#define BSP_LCD_DC              (GPIO_NUM_39)
#define BSP_LCD_RST             (GPIO_NUM_NC)
#define BSP_LCD_BACKLIGHT       (GPIO_NUM_42)

/* LEDC backlight config (identical to 06-lcd) */
#define LCD_LEDC_CH             (LEDC_CHANNEL_0)
#define LCD_LEDC_TIMER          (LEDC_TIMER_1)
#define LCD_LEDC_FREQ_HZ        (5000)
#define LCD_LEDC_RESOLUTION     (LEDC_TIMER_10_BIT)
#define LCD_LEDC_MAX_DUTY       (1023)

/* PCA9557 config (identical to 06-lcd) */
#define PCA9557_7BIT_ADDR       (0x19)
#define PCA9557_REG_INPUT       (0x00)
#define PCA9557_REG_OUTPUT      (0x01)
#define PCA9557_REG_POLARITY    (0x02)
#define PCA9557_REG_CONFIG      (0x03)
#define PCA9557_I2C_TIMEOUT_MS  (1000)
#define PCA9557_I2C_CLK_HZ      (100000)

/* ---- State ---- */
static bool s_backlight_inited = false;
static bool s_spi_inited = false;
static bool s_pca9557_inited = false;
static esp_lcd_panel_io_handle_t s_io_handle = NULL;
static esp_lcd_panel_handle_t s_panel_handle = NULL;
static i2c_master_bus_handle_t s_i2c_bus = NULL;
static i2c_master_dev_handle_t s_pca9557_dev = NULL;

/* ============================================================
 * PCA9557 control - mirrors 06-lcd pca9557_* functions
 * ============================================================ */

static esp_err_t pca9557_read_reg(uint8_t reg_addr, uint8_t *data, size_t len)
{
    if (s_pca9557_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return i2c_master_transmit_receive(s_pca9557_dev, &reg_addr, 1, data, len,
                                       PCA9557_I2C_TIMEOUT_MS);
}

static esp_err_t pca9557_write_reg(uint8_t reg_addr, uint8_t value)
{
    if (s_pca9557_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t buf[2] = { reg_addr, value };
    return i2c_master_transmit(s_pca9557_dev, buf, sizeof(buf),
                               PCA9557_I2C_TIMEOUT_MS);
}

/* Initialize PCA9557: add I2C device on board manager's bus, then configure
 * IO0/1/2 as output with default value 0x05 (DVP_PWDN=1, PA_EN=0, LCD_CS=1).
 * Mirrors pca9557_init() in 06-lcd. */
static esp_err_t pca9557_init(void)
{
    if (s_pca9557_inited) {
        return ESP_OK;
    }

    /* Get I2C bus handle from board manager (driver_ng, no conflict). */
    esp_err_t ret = esp_board_manager_get_periph_handle("i2c_master",
                                                        (void **)&s_i2c_bus);
    if (ret != ESP_OK || s_i2c_bus == NULL) {
        ESP_LOGE(TAG, "get i2c_master handle failed: %s", esp_err_to_name(ret));
        return ESP_ERR_NOT_FOUND;
    }

    /* Probe PCA9557 at 7-bit address 0x19. */
    ret = i2c_master_probe(s_i2c_bus, PCA9557_7BIT_ADDR, 100);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "PCA9557 probe failed at 0x%02X: %s",
                 PCA9557_7BIT_ADDR, esp_err_to_name(ret));
        return ret;
    }

    /* Add our own I2C device for PCA9557. */
    const i2c_device_config_t dev_cfg = {
        .device_address = PCA9557_7BIT_ADDR,
        .scl_speed_hz   = PCA9557_I2C_CLK_HZ,
    };
    ret = i2c_master_bus_add_device(s_i2c_bus, &dev_cfg, &s_pca9557_dev);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "i2c_master_bus_add_device failed: %s",
                 esp_err_to_name(ret));
        return ret;
    }

    /* Write default output value: DVP_PWDN=1, PA_EN=0, LCD_CS=1 (0x05).
     * This matches 06-lcd pca9557_init() exactly.
     * NOTE: board manager already set PA_EN=1, DVP_PWDN=0, LCD_CS=0 at boot.
     * We intentionally keep CS=1 here to deselect LCD before init, matching
     * 06-lcd's flow. PA_EN/DVP_PWDN will be reset to 06-lcd defaults too,
     * which is fine (no camera/audio active during this test). */
    ret = pca9557_write_reg(PCA9557_REG_OUTPUT, 0x05);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "set output reg failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Configure IO0/1/2 as output, others as input (0xF8). */
    ret = pca9557_write_reg(PCA9557_REG_CONFIG, 0xF8);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "set config reg failed: %s", esp_err_to_name(ret));
        return ret;
    }

    s_pca9557_inited = true;
    uint8_t out_val = 0, cfg_val = 0;
    pca9557_read_reg(PCA9557_REG_OUTPUT, &out_val, 1);
    pca9557_read_reg(PCA9557_REG_CONFIG, &cfg_val, 1);
    ESP_LOGI(TAG, "PCA9557 init OK: output=0x%02X config=0x%02X",
             out_val, cfg_val);
    return ESP_OK;
}

/* Set a single PCA9557 IO pin level. Mirrors pca9557_set_output_state(). */
static esp_err_t pca9557_set_pin(uint8_t gpio_bit, uint8_t level)
{
    uint8_t data = 0;
    esp_err_t ret = pca9557_read_reg(PCA9557_REG_OUTPUT, &data, 1);
    if (ret != ESP_OK) {
        return ret;
    }
    if (level) {
        data |= (1 << gpio_bit);
    } else {
        data &= ~(1 << gpio_bit);
    }
    return pca9557_write_reg(PCA9557_REG_OUTPUT, data);
}

/* Control LCD_CS (PCA9557 IO0). Mirrors lcd_cs() in 06-lcd. */
void lcd_direct_cs(uint8_t level)
{
    if (!s_pca9557_inited) {
        ESP_LOGE(TAG, "lcd_direct_cs: PCA9557 not initialized");
        return;
    }
    esp_err_t ret = pca9557_set_pin(0, level);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "lcd_direct_cs(%d) failed: %s", level, esp_err_to_name(ret));
    }
}

/* ============================================================
 * Backlight (LEDC) - mirrors 06-lcd bsp_display_brightness_*
 * ============================================================ */

static esp_err_t backlight_init(void)
{
    if (s_backlight_inited) {
        return ESP_OK;
    }

    const ledc_timer_config_t timer_conf = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LCD_LEDC_RESOLUTION,
        .timer_num       = LCD_LEDC_TIMER,
        .freq_hz         = LCD_LEDC_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    esp_err_t ret = ledc_timer_config(&timer_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ledc_timer_config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    const ledc_channel_config_t ch_conf = {
        .gpio_num        = BSP_LCD_BACKLIGHT,
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .channel         = LCD_LEDC_CH,
        .intr_type       = LEDC_INTR_DISABLE,
        .timer_sel       = LCD_LEDC_TIMER,
        .duty            = 0,
        .hpoint          = 0,
        .flags.output_invert = true,
    };
    ret = ledc_channel_config(&ch_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "ledc_channel_config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    s_backlight_inited = true;
    ESP_LOGI(TAG, "Backlight init OK (gpio=%d, invert=true, 10bit@5kHz)",
             BSP_LCD_BACKLIGHT);
    return ESP_OK;
}

esp_err_t lcd_direct_set_brightness(int brightness_percent)
{
    if (!s_backlight_inited) {
        return ESP_ERR_INVALID_STATE;
    }
    if (brightness_percent > 100) brightness_percent = 100;
    if (brightness_percent < 0) brightness_percent = 0;
    uint32_t duty = ((uint32_t)LCD_LEDC_MAX_DUTY * brightness_percent) / 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LCD_LEDC_CH, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LCD_LEDC_CH);
    return ESP_OK;
}

/* ============================================================
 * SPI bus + ST7789 panel - mirrors 06-lcd bsp_display_new()
 * ============================================================ */

static esp_err_t spi_and_panel_init(void)
{
    if (s_panel_handle != NULL) {
        return ESP_OK;
    }

    /* 1. Initialize SPI bus with max_transfer_sz = full frame (153600 bytes).
     * This is the critical difference from board manager (which uses 12800).
     * Caller (cmd_lcd.c) must have already deleted board manager's panel/IO
     * so the SPI device is released. We free the bus first, then re-init. */
    if (!s_spi_inited) {
        /* Try to free any existing SPI bus (board manager's, max=12800).
         * Ignore errors - if bus wasn't initialized, spi_bus_free returns
         * ESP_ERR_INVALID_STATE which is fine. */
        esp_err_t free_ret = spi_bus_free(BSP_LCD_SPI_NUM);
        if (free_ret == ESP_OK) {
            ESP_LOGI(TAG, "Freed existing SPI bus (board manager's)");
        }
        vTaskDelay(pdMS_TO_TICKS(10));

        const spi_bus_config_t buscfg = {
            .sclk_io_num     = BSP_LCD_SPI_CLK,
            .mosi_io_num     = BSP_LCD_SPI_MOSI,
            .miso_io_num     = GPIO_NUM_NC,
            .quadwp_io_num   = GPIO_NUM_NC,
            .quadhd_io_num   = GPIO_NUM_NC,
            .max_transfer_sz = BSP_LCD_H_RES * BSP_LCD_V_RES * sizeof(uint16_t),
        };
        esp_err_t ret = spi_bus_initialize(BSP_LCD_SPI_NUM, &buscfg,
                                           SPI_DMA_CH_AUTO);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(ret));
            return ret;
        }
        s_spi_inited = true;
        ESP_LOGI(TAG, "SPI bus init OK (port=%d, mosi=%d, sck=%d, max=%d)",
                 BSP_LCD_SPI_NUM, BSP_LCD_SPI_MOSI, BSP_LCD_SPI_CLK,
                 BSP_LCD_H_RES * BSP_LCD_V_RES * sizeof(uint16_t));
    }

    /* 2. Create panel IO. Identical to 06-lcd io_config. */
    const esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num        = BSP_LCD_DC,
        .cs_gpio_num        = BSP_LCD_SPI_CS,
        .pclk_hz            = BSP_LCD_PIXEL_CLOCK_HZ,
        .lcd_cmd_bits       = LCD_CMD_BITS,
        .lcd_param_bits     = LCD_PARAM_BITS,
        .spi_mode           = 2,
        .trans_queue_depth  = 10,
    };
    esp_err_t ret = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BSP_LCD_SPI_NUM,
                                             &io_config, &s_io_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_new_panel_io_spi failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "Panel IO created (dc=%d, cs=NC, mode=2, %dMHz)",
             BSP_LCD_DC, BSP_LCD_PIXEL_CLOCK_HZ / 1000000);

    /* 3. Create ST7789 panel. NO data_endian field => default BIG (matches 06-lcd). */
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = BSP_LCD_RST,
        .rgb_ele_order  = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = BSP_LCD_BITS_PER_PIXEL,
    };
    ret = esp_lcd_new_panel_st7789(s_io_handle, &panel_config, &s_panel_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_new_panel_st7789 failed: %s", esp_err_to_name(ret));
        esp_lcd_panel_io_del(s_io_handle);
        s_io_handle = NULL;
        return ret;
    }
    ESP_LOGI(TAG, "ST7789 panel created (reset=NC, RGB, 16bpp, endian=default)");

    /* 4. Init sequence - EXACTLY mirrors bsp_display_new() + bsp_lcd_init(). */
    esp_lcd_panel_reset(s_panel_handle);                    /* software reset */
    ESP_LOGI(TAG, "panel_reset done");
    vTaskDelay(pdMS_TO_TICKS(10));

    lcd_direct_cs(0);                                       /* pull LCD_CS LOW */
    ESP_LOGI(TAG, "lcd_cs(0) done - ST7789 selected");
    vTaskDelay(pdMS_TO_TICKS(10));

    esp_lcd_panel_init(s_panel_handle);
    ESP_LOGI(TAG, "panel_init done");
    vTaskDelay(pdMS_TO_TICKS(50));

    esp_lcd_panel_invert_color(s_panel_handle, true);
    esp_lcd_panel_swap_xy(s_panel_handle, true);
    esp_lcd_panel_mirror(s_panel_handle, true, false);
    ESP_LOGI(TAG, "invert/swap_xy/mirror done");

    /* Clear screen black (matches bsp_lcd_init calling lcd_set_color(0x0000)). */
    lcd_direct_set_color(0x0000);

    esp_lcd_panel_disp_on_off(s_panel_handle, true);
    ESP_LOGI(TAG, "disp_on done");

    /* Backlight on at 100% */
    lcd_direct_set_brightness(100);
    ESP_LOGI(TAG, "backlight on 100%%");

    return ESP_OK;
}

esp_err_t lcd_direct_init(void)
{
    esp_err_t ret = pca9557_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "pca9557_init failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ret = backlight_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "backlight_init failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ret = spi_and_panel_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_and_panel_init failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "lcd_direct_init complete");
    return ESP_OK;
}

esp_lcd_panel_handle_t lcd_direct_get_panel(void)
{
    return s_panel_handle;
}

/* ============================================================
 * Drawing - mirrors 06-lcd lcd_set_color() and lcd_draw_pictrue()
 * ============================================================ */

void lcd_direct_set_color(uint16_t color)
{
    if (s_panel_handle == NULL) {
        ESP_LOGE(TAG, "lcd_direct_set_color: panel not initialized");
        return;
    }
    /* Allocate one row in SPIRAM (matches 06-lcd exactly). */
    uint16_t *buffer = (uint16_t *)heap_caps_malloc(BSP_LCD_H_RES * sizeof(uint16_t),
                                                    MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    if (buffer == NULL) {
        ESP_LOGE(TAG, "lcd_direct_set_color: alloc failed");
        return;
    }
    for (int i = 0; i < BSP_LCD_H_RES; i++) {
        buffer[i] = color;
    }
    for (int y = 0; y < BSP_LCD_V_RES; y++) {
        esp_lcd_panel_draw_bitmap(s_panel_handle, 0, y, BSP_LCD_H_RES, y + 1, buffer);
    }
    free(buffer);
}

void lcd_direct_draw_bitmap(int x_start, int y_start, int x_end, int y_end,
                            const uint8_t *data)
{
    if (s_panel_handle == NULL) {
        ESP_LOGE(TAG, "lcd_direct_draw_bitmap: panel not initialized");
        return;
    }
    /* SPI driver's setup_dma_priv_buffer() can't allocate 153600-byte internal
     * DMA buffer for PSRAM source, so we transfer in 16-row strips (10240
     * bytes each) via an internal DMA-capable buffer. This mirrors the
     * flush_full strategy used elsewhere in this project and is compatible
     * with ESP-IDF v5.5.4's SPI DMA priv buffer limits. */
    const int row_bytes = (x_end - x_start) * 2;
    const int strip_rows = 16;
    const size_t strip_bytes = (size_t)row_bytes * strip_rows;
    uint8_t *strip = (uint8_t *)heap_caps_malloc(strip_bytes, MALLOC_CAP_DMA);
    if (strip == NULL) {
        ESP_LOGE(TAG, "lcd_direct_draw_bitmap: alloc %u bytes DMA failed",
                 (unsigned)strip_bytes);
        return;
    }
    int total_rows = y_end - y_start;
    for (int y = 0; y < total_rows; y += strip_rows) {
        int rows_this = (total_rows - y < strip_rows) ? (total_rows - y) : strip_rows;
        size_t bytes_this = (size_t)row_bytes * rows_this;
        memcpy(strip, data + (size_t)y * row_bytes, bytes_this);
        esp_lcd_panel_draw_bitmap(s_panel_handle, x_start, y_start + y,
                                  x_end, y_start + y + rows_this, strip);
        /* Wait for non-blocking SPI transfer to complete before reusing strip */
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    heap_caps_free(strip);
}
