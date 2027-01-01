/**
 * @file        test_ws28xx.c
 * @brief       Host unit tests for ws28xx, over a timer and DMA the tests make up.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 *
 * @note        Time is kept in ns, and every HAL_GetTick() takes a little of it.
 *              A frame takes a bit for each compare value, as long as the timer's
 *              prescaler and period make it at the clock the test gave, and one
 *              more for the timer to come round, and its DMA is busy until then.
 *              tearDown() fails a test where a frame started over one still
 *              going, with the counter running or the timer not loaded, or less
 *              than WS28XX_RESET_US after the last high of the one before.
 *              osal_pause() sleeps to the next ms, as an RTOS wakes at its next
 *              tick, or does nothing where a test says bare metal.
 *              The suite is built once for each setting it tries, see
 *              CMakeLists.txt.
 */

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <setjmp.h>
#include <stdbool.h>
#include <string.h>

#include "unity.h"
#include "ws28xx.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define COUNT               8U
#define CLOCK_MHZ           48U
#define RESET_NS            ((uint64_t)WS28XX_RESET_US * 1000U)
#define MS                  1000000ULL

/* The times ws28xx_config.h ships, which every chip's datasheet takes. */
#define SHIPPED_TIMES       ((WS28XX_BIT_NS == 1250U) && (WS28XX_ZERO_NS == 300U) && \
                             (WS28XX_ONE_NS == 700U) && (WS28XX_RESET_US == 280U))

/* Bytes after the memory a strip may use, which it must leave as they are. */
#define GUARD               16U
#define GUARD_BYTE          0xA5U

/* The frames whose start the model keeps. */
#define FRAMES              8U

/* More HAL_GetTick() than this is a hang: 10 s of time in the model. */
#define TICK_CALLS_MAX      10000000UL

/* The bytes the DMA of this build reads for each compare value. */
#if defined(STUB_FIFO)
#define DMA_BYTES           2U
#else
#define DMA_BYTES           1U
#endif

/* Every call that takes a pointer, each tried with a NULL. */
#define NULL_CALLS          8

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A frame the timer and DMA sent.
 */
typedef struct
{
    uint64_t      at;          /**< When it started.                          */
    uint64_t      dma_end;     /**< When its DMA is done.                     */
    uint64_t      high_end;    /**< When its last high ended, at for none.    */
    const uint8_t *data;       /**< What the DMA was given.                   */
    uint32_t      channel;     /**< The timer channel.                        */
    uint16_t      length;      /**< Compare values.                           */
    bool          all_zero;    /**< Nothing but zeros in it.                  */

} frame_t;

/*****************************************************************************************************/
/**
 * @brief What the timer should be set to for a clock, worked out apart from the library.
 */
typedef struct
{
    bool     ok;               /**< The clock does for a bit.                 */
    uint32_t divide;           /**< The prescaler, plus 1.                    */
    uint32_t period;           /**< Counts in a bit.                          */
    uint32_t zero;             /**< Counts of the high of a 0.                */
    uint32_t one;              /**< Counts of the high of a 1.                */

} timing_t;

/*
 * ****************************************************************************************************
 * Variables
 * ****************************************************************************************************
*/

static uint8_t           memory[WS28XX_SIZE(WS28XX_MAX) + GUARD];
static ws28xx_t          strip;
static TIM_TypeDef       tim;
static DMA_HandleTypeDef dma[4];

/* The timer, and what lies after its hdma[], which a channel out of range would
   take for a DMA. */
static struct
{
    TIM_HandleTypeDef timer;
    DMA_HandleTypeDef *beyond[16];

} board;

/* The model. */
static uint16_t          clock_mhz;
static uint64_t          now;
static uint64_t          step;
static uint32_t          tick_calls;
static bool              rtos;
static uint32_t          pauses;
static bool              irq_on;
static HAL_StatusTypeDef start_result;
static frame_t           frame[FRAMES];
static uint32_t          frames;
static frame_t           last;
static uint16_t          last_copy[65535];
static uint32_t          overlaps;
static uint32_t          counter_running;
static uint32_t          not_loaded;
static uint64_t          shortest_reset;
static DMA_HandleTypeDef *asked;

bool                     stub_tim_32b;

static jmp_buf           assert_jump;
static bool              assert_expected;

/*
 * ****************************************************************************************************
 * The HAL, for the library
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
uint32_t HAL_GetTick(void)
{
    tick_calls++;
    if (tick_calls > TICK_CALLS_MAX)
    {
        TEST_FAIL_MESSAGE("waits for ever");
    }

    now += step;
    return (uint32_t)(now / MS);
}

/*****************************************************************************************************/
void osal_pause(void)
{
    pauses++;
    if (rtos)
    {
        now = ((now / MS) + 1U) * MS;
    }
}

/*****************************************************************************************************/
HAL_DMA_StateTypeDef HAL_DMA_GetState(DMA_HandleTypeDef *hdma)
{
    HAL_DMA_StateTypeDef state = HAL_DMA_STATE_READY;

    asked = hdma;
    if ((frames > 0U) && (!irq_on || (now < last.dma_end)))
    {
        state = HAL_DMA_STATE_BUSY;
    }

    return state;
}

