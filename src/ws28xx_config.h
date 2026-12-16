/**
 * @file        ws28xx_config.h
 * @brief       Build time configuration for the ws28xx library.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 * @linkedin    https://www.linkedin.com/in/nimaltd
 * @youtube     https://www.youtube.com/@nimaltd
 * @instagram   https://instagram.com/github.nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 *
 * @note        Your settings go between the USER CODE markers. The installer
 *              replaces the rest of this file on every update and keeps what
 *              is between them, so a setting you changed is never lost.
 */

#ifndef WS28XX_CONFIG_H
#define WS28XX_CONFIG_H

/*
 * ****************************************************************************************************
 * Configuration
 * ****************************************************************************************************
*/

/* USER CODE BEGIN WS28XX_CONFIGURATION */

/* The order the strips take red, green and blue in, the same for every strip:
   WS28XX_ORDER_GRB for the WS2812, WS2812B, WS2813, WS2815 and SK6812, and
   WS28XX_ORDER_RGB for most WS2811. BRG, BGR, RBG and GBR are there too. */
#define WS28XX_ORDER            WS28XX_ORDER_GRB

/* A bit, and how long the line is high in it for a 0 and for a 1, in ns. These
   suit every chip above: the high of a 0 is 250 to 380 ns in all of them, and
   the high of a 1 is 650 to 750 ns. A WS2811 wired for its slow speed takes
   2500, 500 and 1200. */
#define WS28XX_BIT_NS           1250U
#define WS28XX_ZERO_NS          300U
#define WS28XX_ONE_NS           700U

/* The low after a frame that makes the LEDs take it, in us. 280 for the WS2812B
   of today, the WS2813 and the WS2815. The first WS2812 and the WS2811 take 50,
   which lets a short strip show more frames a second. */
#define WS28XX_RESET_US         280U

/* USER CODE END WS28XX_CONFIGURATION */

#endif /* WS28XX_CONFIG_H */
