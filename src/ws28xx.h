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
#include "ws28xx_config.h"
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

/** The bytes each bit of an LED takes. The DMA of an F2, F4, F7 or H7, which has a FIFO,
    puts bytes together where the others widen them, so there a bit is a half word. */
#if defined(DMA_FIFOMODE_ENABLE)
#define WS28XX_STEP             2U
#else
#define WS28XX_STEP             1U
#endif

/** The memory a strip of count LEDs needs, in bytes: 27 for each LED and 4 more, or 51 and
    9 on an F2, F4, F7 or H7. One of the 9 is there to start the half words at an even place. */
#define WS28XX_SIZE(count)                                                                            \
    (((uint32_t)(count) * (3U + (24U * WS28XX_STEP))) + (5U * WS28XX_STEP) - 1U)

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

/* The orders WS28XX_ORDER in ws28xx_config.h can take: the colours as they go out. */
#define WS28XX_ORDER_GRB        0U  /**< WS2812, WS2812B, WS2813, WS2815 and SK6812. */
#define WS28XX_ORDER_RGB        1U  /**< Most WS2811.                                */
#define WS28XX_ORDER_BRG        2U
#define WS28XX_ORDER_BGR        3U
#define WS28XX_ORDER_RBG        4U
#define WS28XX_ORDER_GBR        5U

/*
 * ****************************************************************************************************
 * Configuration checks
 * ****************************************************************************************************
*/

/* Checked here and never in ws28xx_config.h. The part of that file between its
   USER CODE markers is the user's and survives every update, so a check in it
   could be edited away, and one added later would never reach it. */
#ifndef WS28XX_ORDER
#error "WS28XX_ORDER is not defined. Add it to ws28xx_config.h"
#elif WS28XX_ORDER > WS28XX_ORDER_GBR
#error "WS28XX_ORDER must be one of the WS28XX_ORDER_ values"
#endif

/* Up to 10 us, so a whole frame in ns still fits in 32 bits. */
#ifndef WS28XX_BIT_NS
#error "WS28XX_BIT_NS is not defined. Add it to ws28xx_config.h"
#elif (WS28XX_BIT_NS < 500U) || (WS28XX_BIT_NS > 10000U)
#error "WS28XX_BIT_NS must be 500 to 10000"
#endif

#if !defined(WS28XX_ZERO_NS) || !defined(WS28XX_ONE_NS)
#error "WS28XX_ZERO_NS or WS28XX_ONE_NS is not defined. Add them to ws28xx_config.h"
#elif (WS28XX_ZERO_NS == 0U) || (WS28XX_ZERO_NS >= WS28XX_ONE_NS) || (WS28XX_ONE_NS >= WS28XX_BIT_NS)
#error "WS28XX_ZERO_NS must be above 0 and below WS28XX_ONE_NS, and that below WS28XX_BIT_NS"
#endif

#ifndef WS28XX_RESET_US
#error "WS28XX_RESET_US is not defined. Add it to ws28xx_config.h"
#elif (WS28XX_RESET_US < 1U) || (WS28XX_RESET_US > 10000U)
#error "WS28XX_RESET_US must be 1 to 10000"
#endif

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
    WS28XX_ERR_INVALID = 1, /**< No ws28xx_init(), a value out of range, or a wrong DMA.    */
    WS28XX_ERR_HAL     = 2, /**< HAL_TIM_PWM_Start_DMA() refused.                               */
    WS28XX_ERR_DMA     = 3, /**< The last frame never ended: no DMA interrupt, or circular DMA. */
    WS28XX_ERR_BUSY    = 4, /**< From ws28xx_show_nb(): the last frame or its reset is not over. */

} ws28xx_err_t;

/*****************************************************************************************************/
/**
 * @brief What the library keeps for itself. Not yours to read or to change.
 */
typedef struct
{
    TIM_HandleTypeDef *htim;   /**< The timer. NULL until ws28xx_init() works.               */
    DMA_HandleTypeDef *hdma;   /**< The DMA of its channel.                                  */
    uint8_t           *pixel;  /**< Three bytes for each LED, in the order they go out.      */
    uint8_t           *pulse;  /**< What the DMA puts in the compare register, one per bit.  */
    uint32_t          channel; /**< TIM_CHANNEL_1 to TIM_CHANNEL_4.                          */
    uint32_t          start;   /**< HAL_GetTick() when the last frame went out.              */
    uint32_t          gap;     /**< The ms after it before the next may go: frame and reset. */
    uint16_t          count;   /**< LEDs.                                                    */
    uint8_t           zero;    /**< The high time of a 0, in timer counts.                   */
    uint8_t           one;     /**< The high time of a 1.                                    */
    uint8_t           level;   /**< The brightness, 0 to 255.                                */

} ws28xx_priv_t;

/*****************************************************************************************************/
/**
 * @brief One strip. Declare one for each and hand it to ws28xx_init().
 */
typedef struct
{
    ws28xx_priv_t priv; /**< The library's own. */

} ws28xx_t;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up a strip and switch every LED off, at full brightness. Takes a few ms.
 * @note  mhz is the timer's clock, as CubeMX's Clock Configuration shows it. memory is
 *        WS28XX_SIZE(count) bytes of your own, kept for as long as the strip is used.
 */
ws28xx_err_t ws28xx_init(ws28xx_t *handle, TIM_HandleTypeDef *htim, uint16_t mhz, uint32_t channel,
                         uint8_t *memory, uint16_t count);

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
 * @note  It waits first, only while the last frame and its reset are not over, and with an
 *        RTOS it sleeps meanwhile. Not from an interrupt.
 */
ws28xx_err_t ws28xx_show(ws28xx_t *handle);

/*****************************************************************************************************/
/**
 * @brief Send the colours if the last frame and its reset are over, else WS28XX_ERR_BUSY at once.
 */
ws28xx_err_t ws28xx_show_nb(ws28xx_t *handle);

#ifdef __cplusplus
}
#endif

#endif /* WS28XX_H */