/*****************************************************************************************************/
/**
 * @brief One compare value, as the DMA of this build hands it to the timer.
 */
static uint16_t taken(const uint8_t *data, uint32_t i)
{
#if defined(STUB_FIFO)
    return (uint16_t)(data[2U * i] | ((uint32_t)data[(2U * i) + 1U] << 8));
#else
    return data[i];
#endif
}

/*****************************************************************************************************/
/**
 * @brief Set a DMA up right but for its widths, which are given in bytes.
 */
static void dma_widths(DMA_HandleTypeDef *hdma, uint32_t reads, uint32_t writes)
{
#if defined(STUB_GPDMA)
    static const uint32_t from[] = { [1] = DMA_SRC_DATAWIDTH_BYTE, [2] = DMA_SRC_DATAWIDTH_HALFWORD,
                                     [4] = DMA_SRC_DATAWIDTH_WORD };
    static const uint32_t to[]   = { [1] = DMA_DEST_DATAWIDTH_BYTE, [2] = DMA_DEST_DATAWIDTH_HALFWORD,
                                     [4] = DMA_DEST_DATAWIDTH_WORD };

    hdma->Mode               = DMA_NORMAL;
    hdma->Init.Direction     = DMA_MEMORY_TO_PERIPH;
    hdma->Init.SrcInc        = DMA_SINC_INCREMENTED;
    hdma->Init.SrcDataWidth  = from[reads];
    hdma->Init.DestDataWidth = to[writes];
#else
    static const uint32_t from[] = { [1] = DMA_MDATAALIGN_BYTE, [2] = DMA_MDATAALIGN_HALFWORD,
                                     [4] = DMA_MDATAALIGN_WORD };
    static const uint32_t to[]   = { [1] = DMA_PDATAALIGN_BYTE, [2] = DMA_PDATAALIGN_HALFWORD,
                                     [4] = DMA_PDATAALIGN_WORD };

    hdma->Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma->Init.MemInc              = DMA_MINC_ENABLE;
    hdma->Init.MemDataAlignment    = from[reads];
    hdma->Init.PeriphDataAlignment = to[writes];
#endif
}

/*****************************************************************************************************/
/**
 * @brief The time n bits take, in ns, at the clock and with the timer as it is set.
 */
static uint64_t bits_ns(uint64_t n)
{
    return (n * ((uint64_t)tim.ARR + 1U) * ((uint64_t)tim.PSC + 1U) * 1000U) / clock_mhz;
}

/*****************************************************************************************************/
HAL_StatusTypeDef HAL_TIM_PWM_Start_DMA(TIM_HandleTypeDef *htim_, uint32_t Channel,
                                        const uint32_t *pData, uint16_t Length)
{
    const uint8_t *data   = (const uint8_t *)pData;
    frame_t       f       = { 0 };
    uint32_t      first   = Length;
    uint32_t      after   = 0U;
    HAL_StatusTypeDef ret = start_result;

    TEST_ASSERT_EQUAL_PTR(&board.timer, htim_);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, (uint32_t)((uintptr_t)data % DMA_BYTES), "an odd address");

    if (HAL_DMA_GetState(board.timer.hdma[TIM_DMA_ID_CC1 + (Channel / 4U)]) != HAL_DMA_STATE_READY)
    {
        overlaps++;
        ret = HAL_BUSY;
    }
    else if (ret == HAL_OK)
    {
        if ((tim.CR1 & TIM_CR1_CEN) != 0U)
        {
            counter_running++;
        }

        /* Without the update, the timer would still count with what it had. */
        if (((tim.EGR & TIM_EGR_UG) == 0U) || (board.timer.Init.Period != tim.ARR))
        {
            not_loaded++;
        }

        for (uint32_t i = 0U; i < Length; i++)
        {
            last_copy[i] = taken(data, i);
            if (last_copy[i] != 0U)
            {
                first = (first == Length) ? i : first;
                after = i + 1U;
            }
        }

        /* The timer may be anywhere in its period, so a bit more for that. */
        f.at       = now;
        f.dma_end  = now + bits_ns((uint64_t)Length + 1U);
        f.high_end = (after == 0U) ? now : now + bits_ns((uint64_t)after + 1U);
        f.data     = data;
        f.channel  = Channel;
        f.length   = Length;
        f.all_zero = (after == 0U);

        /* The line is low from the last high of the one before to the first of this one. */
        if ((frames > 0U) && (after != 0U))
        {
            uint64_t low = (now + bits_ns(first)) - last.high_end;

            shortest_reset = (low < shortest_reset) ? low : shortest_reset;
        }

        if (frames < FRAMES)
        {
            frame[frames] = f;
        }
        frames++;
        last = f;
        tim.CR1 |= TIM_CR1_CEN;
    }
    else
    {
        /* Refused, as the test wants it. */
    }

    return ret;
}

