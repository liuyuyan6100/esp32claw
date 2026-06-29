/*
 * SPDX-FileCopyrightText: 2026
 * SPDX-License-Identifier: Apache-2.0
 *
 * Board-specific factories for the LCKFB Shi Zhan Pai ESP32-S3.
 */

#include <string.h>

#include "esp_check.h"
#include "esp_io_expander.h"
#include "esp_io_expander_tca9554.h"
#include "esp_lcd_panel_st7789.h"
#include "esp_lcd_touch_ft5x06.h"
#include "esp_log.h"

static const char *TAG = "LCKFB_SZPI_SETUP";

/*
 * PCA9557 and TCA9554 share the register layout used by esp_io_expander:
 * input=0x00, output=0x01, polarity=0x02, configuration=0x03.
 * The factory receives the probed 7-bit address (0x19 on this board).
 */
esp_err_t io_expander_factory_entry_t(i2c_master_bus_handle_t i2c_handle,
                                      const uint16_t dev_addr,
                                      esp_io_expander_handle_t *handle_ret)
{
    ESP_LOGI(TAG, "Creating PCA9557 through TCA9554-compatible driver at 0x%02x", dev_addr);
    return esp_io_expander_new_i2c_tca9554(i2c_handle, dev_addr, handle_ret);
}

esp_err_t lcd_panel_factory_entry_t(esp_lcd_panel_io_handle_t io,
                                    const esp_lcd_panel_dev_config_t *panel_dev_config,
                                    esp_lcd_panel_handle_t *ret_panel)
{
    esp_lcd_panel_dev_config_t cfg = {0};
    memcpy(&cfg, panel_dev_config, sizeof(cfg));
    return esp_lcd_new_panel_st7789(io, &cfg, ret_panel);
}

esp_err_t lcd_touch_factory_entry_t(esp_lcd_panel_io_handle_t io,
                                    const esp_lcd_touch_config_t *touch_dev_config,
                                    esp_lcd_touch_handle_t *ret_touch)
{
    esp_lcd_touch_config_t cfg = {0};
    memcpy(&cfg, touch_dev_config, sizeof(cfg));
    return esp_lcd_touch_new_i2c_ft5x06(io, &cfg, ret_touch);
}
