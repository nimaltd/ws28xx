/**
 * @file        ws28xx.c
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

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "ws28xx.h"
#include <stdbool.h>
#include <string.h>

#include "osal.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* A frame is a compare value for each bit, with zeros before and after. A zero
   holds the line low for a whole bit, and the ones in front give the DMA time to
   catch up with the timer, as it starts. */
#define WS28XX_BITS             24U
#define WS28XX_LEAD             2U
#define WS28XX_TAIL             2U

/* The slowest timer clock: a count of 125 ns, so each time is within 63 ns of
   what ws28xx_config.h asks, which the chips allow either way. */
#define WS28XX_MHZ_MIN          8U

/* The most timer counts the high of a 1 may take, as the DMA hands the timer a
   byte. A faster clock is divided by the prescaler until it fits. */
#define WS28XX_HIGH_MAX         255U

/* A timer with a 32 bit compare register. The HAL of an L0 cannot tell, as it has none. */
#if defined(IS_TIM_32B_COUNTER_INSTANCE)
#define WS28XX_TIMER_32B(timer) IS_TIM_32B_COUNTER_INSTANCE(timer)
#else
#define WS28XX_TIMER_32B(timer) false
#endif

/* A frame still going after this many of its gaps has stopped for good. */
#define WS28XX_STUCK            4U

/*
 * ****************************************************************************************************
 * Variables
 * ****************************************************************************************************
*/

/* Where red, green and blue go among the three bytes of an LED, for each order.
   WS28XX_ORDER picks one row, at build time. */
static const uint8_t ws28xx_place[][3] = {
    [WS28XX_ORDER_GRB] = { 1U, 0U, 2U },
    [WS28XX_ORDER_RGB] = { 0U, 1U, 2U },
    [WS28XX_ORDER_BRG] = { 1U, 2U, 0U },
    [WS28XX_ORDER_BGR] = { 2U, 1U, 0U },
    [WS28XX_ORDER_RBG] = { 0U, 2U, 1U },
    [WS28XX_ORDER_GBR] = { 2U, 0U, 1U },
};

/* An LED gives light in step with its value, and the eye sees much more change at
   the low end. So 128 is made 55, which looks half as bright as 255. What is not
   0 stays at 1 or more, so a dim colour stays lit. */
static const uint8_t ws28xx_gamma[256] = {
      0U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,
      1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   1U,   2U,   2U,   2U,
      2U,   2U,   2U,   3U,   3U,   3U,   3U,   3U,   4U,   4U,   4U,   4U,   5U,   5U,   5U,   5U,
      6U,   6U,   6U,   7U,   7U,   7U,   8U,   8U,   8U,   9U,   9U,   9U,  10U,  10U,  11U,  11U,
     11U,  12U,  12U,  13U,  13U,  13U,  14U,  14U,  15U,  15U,  16U,  16U,  17U,  17U,  18U,  18U,
     19U,  19U,  20U,  21U,  21U,  22U,  22U,  23U,  23U,  24U,  25U,  25U,  26U,  27U,  27U,  28U,
     29U,  29U,  30U,  31U,  31U,  32U,  33U,  34U,  34U,  35U,  36U,  37U,  37U,  38U,  39U,  40U,
     40U,  41U,  42U,  43U,  44U,  45U,  46U,  46U,  47U,  48U,  49U,  50U,  51U,  52U,  53U,  54U,
     55U,  56U,  57U,  58U,  59U,  60U,  61U,  62U,  63U,  64U,  65U,  66U,  67U,  68U,  69U,  70U,
     71U,  72U,  73U,  74U,  76U,  77U,  78U,  79U,  80U,  81U,  83U,  84U,  85U,  86U,  88U,  89U,
     90U,  91U,  93U,  94U,  95U,  96U,  98U,  99U, 100U, 102U, 103U, 104U, 106U, 107U, 109U, 110U,
    111U, 113U, 114U, 116U, 117U, 119U, 120U, 121U, 123U, 124U, 126U, 128U, 129U, 131U, 132U, 134U,
    135U, 137U, 138U, 140U, 142U, 143U, 145U, 146U, 148U, 150U, 151U, 153U, 155U, 157U, 158U, 160U,
    162U, 163U, 165U, 167U, 169U, 170U, 172U, 174U, 176U, 178U, 179U, 181U, 183U, 185U, 187U, 189U,
    191U, 193U, 194U, 196U, 198U, 200U, 202U, 204U, 206U, 208U, 210U, 212U, 214U, 216U, 218U, 220U,
    222U, 224U, 227U, 229U, 231U, 233U, 235U, 237U, 239U, 241U, 244U, 246U, 248U, 250U, 252U, 255U,
};

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static uint32_t     ws28xx_counts(uint16_t mhz, uint32_t ns, uint32_t divide);
static bool         ws28xx_dma_ok(const DMA_HandleTypeDef *hdma, bool wide);
static void         ws28xx_put(ws28xx_t *handle, uint16_t index, uint32_t color);
static ws28xx_err_t ws28xx_ready(const ws28xx_t *handle);
static ws28xx_err_t ws28xx_start(ws28xx_t *handle, bool wait);
static void         ws28xx_encode(ws28xx_t *handle);
static ws28xx_err_t ws28xx_send(ws28xx_t *handle);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up a strip and switch every LED off, at full brightness.
 *
 * The timer runs in PWM mode and its channel has a DMA from memory to the timer,
 * see the README. Its prescaler and period are set here, from its clock, for a
 * bit of WS28XX_BIT_NS. The line is held low for the reset first, then a frame
 * of black goes out, so it takes a few ms.
 *
 * @param[out] handle   Handle to set up.
 * @param[in]  htim     The timer, from CubeMX.
 * @param[in]  mhz      The timer's clock in MHz: APB1 or APB2 Timer clocks in CubeMX, by its bus.
 * @param[in]  channel  TIM_CHANNEL_1 to TIM_CHANNEL_4, the one wired to the strip.
 * @param[in]  memory   WS28XX_SIZE(count) bytes, kept for as long as the strip is used.
 * @param[in]  count    LEDs on the strip, 1 to WS28XX_MAX.
 * @return WS28XX_ERR_NONE, or the WS28XX_ERR_ value that says what went wrong.
 */