/*****************************************************************************************************/
void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;

    if (assert_expected)
    {
        longjmp(assert_jump, 1);
    }

    UNITY_TEST_FAIL(line, "an assert_param() failed in the library");
}

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up the strip on channel 1 of the timer, at the clock of the test.
 */
static ws28xx_err_t init(uint16_t count)
{
    memset(&memory[WS28XX_SIZE(count)], GUARD_BYTE, GUARD);
    return ws28xx_init(&strip, &board.timer, clock_mhz, TIM_CHANNEL_1, memory, count);
}

/*****************************************************************************************************/
/**
 * @brief A count, to the nearest, with a half going up.
 */
static uint32_t nearest(double counts)
{
    return (uint32_t)(counts + 0.5);
}

/*****************************************************************************************************/
/**
 * @brief The timer for a clock, by the README: each time to the nearest count, the
 *        prescaler as small as keeps the high of a 1 in a byte, and a clock of 8 MHz
 *        or more, with the three times apart.
 */
static timing_t timing_for(uint32_t mhz)
{
    timing_t t = { 0 };

    t.divide = 1U;
    while (nearest(mhz * (double)WS28XX_ONE_NS / 1000.0 / t.divide) > 255U)
    {
        t.divide++;
    }

    t.period = nearest(mhz * (double)WS28XX_BIT_NS / 1000.0 / t.divide);
    t.zero   = nearest(mhz * (double)WS28XX_ZERO_NS / 1000.0 / t.divide);
    t.one    = nearest(mhz * (double)WS28XX_ONE_NS / 1000.0 / t.divide);
    t.ok     = ((mhz >= 8U) && (t.zero > 0U) && (t.one > t.zero) && (t.one < t.period));

    return t;
}

/*****************************************************************************************************/
/**
 * @brief One byte of an LED in the last frame, read back from its compare values.
 */
static uint8_t byte_sent(uint16_t led, uint8_t which)
{
    uint8_t  value = 0U;
    uint32_t at    = 2U + ((uint32_t)led * 24U) + ((uint32_t)which * 8U);

    for (uint32_t i = 0U; i < 8U; i++)
    {
        uint16_t pulse = last_copy[at + i];

        if ((pulse != strip.priv.zero) && (pulse != strip.priv.one))
        {
            TEST_FAIL_MESSAGE("a bit that is neither a 0 nor a 1");
        }
        value = (uint8_t)((value << 1) | ((pulse == strip.priv.one) ? 1U : 0U));
    }

    return value;
}

/*****************************************************************************************************/
/**
 * @brief Check an LED in the last frame: red, green and blue, in the order of this build.
 */
static void check_led(uint16_t led, uint8_t red, uint8_t green, uint8_t blue)
{
    static const char *const order[] = {
        [WS28XX_ORDER_GRB] = "GRB", [WS28XX_ORDER_RGB] = "RGB", [WS28XX_ORDER_BRG] = "BRG",
        [WS28XX_ORDER_BGR] = "BGR", [WS28XX_ORDER_RBG] = "RBG", [WS28XX_ORDER_GBR] = "GBR",
    };

    for (uint8_t i = 0U; i < 3U; i++)
    {
        char    colour = order[WS28XX_ORDER][i];
        uint8_t expect = (colour == 'R') ? red : ((colour == 'G') ? green : blue);

        TEST_ASSERT_EQUAL_HEX8(expect, byte_sent(led, i));
    }
}

/*****************************************************************************************************/
/**
 * @brief The zeros before and after the bits of the last frame.
 */
static void check_ends(void)
{
    TEST_ASSERT_EQUAL_HEX16(0U, last_copy[0]);
    TEST_ASSERT_EQUAL_HEX16(0U, last_copy[1]);
    TEST_ASSERT_EQUAL_HEX16(0U, last_copy[last.length - 2U]);
    TEST_ASSERT_EQUAL_HEX16(0U, last_copy[last.length - 1U]);
}

/*****************************************************************************************************/
/**
 * @brief The bytes after the memory of a strip of count LEDs are as they were.
 */
static void check_guard(uint16_t count)
{
    for (uint32_t i = 0U; i < GUARD; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(GUARD_BYTE, memory[WS28XX_SIZE(count) + i],
                                       "wrote past its memory");
    }
}

