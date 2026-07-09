/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register LCD test CLI commands.
 *
 * Provides interactive commands for testing the LCD display:
 *   lcd fill <color>           Fill entire screen with color
 *   lcd pixel <x> <y> <color>  Draw a pixel
 *   lcd line <x1> <y1> <x2> <y2> <color>  Draw a line
 *   lcd rect <x1> <y1> <x2> <y2> <color>  Draw a rectangle outline
 *   lcd text <x> <y> <color> <text...>    Draw text
 *   lcd on / lcd off           Turn display on/off
 *   lcd info                    Show LCD info
 *   lcd release                 Release display back to emote
 *
 * Colors: red green blue white black yellow cyan magenta orange
 *         or hex 0xXXXX (RGB565)
 */
esp_err_t register_lcd_command(void);

#ifdef __cplusplus
}
#endif
