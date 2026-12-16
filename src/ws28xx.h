/**
 * @file        ws28xx.h
 * @brief       WS2811, WS2812, WS2812B, WS2813, WS2815 and SK6812 LED strips, by timer PWM and DMA.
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
 */

#ifndef WS28XX_H
#define WS28XX_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdint.h>

#include "main.h"
#include "ws28xx_version.h"

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/** The memory a strip of count LEDs needs, in bytes: 27 for each LED and 4 more. */
#define WS28XX_SIZE(count)      (((uint32_t)(count) * 27U) + 4U)

/** The most LEDs one strip can have. A DMA transfer has at most 65535 steps. */
#define WS28XX_MAX              2730U

/** A colour from red, green and blue, each 0 to 255. The same as 0xRRGGBB. */
#define WS28XX_RGB(red, green, blue)                                                                  \
    ((((uint32_t)(red) & 0xFFU) << 16) | (((uint32_t)(green) & 0xFFU) << 8) |                         \
     ((uint32_t)(blue) & 0xFFU))

/** A colour from RGB565, the 16 bit colours of small displays. */
#define WS28XX_RGB565(color)                                                                          \
    ((((uint32_t)(color) & 0xF800U) << 8) | (((uint32_t)(color) & 0x07E0U) << 5) |                    \
     (((uint32_t)(color) & 0x001FU) << 3))

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Error values returned by every function.
 */
typedef enum
{
    WS28XX_ERR_NONE    = 0, /**< Done.                                                          */
    WS28XX_ERR_INVALID = 1, /**< No ws28xx_init(), a value out of range, or a timer set up wrong. */
    WS28XX_ERR_HAL     = 2, /**< HAL_TIM_PWM_Start_DMA() refused.                               */
    WS28XX_ERR_DMA     = 3, /**< The last frame never ended: no DMA interrupt, or circular DMA. */

} ws28xx_err_t;

/*****************************************************************************************************/
/**
 * @brief The order a strip takes red, green and blue in.
 */
typedef enum
{
    WS28XX_ORDER_GRB = 0, /**< WS2812, WS2812B, WS2813, WS2815 and SK6812. */
    WS28XX_ORDER_RGB = 1, /**< Most WS2811.                                */
    WS28XX_ORDER_BRG = 2,
    WS28XX_ORDER_BGR = 3,
    WS28XX_ORDER_RBG = 4,
    WS28XX_ORDER_GBR = 5,

} ws28xx_order_t;

/*****************************************************************************************************/
/**
 * @brief One strip. Declare one for each and hand it to ws28xx_init().
 */
typedef struct
{
    TIM_HandleTypeDef *htim;    /**< The timer. NULL until ws28xx_init() works.               */
    DMA_HandleTypeDef *hdma;    /**< The DMA of its channel.                                  */
    uint8_t           *pixel;   /**< Three bytes for each LED, in the order they go out.      */
    uint8_t           *pulse;   /**< What the DMA puts in the compare register, one per bit.  */
    uint32_t          channel;  /**< TIM_CHANNEL_1 to TIM_CHANNEL_4.                          */
    uint32_t          start;    /**< HAL_GetTick() when the last frame went out.              */
    uint32_t          gap;      /**< The ms after it before the next may go: frame and reset. */
    uint16_t          count;    /**< LEDs.                                                    */
    uint8_t           zero;     /**< The high time of a 0, in timer counts.                   */
    uint8_t           one;      /**< The high time of a 1.                                    */
    uint8_t           order;    /**< A ws28xx_order_t.                                        */
    uint8_t           level;    /**< The brightness, 0 to 255.                                */

} ws28xx_t;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up a strip and switch every LED off, at full brightness. Takes a few ms.
 * @note  memory is WS28XX_SIZE(count) bytes of your own, kept for as long as the strip is used.
 */
ws28xx_err_t ws28xx_init(ws28xx_t *handle, TIM_HandleTypeDef *htim, uint32_t channel,
                         ws28xx_order_t order, uint8_t *memory, uint16_t count);

/*****************************************************************************************************/
/**
 * @brief Give one LED a colour, 0xRRGGBB. The strip shows it with the next ws28xx_show().
 */
ws28xx_err_t ws28xx_set(ws28xx_t *handle, uint16_t index, uint32_t color);

/*****************************************************************************************************/
/**
 * @brief Give every LED the same colour. 0 switches them all off.
 */
ws28xx_err_t ws28xx_fill(ws28xx_t *handle, uint32_t color);

/*****************************************************************************************************/
/**
 * @brief Set the brightness of the whole strip, 0 for off to 255, from the next ws28xx_show() on.
 */
ws28xx_err_t ws28xx_brightness(ws28xx_t *handle, uint8_t level);

/*****************************************************************************************************/
/**
 * @brief Send the colours to the strip. It returns while the DMA sends them.
 * @note  It waits first, only while the last frame is still going out. Not from an interrupt.
 */
ws28xx_err_t ws28xx_show(ws28xx_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* WS28XX_H */