/*
 * ****************************************************************************************************
 * Unity
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
void setUp(void)
{
    memset(memory, 0x5A, sizeof(memory));
    memset(&strip, 0x5A, sizeof(strip));
    memset(&tim, 0, sizeof(tim));
    memset(frame, 0, sizeof(frame));
    memset(&last, 0, sizeof(last));

    /* What CubeMX left in the timer, which the library sets anew. */
    tim.PSC                  = 3U;
    tim.ARR                  = 999U;
    board.timer.Init.Period  = 999U;
    board.timer.Instance     = &tim;
    for (uint32_t i = 0U; i < 7U; i++)
    {
        board.timer.hdma[i] = &dma[0];
    }
    for (uint32_t i = 0U; i < 16U; i++)
    {
        board.beyond[i] = &dma[0];
    }
    for (uint32_t i = 0U; i < 4U; i++)
    {
        board.timer.hdma[TIM_DMA_ID_CC1 + i] = &dma[i];

        /* As the README says: half words on a DMA with a FIFO, a byte to a word on the others. */
        dma_widths(&dma[i], DMA_BYTES, (DMA_BYTES == 2U) ? 2U : 4U);
    }

    stub_tim_32b    = false;
    clock_mhz       = CLOCK_MHZ;
    now             = 1000U * MS;
    step            = 1000U;
    tick_calls      = 0U;
    rtos            = true;
    pauses          = 0U;
    irq_on          = true;
    start_result    = HAL_OK;
    frames          = 0U;
    overlaps        = 0U;
    counter_running = 0U;
    not_loaded      = 0U;
    shortest_reset  = UINT64_MAX;
    asked           = NULL;
    assert_expected = false;
}

/*****************************************************************************************************/
void tearDown(void)
{
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, overlaps, "a frame started over one still going");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, counter_running, "a frame started with the counter running");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, not_loaded, "a frame started before the timer was set");
    TEST_ASSERT_TRUE_MESSAGE(shortest_reset >= RESET_NS, "less than the reset between two frames");
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
static void test_init_holds_the_line_low_then_switches_every_led_off(void)
{
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));
    TEST_ASSERT_EQUAL_UINT32(2U, frames);

    /* A frame of zeros first, as long as a real one, which holds the line low. */
    TEST_ASSERT_TRUE(frame[0].all_zero);
    TEST_ASSERT_EQUAL_UINT16(COUNT * 24U + 4U, frame[0].length);
    TEST_ASSERT_EQUAL_UINT32(TIM_CHANNEL_1, frame[0].channel);

    /* Then black, after the reset. */
    TEST_ASSERT_TRUE(frame[1].at - frame[0].at >= RESET_NS);
    for (uint16_t led = 0U; led < COUNT; led++)
    {
        check_led(led, 0U, 0U, 0U);
    }
    check_ends();
    check_guard(COUNT);
}

/*****************************************************************************************************/
static void test_the_timer_for_every_clock(void)
{
    /* Every clock from none to 1 GHz, and the most the argument holds. */
    for (uint32_t mhz = 0U; mhz <= 1001U; mhz++)
    {
        uint16_t given = (mhz == 1001U) ? 65535U : (uint16_t)mhz;
        timing_t t     = timing_for(given);

        setUp();
        clock_mhz = given;
        TEST_ASSERT_EQUAL_MESSAGE(t.ok ? WS28XX_ERR_NONE : WS28XX_ERR_INVALID, init(1U),
                                  "a clock taken or refused against the README");
        if (!t.ok)
        {
            TEST_ASSERT_EQUAL_UINT32(0U, frames);
            TEST_ASSERT_EQUAL_UINT32(999U, tim.ARR);
            continue;
        }

        TEST_ASSERT_EQUAL_UINT32(t.divide - 1U, tim.PSC);
        TEST_ASSERT_EQUAL_UINT32(t.period - 1U, tim.ARR);
        TEST_ASSERT_EQUAL_UINT32(t.period - 1U, board.timer.Init.Period);
        TEST_ASSERT_EQUAL_UINT8(t.zero, strip.priv.zero);
        TEST_ASSERT_EQUAL_UINT8(t.one, strip.priv.one);

#if SHIPPED_TIMES
        /* Every chip's datasheet: 0.25 to 0.38 us for a 0, 0.65 to 0.75 us for a 1,
           and a bit within half a count of 125 ns of 1.25 us. No prescaler up to
           364 MHz. */
        {
            uint32_t ps = t.divide * 1000000U / given;

            TEST_ASSERT_TRUE_MESSAGE((t.zero * ps >= 250000U) && (t.zero * ps <= 380000U),
                                     "the high of a 0 is out of every chip's range");
            TEST_ASSERT_TRUE_MESSAGE((t.one * ps >= 650000U) && (t.one * ps <= 750000U),
                                     "the high of a 1 is out of every chip's range");
            TEST_ASSERT_TRUE((t.period * ps >= 1187500U) && (t.period * ps <= 1312500U));
            TEST_ASSERT_TRUE((given > 364U) || (t.divide == 1U));
            TEST_ASSERT_TRUE(given >= 8U);
        }
#endif

        /* And they are what goes out. */
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0xFFFFFFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
        for (uint32_t i = 2U; i < 26U; i++)
        {
            TEST_ASSERT_EQUAL_UINT16(strip.priv.one, last_copy[i]);
        }
        tearDown();
    }
}