ws28xx_err_t ws28xx_init(ws28xx_t *handle, TIM_HandleTypeDef *htim, uint16_t mhz, uint32_t channel,
                         uint8_t *memory, uint16_t count)
{
    ws28xx_err_t err    = WS28XX_ERR_INVALID;
    uint32_t     divide = 1U;
    uint32_t     period;
    uint32_t     zero;
    uint32_t     one;
    uint32_t     bit_ns;
    uint32_t     slots;

    assert_param(handle != NULL);
    assert_param(htim != NULL);
    assert_param(memory != NULL);

    /* No timer marks the handle as not set up, and every call refuses it. */
    handle->priv.htim = NULL;

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if ((mhz < WS28XX_MHZ_MIN) || (channel > TIM_CHANNEL_4) || ((channel % 4U) != 0U) ||
            (count == 0U) || (count > WS28XX_MAX))
        {
            break;
        }

        /* Each time in timer counts, to the nearest, with the clock divided as
           little as keeps the high of a 1 in a byte: 1 up to 364 MHz. */
        while (ws28xx_counts(mhz, WS28XX_ONE_NS, divide) > WS28XX_HIGH_MAX)
        {
            divide++;
        }
        period = ws28xx_counts(mhz, WS28XX_BIT_NS, divide);
        zero   = ws28xx_counts(mhz, WS28XX_ZERO_NS, divide);
        one    = ws28xx_counts(mhz, WS28XX_ONE_NS, divide);

        /* CubeMX links the DMA of each channel at its place in hdma[]. Times that
           come out the same in whole counts could not be told apart. */
        handle->priv.hdma = htim->hdma[TIM_DMA_ID_CC1 + (channel / 4U)];
        if (!ws28xx_dma_ok(handle->priv.hdma, WS28XX_TIMER_32B(htim->Instance)) || (zero == 0U) ||
            (one <= zero) || (one >= period))
        {
            break;
        }

        /* The update makes the timer take both at once, and starts its count over. */
        __HAL_TIM_SET_PRESCALER(htim, divide - 1U);
        __HAL_TIM_SET_AUTORELOAD(htim, period - 1U);
        htim->Instance->EGR = TIM_EGR_UG;

        /* A frame lasts its bits and the reset after them, rounded up to whole ms.
           The bit as the timer makes it, which the whole counts leave up to 4 %
           off WS28XX_BIT_NS, and a long frame by more than the reset. */
        bit_ns               = ((period * divide * 1000U) + (uint32_t)mhz - 1U) / (uint32_t)mhz;
        slots                = ((uint32_t)count * WS28XX_BITS) + WS28XX_LEAD + WS28XX_TAIL;
        handle->priv.gap     = ((slots * bit_ns / 1000U) + WS28XX_RESET_US + 999U) / 1000U;
        handle->priv.channel = channel;
        handle->priv.count   = count;
        handle->priv.level   = 255U;
        handle->priv.zero    = (uint8_t)zero;
        handle->priv.one     = (uint8_t)one;
        handle->priv.pixel   = memory;
        handle->priv.pulse   = &memory[(uint32_t)count * 3U];

        /* A DMA reads half words from an even address. */
        handle->priv.pulse += (uintptr_t)handle->priv.pulse % WS28XX_STEP;
        (void)memset(memory, 0, WS28XX_SIZE(count));

        /* A frame of zeros has no bit in it at all, and holds the line low. */
        handle->priv.htim = htim;
        err               = ws28xx_send(handle);
        if (err != WS28XX_ERR_NONE)
        {
            handle->priv.htim = NULL;
            break;
        }

        err = ws28xx_show(handle);
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give one LED a colour. The strip shows it with the next ws28xx_show().
 *
 * Any time, also while a frame goes out: that one has what it had.
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 * @param[in]     index   The LED, 0 for the first one, nearest the MCU.
 * @param[in]     color   0xRRGGBB, or WS28XX_RGB(red, green, blue).
 * @return WS28XX_ERR_NONE, or WS28XX_ERR_INVALID for no ws28xx_init() or an LED the strip has not.
 */
ws28xx_err_t ws28xx_set(ws28xx_t *handle, uint16_t index, uint32_t color)
{
    ws28xx_err_t err = WS28XX_ERR_INVALID;

    assert_param(handle != NULL);

    if ((handle->priv.htim != NULL) && (index < handle->priv.count))
    {
        ws28xx_put(handle, index, color);
        err = WS28XX_ERR_NONE;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give every LED the same colour. The strip shows it with the next ws28xx_show().
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 * @param[in]     color   0xRRGGBB, or 0 to switch them all off.
 * @return WS28XX_ERR_NONE, or WS28XX_ERR_INVALID for no ws28xx_init().
 */
ws28xx_err_t ws28xx_fill(ws28xx_t *handle, uint32_t color)
{
    ws28xx_err_t err = WS28XX_ERR_INVALID;

    assert_param(handle != NULL);

    if (handle->priv.htim != NULL)
    {
        for (uint16_t index = 0U; index < handle->priv.count; index++)
        {
            ws28xx_put(handle, index, color);
        }

        err = WS28XX_ERR_NONE;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Set the brightness of the whole strip, from the next ws28xx_show() on.
 *
 * The colours keep their values, so the brightness can go up again with nothing
 * lost. It goes by the eye: 128 looks half as bright as 255.
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 * @param[in]     level   0 for off to 255, where ws28xx_init() starts.
 * @return WS28XX_ERR_NONE, or WS28XX_ERR_INVALID for no ws28xx_init().
 */
ws28xx_err_t ws28xx_brightness(ws28xx_t *handle, uint8_t level)
{
    ws28xx_err_t err = WS28XX_ERR_INVALID;

    assert_param(handle != NULL);

    if (handle->priv.htim != NULL)
    {
        handle->priv.level = level;
        err                = WS28XX_ERR_NONE;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send the colours to the strip, and return while the DMA sends them.
 *
 * It waits first, but only while the last frame and the reset after it are not
 * over. As ws28xx_config.h ships, that is up to 3 ms for a strip of 30 LEDs, and
 * 1 ms more for each 33 after that. With an RTOS it sleeps meanwhile, so every
 * other thread runs: call it from a thread, once the RTOS has started.
 * Not from an interrupt, as the wait counts on HAL_GetTick().
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 * @return WS28XX_ERR_NONE, or the WS28XX_ERR_ value that says what went wrong.
 */
ws28xx_err_t ws28xx_show(ws28xx_t *handle)
{
    assert_param(handle != NULL);

    return ws28xx_start(handle, true);
}

/*****************************************************************************************************/
/**
 * @brief Send the colours to the strip if it is ready for them, and never wait.
 *
 * Ready is when the last frame and the reset after it are over. Then it sends
 * like ws28xx_show(), and if not it returns WS28XX_ERR_BUSY at once. For a loop
 * with more to do: call it again on the next turn, and the colours set
 * meanwhile go out then.
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 * @return WS28XX_ERR_NONE when the frame went out, WS28XX_ERR_BUSY when it is
 *         not time yet, or the WS28XX_ERR_ value that says what went wrong.
 */
ws28xx_err_t ws28xx_show_nb(ws28xx_t *handle)
{
    assert_param(handle != NULL);

    return ws28xx_start(handle, false);
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A time in timer counts, to the nearest.
 *
 * @param[in] mhz     The timer's clock in MHz, up to 65535.
 * @param[in] ns      The time, up to WS28XX_BIT_NS.
 * @param[in] divide  The prescaler, plus 1.
 * @return The counts.
 */
static uint32_t ws28xx_counts(uint16_t mhz, uint32_t ns, uint32_t divide)
{
    return (((uint32_t)mhz * ns) + (500U * divide)) / (1000U * divide);
}

/*****************************************************************************************************/
/**
 * @brief Say whether the DMA hands the timer each compare value as it is in memory.
 *
 * @param[in] hdma  The DMA CubeMX linked to the channel, or NULL.
 * @param[in] wide  The timer has 32 bits.
 * @return true when it does.
 */
static bool ws28xx_dma_ok(const DMA_HandleTypeDef *hdma, bool wide)
{
    bool ok = false;

    /* A half word written to a 32 bit register lands in both halves of it, and a byte
       in every one. So a 32 bit timer takes a word alone, and none takes a byte. */
    if (hdma != NULL)
    {
#if defined(DMA_CBR1_BNDT)
        /* The widths of a GPDMA with a linked list are not in Init, and a frame needs none. */
        ok = (hdma->Mode == DMA_NORMAL) && (hdma->Init.Direction == DMA_MEMORY_TO_PERIPH) &&
             (hdma->Init.SrcInc == DMA_SINC_INCREMENTED) &&
             (hdma->Init.SrcDataWidth == DMA_SRC_DATAWIDTH_BYTE) &&
             ((hdma->Init.DestDataWidth == DMA_DEST_DATAWIDTH_WORD) ||
              (!wide && (hdma->Init.DestDataWidth == DMA_DEST_DATAWIDTH_HALFWORD)));
#elif defined(DMA_FIFOMODE_ENABLE)
        /* This one moves a value as it is only when both widths are the same. */
        ok = !wide && (hdma->Init.Direction == DMA_MEMORY_TO_PERIPH) &&
             (hdma->Init.MemInc == DMA_MINC_ENABLE) &&
             (hdma->Init.PeriphDataAlignment == DMA_PDATAALIGN_HALFWORD) &&
             (hdma->Init.MemDataAlignment == DMA_MDATAALIGN_HALFWORD);
#else
        ok = (hdma->Init.Direction == DMA_MEMORY_TO_PERIPH) &&
             (hdma->Init.MemInc == DMA_MINC_ENABLE) &&
             (hdma->Init.MemDataAlignment == DMA_MDATAALIGN_BYTE) &&
             ((hdma->Init.PeriphDataAlignment == DMA_PDATAALIGN_WORD) ||
              (!wide && (hdma->Init.PeriphDataAlignment == DMA_PDATAALIGN_HALFWORD)));
#endif
    }

    return ok;
}

/*****************************************************************************************************/
/**
 * @brief Put a colour in the memory of one LED, in the order the strip takes it.
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 * @param[in]     index   An LED the strip has.
 * @param[in]     color   0xRRGGBB.
 */
static void ws28xx_put(ws28xx_t *handle, uint16_t index, uint32_t color)
{
    uint8_t       *pixel = &handle->priv.pixel[(uint32_t)index * 3U];
    const uint8_t *place = ws28xx_place[WS28XX_ORDER];

    pixel[place[0]] = (uint8_t)(color >> 16);
    pixel[place[1]] = (uint8_t)(color >> 8);
    pixel[place[2]] = (uint8_t)color;
}

/*****************************************************************************************************/
/**
 * @brief Ask once whether the last frame is out and the reset after it is over.
 *
 * The DMA says when it is done, from its interrupt. The time says when the
 * reset is over: the gap is the frame and the reset, and a whole ms more, as
 * HAL_GetTick() may count one just after the frame started.
 *
 * @param[in] handle  Handle from ws28xx_init().
 * @return WS28XX_ERR_NONE when a frame may go out, WS28XX_ERR_BUSY while not
 *         yet, or WS28XX_ERR_DMA for a DMA that never ended.
 */
static ws28xx_err_t ws28xx_ready(const ws28xx_t *handle)
{
    ws28xx_err_t err     = WS28XX_ERR_BUSY;
    uint32_t     elapsed = HAL_GetTick() - handle->priv.start;

    if (HAL_DMA_GetState(handle->priv.hdma) != HAL_DMA_STATE_READY)
    {
        if (elapsed > (handle->priv.gap * WS28XX_STUCK))
        {
            err = WS28XX_ERR_DMA;
        }
    }
    else if (elapsed > handle->priv.gap)
    {
        err = WS28XX_ERR_NONE;
    }
    else
    {
        /* The reset is not over yet. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send the colours once the last frame and the reset after it are over.
 *
 * With wait it asks until they are, and pauses through osal between two
 * questions: with an RTOS a tick's sleep, so every other thread runs, and
 * without one none, so the frame goes out the moment it may. Without wait it
 * asks once.
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 * @param[in]     wait    Wait for the last frame and the reset, or return at once.
 * @return WS28XX_ERR_NONE, or the WS28XX_ERR_ value that says what went wrong.
 */
static ws28xx_err_t ws28xx_start(ws28xx_t *handle, bool wait)
{
    ws28xx_err_t err = WS28XX_ERR_INVALID;

    if (handle->priv.htim != NULL)
    {
        err = ws28xx_ready(handle);
        while (wait && (err == WS28XX_ERR_BUSY))
        {
            osal_pause();
            err = ws28xx_ready(handle);
        }

        if (err == WS28XX_ERR_NONE)
        {
            ws28xx_encode(handle);
            err = ws28xx_send(handle);
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn the colours into a compare value for each bit, with the brightness and the curve.
 *
 * @param[in,out] handle  Handle from ws28xx_init().
 */
static void ws28xx_encode(ws28xx_t *handle)
{
    uint8_t  *pulse = &handle->priv.pulse[WS28XX_LEAD * WS28XX_STEP];
    uint32_t bytes  = (uint32_t)handle->priv.count * 3U;
    uint32_t scale  = (uint32_t)handle->priv.level + 1U;

    for (uint32_t i = 0U; i < bytes; i++)
    {
        /* The brightness before the curve, so its steps look even too. */
        uint8_t value = ws28xx_gamma[((uint32_t)handle->priv.pixel[i] * scale) >> 8];

        for (uint8_t bit = 0x80U; bit != 0U; bit = (uint8_t)(bit >> 1))
        {
            /* Of a half word this is the low byte. The high one stays 0. */
            *pulse = ((value & bit) != 0U) ? handle->priv.one : handle->priv.zero;
            pulse += WS28XX_STEP;
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Start the DMA on the frame in memory.
 *
 * @param[in,out] handle  Handle with a timer.
 * @return WS28XX_ERR_NONE, or WS28XX_ERR_HAL.
 */
static ws28xx_err_t ws28xx_send(ws28xx_t *handle)
{
    ws28xx_err_t err   = WS28XX_ERR_HAL;
    uint16_t     slots = (uint16_t)((handle->priv.count * WS28XX_BITS) + WS28XX_LEAD + WS28XX_TAIL);

    /* The counter stands still while the HAL sets the DMA up, and starts once all
       is ready. Running, an interrupt in the middle could let out a bit of the
       wrong length, issue #3 on GitHub. */
    handle->priv.htim->Instance->CR1 &= ~TIM_CR1_CEN;
    handle->priv.start = HAL_GetTick();

    /* The HAL wants the address as a uint32_t pointer. The DMA reads bytes or half words. */
    if (HAL_TIM_PWM_Start_DMA(handle->priv.htim, handle->priv.channel, (uint32_t *)handle->priv.pulse,
                              slots) == HAL_OK)
    {
        err = WS28XX_ERR_NONE;
    }

    return err;
}