/*****************************************************************************************************/
static void test_bad_arguments_are_refused(void)
{
    const uint32_t channel[] = { 1U, 2U, 3U, 5U, 0x10U, TIM_CHANNEL_ALL };

    for (uint32_t i = 0U; i < sizeof(channel) / sizeof(channel[0]); i++)
    {
        TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID,
                          ws28xx_init(&strip, &board.timer, CLOCK_MHZ, channel[i], memory, COUNT));
    }

    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID,
                      ws28xx_init(&strip, &board.timer, CLOCK_MHZ, TIM_CHANNEL_1, memory, 0U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_init(&strip, &board.timer, CLOCK_MHZ, TIM_CHANNEL_1,
                                                      memory, WS28XX_MAX + 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, frames);

    /* Refused, it leaves the timer as it was. */
    TEST_ASSERT_EQUAL_UINT32(3U, tim.PSC);
    TEST_ASSERT_EQUAL_UINT32(999U, tim.ARR);

    /* A handle that is not set up is refused by every call. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_set(&strip, 0U, 0xFFFFFFU));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_fill(&strip, 0xFFFFFFU));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_brightness(&strip, 10U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_show(&strip));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_show_nb(&strip));
    TEST_ASSERT_EQUAL_UINT32(0U, frames);
}

/*****************************************************************************************************/
static void test_each_channel_has_its_own_dma(void)
{
    for (uint32_t k = 0U; k < 4U; k++)
    {
        setUp();
        for (uint32_t i = 0U; i < 4U; i++)
        {
            board.timer.hdma[TIM_DMA_ID_CC1 + i] = (i == k) ? &dma[k] : NULL;
        }

        for (uint32_t other = 0U; other < 4U; other++)
        {
            if (other != k)
            {
                TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_init(&strip, &board.timer, CLOCK_MHZ,
                                                                  other * 4U, memory, COUNT));
            }
        }

        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE,
                          ws28xx_init(&strip, &board.timer, CLOCK_MHZ, k * 4U, memory, COUNT));
        TEST_ASSERT_EQUAL_PTR(&dma[k], asked);
        TEST_ASSERT_EQUAL_UINT32(k * 4U, last.channel);
    }
}

/*****************************************************************************************************/
static void test_the_order(void)
{
    /* Red 255, green 128 and blue 0 go out as 255, 55 and 0, in the order of this build. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(3U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, 1U, WS28XX_RGB(255U, 128U, 0U)));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

    check_led(0U, 0U, 0U, 0U);
    check_led(1U, 255U, 55U, 0U);
    check_led(2U, 0U, 0U, 0U);
}

/*****************************************************************************************************/
static void test_the_curve_and_the_brightness(void)
{
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(1U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, 0U, 0x8001FFU));

    /* 128 looks half as bright as 255, and a dim 1 stays lit. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    check_led(0U, 55U, 1U, 255U);

    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_brightness(&strip, 0U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    check_led(0U, 0U, 0U, 0U);

    /* The lowest step still lights what is bright enough. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_brightness(&strip, 1U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    check_led(0U, 1U, 0U, 1U);

    /* Half the brightness looks half as bright: 255 goes out as 54. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_brightness(&strip, 127U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    check_led(0U, 11U, 0U, 54U);

    /* The colours kept their values. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_brightness(&strip, 255U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    check_led(0U, 55U, 1U, 255U);
    check_ends();
}

/*****************************************************************************************************/
static void test_set_and_fill(void)
{
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));

    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0x0000FFU));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, COUNT - 1U, 0xFF0000U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_set(&strip, COUNT, 0x00FF00U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

    for (uint16_t led = 0U; led < COUNT - 1U; led++)
    {
        check_led(led, 0U, 0U, 255U);
    }
    check_led(COUNT - 1U, 255U, 0U, 0U);

    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    for (uint16_t led = 0U; led < COUNT; led++)
    {
        check_led(led, 0U, 0U, 0U);
    }
    check_ends();
    check_guard(COUNT);
}

/*****************************************************************************************************/
static void test_a_frame_going_out_keeps_what_it_has(void)
{
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, 0U, 0xFF0000U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, 0U, 0x0000FFU));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0x123456U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_brightness(&strip, 3U));
    for (uint32_t i = 0U; i < last.length; i++)
    {
        TEST_ASSERT_EQUAL_HEX16(last_copy[i], taken(last.data, i));
    }
}

/*****************************************************************************************************/
static void test_show_waits_for_the_frame_and_the_reset(void)
{
    /* Called again and again, at once and with time between. tearDown() checks
       that no frame started over the last one or before its reset was over. */
    const uint16_t count[] = { 1U, 30U, 100U, 1000U };
    const uint64_t took[]  = { 100U, 1000U, 50000U, 400000U };

    for (uint32_t i = 0U; i < (2U * sizeof(count) / sizeof(count[0])); i++)
    {
        for (uint32_t t = 0U; t < sizeof(took) / sizeof(took[0]); t++)
        {
            setUp();
            rtos = (i % 2U) == 0U;
            step = took[t];
            TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count[i / 2U]));

            for (uint32_t n = 0U; n < 5U; n++)
            {
                TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, 0U, 0xFFFFFFU));
                TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
                now += (n % 2U == 0U) ? 0U : (uint64_t)n * 37U * 1000U;
            }
            TEST_ASSERT_EQUAL_UINT32(7U, frames);
            tearDown();
        }
    }
}

/*****************************************************************************************************/
static void test_the_reset_at_any_point_of_a_ms(void)
{
    /* A frame that starts at any point of a ms, then one more at once. Its
       length goes over ms after ms, so the reset is cut as short as it gets.
       10 MHz makes the bit 1.3 us, 4 % longer than 1.25: a long frame is out
       later than the time a bit of WS28XX_BIT_NS gives it. 9 MHz makes it
       shorter. */
    const uint16_t clock[] = { CLOCK_MHZ, 10U, 9U };

    for (uint32_t c = 0U; c < sizeof(clock) / sizeof(clock[0]); c++)
    {
        /* A build whose times these clocks cannot keep apart has its own test of that. */
        if (!timing_for(clock[c]).ok)
        {
            continue;
        }

        for (uint16_t count = 1U; count <= 140U; count++)
        {
            for (uint64_t phase = 0U; phase < 2U * MS; phase += 50000U)
            {
                setUp();
                rtos      = (phase < MS);
                clock_mhz = clock[c];
                TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count));
                now = ((now / MS) + 1000U) * MS + (phase % MS);
                TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
                TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
                TEST_ASSERT_EQUAL_UINT32(4U, frames);
                tearDown();
            }
        }
    }
}

/*****************************************************************************************************/
static void test_a_long_strip_on_a_slow_clock(void)
{
    /* The whole counts make the bit 4 % long at 10 MHz: 3.3 ms over a frame of
       2730 LEDs, many times the reset. */
    clock_mhz = 10U;
    if (!timing_for(clock_mhz).ok)
    {
        TEST_IGNORE_MESSAGE("10 MHz cannot keep the times of this build apart");
    }
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(WS28XX_MAX));
    for (uint32_t n = 0U; n < 3U; n++)
    {
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, WS28XX_MAX - 1U, 0xFFFFFFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    }
    TEST_ASSERT_EQUAL_UINT32(5U, frames);
}

/*****************************************************************************************************/
static void test_how_long_show_waits(void)
{
    /* At most the frame, the reset and 2 ms. 3 ms for 30 LEDs, as its comment says. */
    const uint16_t count[] = { 1U, 23U, 30U, 63U, 96U, 300U, WS28XX_MAX };

    for (uint32_t i = 0U; i < sizeof(count) / sizeof(count[0]); i++)
    {
        uint64_t frame_ns;
        uint64_t called;

        setUp();
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count[i]));
        frame_ns = bits_ns((uint64_t)count[i] * 24U + 4U);
        called   = now;
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

        TEST_ASSERT_TRUE(last.at - frame[1].at <= frame_ns + RESET_NS + 2U * MS);
#if SHIPPED_TIMES
        if (count[i] == 30U)
        {
            TEST_ASSERT_TRUE(last.at - called <= 3U * MS);
        }
#endif

        /* Waiting, it pauses between two questions. */
        TEST_ASSERT_TRUE(pauses > 0U);

        /* After a long pause it does not wait at all. */
        now += 1000U * MS;
        called = now;
        pauses = 0U;
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
        TEST_ASSERT_TRUE(last.at - called <= 3U * step);
        TEST_ASSERT_EQUAL_UINT32(0U, pauses);
        check_guard(count[i]);
        tearDown();
    }
}

/*****************************************************************************************************/
static void test_show_nb_never_waits(void)
{
    /* A loop with other work, 10 us of it each turn, and a new colour each
       turn. Right after init() its frame and reset are not over yet. */
    uint32_t     busy = 0U;
    ws28xx_err_t err  = WS28XX_ERR_BUSY;

    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));
    pauses = 0U;

    while (err == WS28XX_ERR_BUSY)
    {
        uint64_t called = now;

        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE,
                          ws28xx_set(&strip, 0U, ((busy % 2U) == 0U) ? 0xFF0000U : 0x0000FFU));
        err = ws28xx_show_nb(&strip);
        TEST_ASSERT_TRUE_MESSAGE(now - called <= 3U * step, "ws28xx_show_nb() waited");
        if (err == WS28XX_ERR_BUSY)
        {
            TEST_ASSERT_EQUAL_UINT32(2U, frames);
            busy++;
            now += 10000U;
        }
    }

    /* It went out once ready, with the colour set last, and nothing paused. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, err);
    TEST_ASSERT_TRUE(busy > 10U);
    TEST_ASSERT_EQUAL_UINT32(3U, frames);
    TEST_ASSERT_EQUAL_UINT32(0U, pauses);
    check_led(0U, ((busy % 2U) == 0U) ? 255U : 0U, 0U, ((busy % 2U) == 0U) ? 0U : 255U);

    /* And at once the next one is not ready. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_BUSY, ws28xx_show_nb(&strip));
    TEST_ASSERT_EQUAL_UINT32(3U, frames);
}

/*****************************************************************************************************/
static void test_show_nb_and_a_dma_that_never_ends(void)
{
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));
    now = ((now / MS) + 1000U) * MS;

    /* A frame whose DMA never ends is busy at first, then an error after 4
       times its gap. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show_nb(&strip));
    irq_on = false;
    TEST_ASSERT_EQUAL(WS28XX_ERR_BUSY, ws28xx_show_nb(&strip));
    now += (uint64_t)strip.priv.gap * 4U * MS;
    TEST_ASSERT_EQUAL(WS28XX_ERR_BUSY, ws28xx_show_nb(&strip));
    now += 2U * MS;
    TEST_ASSERT_EQUAL(WS28XX_ERR_DMA, ws28xx_show_nb(&strip));

    /* With the interrupt back, it goes on. */
    irq_on = true;
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show_nb(&strip));
    TEST_ASSERT_EQUAL_UINT32(4U, frames);

    /* And the HAL refusing is said too. */
    now += 1000U * MS;
    start_result = HAL_ERROR;
    TEST_ASSERT_EQUAL(WS28XX_ERR_HAL, ws28xx_show_nb(&strip));
    start_result = HAL_OK;
}

/*****************************************************************************************************/
static void test_no_dma_interrupt_is_an_error(void)
{
    uint64_t called = now;

    /* The first frame never ends, and init() says so in bounded time. */
    irq_on = false;
    TEST_ASSERT_EQUAL(WS28XX_ERR_DMA, init(COUNT));
    TEST_ASSERT_TRUE(now - called <= 10U * MS);

    called = now;
    TEST_ASSERT_EQUAL(WS28XX_ERR_DMA, ws28xx_show(&strip));
    TEST_ASSERT_TRUE(now - called <= 10U * MS);

    /* With the interrupt back, it goes on. */
    irq_on = true;
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
}

/*****************************************************************************************************/
static void test_the_hal_refusing(void)
{
    start_result = HAL_ERROR;
    TEST_ASSERT_EQUAL(WS28XX_ERR_HAL, init(COUNT));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_set(&strip, 0U, 0xFFFFFFU));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_show(&strip));

    start_result = HAL_OK;
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));
    start_result = HAL_ERROR;
    TEST_ASSERT_EQUAL(WS28XX_ERR_HAL, ws28xx_show(&strip));
    start_result = HAL_OK;
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
}

/*****************************************************************************************************/
static void test_the_counter_stands_still_for_the_start(void)
{
    /* Running as the user may have left it, with the setup not yet taken. */
    tim.CR1 = TIM_CR1_CEN;
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));
    TEST_ASSERT_TRUE((tim.CR1 & TIM_CR1_CEN) != 0U);

    /* tearDown() fails it, if the counter was running at the start. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
    TEST_ASSERT_EQUAL_UINT32(3U, frames);
}

/*****************************************************************************************************/
static void test_the_memory_ws28xx_size_gives_is_enough(void)
{
    const uint16_t count[] = { 1U, COUNT, 500U, WS28XX_MAX };
    const uint8_t  *end;

    for (uint32_t i = 0U; i < sizeof(count) / sizeof(count[0]); i++)
    {
        setUp();
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count[i]));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0xFFFFFFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, (uint16_t)(count[i] - 1U), 0xFFFFFFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

        /* What the DMA reads is the end of the memory, to the byte or the half word. */
        TEST_ASSERT_EQUAL_UINT16(count[i] * 24U + 4U, last.length);
        end = &last.data[last.length * DMA_BYTES];
        TEST_ASSERT_TRUE(end <= &memory[WS28XX_SIZE(count[i])]);
        TEST_ASSERT_TRUE((end + DMA_BYTES) > &memory[WS28XX_SIZE(count[i])]);
        TEST_ASSERT_TRUE(last.data >= &memory[count[i] * 3U]);
        check_ends();
        check_guard(count[i]);
        tearDown();
    }
}

/*****************************************************************************************************/
static void test_memory_at_any_address(void)
{
    /* Even and odd, with the bits after an even and an odd number of bytes. */
    for (uint32_t i = 0U; i < 4U; i++)
    {
        uint8_t  *start = &memory[i % 2U];
        uint16_t count  = (uint16_t)(COUNT + (i / 2U));

        setUp();
        memset(&start[WS28XX_SIZE(count)], GUARD_BYTE, GUARD - 1U);
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_init(&strip, &board.timer, CLOCK_MHZ, TIM_CHANNEL_1,
                                                       start, count));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0xFF00FFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, (uint16_t)(count - 1U), 0x00FF00U));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
        check_led(0U, 255U, 0U, 255U);
        check_led((uint16_t)(count - 2U), 255U, 0U, 255U);
        check_led((uint16_t)(count - 1U), 0U, 255U, 0U);
        check_ends();
        for (uint32_t k = 0U; k < (GUARD - 1U); k++)
        {
            TEST_ASSERT_EQUAL_HEX8(GUARD_BYTE, start[WS28XX_SIZE(count) + k]);
        }
        tearDown();
    }
}

/*****************************************************************************************************/
static void test_the_setup_of_the_dma(void)
{
    for (uint32_t i = 0U; i < 18U; i++)
    {
        uint32_t reads  = 1UL << (i % 3U);
        uint32_t writes = 1UL << ((i / 3U) % 3U);
        bool     ok;

        setUp();
        stub_tim_32b = (i >= 9U);
        dma_widths(&dma[0], reads, writes);

#if defined(STUB_FIFO)
        ok = (reads == 2U) && (writes == 2U) && !stub_tim_32b;
#else
        ok = (reads == 1U) && ((writes == 4U) || ((writes == 2U) && !stub_tim_32b));
#endif
        TEST_ASSERT_EQUAL(ok ? WS28XX_ERR_NONE : WS28XX_ERR_INVALID, init(COUNT));
        TEST_ASSERT_EQUAL_UINT32(ok ? 2U : 0U, frames);
        TEST_ASSERT_EQUAL_UINT32(ok ? 0U : 3U, tim.PSC);
    }

    /* The direction CubeMX starts with. */
    setUp();
    dma[0].Init.Direction = DMA_PERIPH_TO_MEMORY;
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, init(COUNT));

    /* An address that stands still, which would send the first value for ever. */
    setUp();
#if defined(STUB_GPDMA)
    dma[0].Init.SrcInc = DMA_SINC_FIXED;
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, init(COUNT));

    /* A linked list goes round, or has its widths elsewhere. */
    setUp();
    dma[0].Mode = DMA_LINKEDLIST_CIRCULAR;
#else
    dma[0].Init.MemInc = DMA_MINC_DISABLE;
#endif
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, init(COUNT));
}

/*****************************************************************************************************/
static void test_the_colour_macros(void)
{
    TEST_ASSERT_EQUAL_HEX32(0x010203U, WS28XX_RGB(1U, 2U, 3U));
    TEST_ASSERT_EQUAL_HEX32(0xFF00FFU, WS28XX_RGB(0x1FFU, 0x100U, 0xFFU));
    TEST_ASSERT_EQUAL_HEX32(0xF80000U, WS28XX_RGB565(0xF800U));
    TEST_ASSERT_EQUAL_HEX32(0x00FC00U, WS28XX_RGB565(0x07E0U));
    TEST_ASSERT_EQUAL_HEX32(0x0000F8U, WS28XX_RGB565(0x001FU));
    TEST_ASSERT_EQUAL_HEX32(0xF8FCF8U, WS28XX_RGB565(0xFFFFU));
}

/*****************************************************************************************************/
static void call_with_null(int which)
{
    switch (which)
    {
    case 0:
        (void)ws28xx_init(NULL, &board.timer, CLOCK_MHZ, TIM_CHANNEL_1, memory, COUNT);
        break;

    case 1:
        (void)ws28xx_init(&strip, NULL, CLOCK_MHZ, TIM_CHANNEL_1, memory, COUNT);
        break;

    case 2:
        (void)ws28xx_init(&strip, &board.timer, CLOCK_MHZ, TIM_CHANNEL_1, NULL, COUNT);
        break;

    case 3:
        (void)ws28xx_set(NULL, 0U, 0U);
        break;

    case 4:
        (void)ws28xx_fill(NULL, 0U);
        break;

    case 5:
        (void)ws28xx_brightness(NULL, 0U);
        break;

    case 6:
        (void)ws28xx_show_nb(NULL);
        break;

    default:
        (void)ws28xx_show(NULL);
        break;
    }
}

/*****************************************************************************************************/
static void test_a_null_is_stopped(void)
{
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(COUNT));
    assert_expected = true;

    for (volatile int i = 0; i < NULL_CALLS; i++)
    {
        if (setjmp(assert_jump) == 0)
        {
            call_with_null(i);
            TEST_FAIL_MESSAGE("a NULL went through");
        }
    }
}

/*****************************************************************************************************/
int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_init_holds_the_line_low_then_switches_every_led_off);
    RUN_TEST(test_the_timer_for_every_clock);
    RUN_TEST(test_bad_arguments_are_refused);
    RUN_TEST(test_each_channel_has_its_own_dma);
    RUN_TEST(test_the_order);
    RUN_TEST(test_the_curve_and_the_brightness);
    RUN_TEST(test_set_and_fill);
    RUN_TEST(test_a_frame_going_out_keeps_what_it_has);
    RUN_TEST(test_show_waits_for_the_frame_and_the_reset);
    RUN_TEST(test_the_reset_at_any_point_of_a_ms);
    RUN_TEST(test_a_long_strip_on_a_slow_clock);
    RUN_TEST(test_how_long_show_waits);
    RUN_TEST(test_show_nb_never_waits);
    RUN_TEST(test_show_nb_and_a_dma_that_never_ends);
    RUN_TEST(test_no_dma_interrupt_is_an_error);
    RUN_TEST(test_the_hal_refusing);
    RUN_TEST(test_the_counter_stands_still_for_the_start);
    RUN_TEST(test_the_memory_ws28xx_size_gives_is_enough);
    RUN_TEST(test_memory_at_any_address);
    RUN_TEST(test_the_setup_of_the_dma);
    RUN_TEST(test_the_colour_macros);
    RUN_TEST(test_a_null_is_stopped);

    return UNITY_END();
}
