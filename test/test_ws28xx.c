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
 *              A frame takes a bit of 1.25 us for each compare value, and one
 *              more for the timer to come round, and its DMA is busy until then.
 *              tearDown() fails a test where a frame started over one still
 *              going, with the counter running, or less than 280 us after the
 *              last high of the one before.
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
#define BIT_NS              1250U
#define RESET_NS            280000U
#define MS                  1000000ULL

/* Bytes after the memory a strip may use, which it must leave as they are. */
#define GUARD               16U
#define GUARD_BYTE          0xA5U

/* The frames whose start the model keeps. */
#define FRAMES              8U

/* More HAL_GetTick() than this is a hang: 10 s of time in the model. */
#define TICK_CALLS_MAX      10000000UL

/* Every call that takes a pointer, each tried with a NULL. */
#define NULL_CALLS          7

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
static uint64_t          now;
static uint64_t          step;
static uint32_t          tick_calls;
static bool              irq_on;
static HAL_StatusTypeDef start_result;
static frame_t           frame[FRAMES];
static uint32_t          frames;
static frame_t           last;
static uint8_t           last_copy[65535];
static uint32_t          overlaps;
static uint32_t          counter_running;
static uint64_t          shortest_reset;
static DMA_HandleTypeDef *asked;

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
HAL_StatusTypeDef HAL_TIM_PWM_Start_DMA(TIM_HandleTypeDef *htim_, uint32_t Channel, const uint32_t *pData,
                                        uint16_t Length)
{
    const uint8_t *data   = (const uint8_t *)pData;
    frame_t       f       = { 0 };
    uint32_t      first   = Length;
    uint32_t      after   = 0U;
    HAL_StatusTypeDef ret = start_result;

    TEST_ASSERT_EQUAL_PTR(&board.timer, htim_);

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

        for (uint32_t i = 0U; i < Length; i++)
        {
            if (data[i] != 0U)
            {
                first = (first == Length) ? i : first;
                after = i + 1U;
            }
        }

        /* The timer may be anywhere in its period, so a bit more for that. */
        f.at       = now;
        f.dma_end  = now + ((uint64_t)Length + 1U) * BIT_NS;
        f.high_end = (after == 0U) ? now : now + ((uint64_t)after + 1U) * BIT_NS;
        f.data     = data;
        f.channel  = Channel;
        f.length   = Length;
        f.all_zero = (after == 0U);

        /* The line is low from the last high of the one before to the first of this one. */
        if ((frames > 0U) && (after != 0U) && ((now + (uint64_t)first * BIT_NS) - last.high_end < shortest_reset))
        {
            shortest_reset = (now + (uint64_t)first * BIT_NS) - last.high_end;
        }

        if (frames < FRAMES)
        {
            frame[frames] = f;
        }
        frames++;
        last = f;
        memcpy(last_copy, data, Length);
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
 * @brief Set up the strip on channel 1 of a timer at 48 MHz, GRB, as the README has it.
 */
static ws28xx_err_t init(uint16_t count)
{
    memset(&memory[WS28XX_SIZE(count)], GUARD_BYTE, GUARD);
    return ws28xx_init(&strip, &board.timer, TIM_CHANNEL_1, WS28XX_ORDER_GRB, memory, count);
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
        uint8_t pulse = last_copy[at + i];

        if ((pulse != strip.zero) && (pulse != strip.one))
        {
            TEST_FAIL_MESSAGE("a bit that is neither a 0 nor a 1");
        }
        value = (uint8_t)((value << 1) | ((pulse == strip.one) ? 1U : 0U));
    }

    return value;
}

/*****************************************************************************************************/
/**
 * @brief Check the three bytes of an LED in the last frame, in the order they went out.
 */
static void check_led(uint16_t led, uint8_t first, uint8_t second, uint8_t third)
{
    TEST_ASSERT_EQUAL_HEX8(first, byte_sent(led, 0U));
    TEST_ASSERT_EQUAL_HEX8(second, byte_sent(led, 1U));
    TEST_ASSERT_EQUAL_HEX8(third, byte_sent(led, 2U));
}

/*****************************************************************************************************/
/**
 * @brief The zeros before and after the bits of the last frame.
 */
static void check_ends(void)
{
    TEST_ASSERT_EQUAL_HEX8(0U, last_copy[0]);
    TEST_ASSERT_EQUAL_HEX8(0U, last_copy[1]);
    TEST_ASSERT_EQUAL_HEX8(0U, last_copy[last.length - 2U]);
    TEST_ASSERT_EQUAL_HEX8(0U, last_copy[last.length - 1U]);
}

/*****************************************************************************************************/
/**
 * @brief The bytes after the memory of a strip of count LEDs are as they were.
 */
static void check_guard(uint16_t count)
{
    for (uint32_t i = 0U; i < GUARD; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(GUARD_BYTE, memory[WS28XX_SIZE(count) + i], "wrote past its memory");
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

    tim.ARR = 59U;
    board.timer.Instance = &tim;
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
    }

    now             = 1000U * MS;
    step            = 1000U;
    tick_calls      = 0U;
    irq_on          = true;
    start_result    = HAL_OK;
    frames          = 0U;
    overlaps        = 0U;
    counter_running = 0U;
    shortest_reset  = UINT64_MAX;
    asked           = NULL;
    assert_expected = false;
}

/*****************************************************************************************************/
void tearDown(void)
{
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, overlaps, "a frame started over one still going");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, counter_running, "a frame started with the counter running");
    TEST_ASSERT_TRUE_MESSAGE(shortest_reset >= RESET_NS, "less than 280 us of low between two frames");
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
static void test_the_high_times_fit_every_chip(void)
{
    /* Any timer clock, with the counter period the README gives for it. */
    for (uint32_t mhz = 8U; mhz <= 364U; mhz++)
    {
        setUp();
        tim.ARR = ((mhz * 125U) + 50U) / 100U - 1U;
        TEST_ASSERT_EQUAL_MESSAGE(WS28XX_ERR_NONE, init(1U), "a clock in range refused");

        /* 0.25 to 0.38 us for a 0, and 0.65 to 0.75 us for a 1. */
        TEST_ASSERT_TRUE_MESSAGE((strip.zero * 1000U >= 250U * mhz) && (strip.zero * 1000U <= 380U * mhz),
                                 "the high of a 0 is out of every chip's range");
        TEST_ASSERT_TRUE_MESSAGE((strip.one * 1000U >= 650U * mhz) && (strip.one * 1000U <= 750U * mhz),
                                 "the high of a 1 is out of every chip's range");
        TEST_ASSERT_TRUE(strip.one < tim.ARR + 1U);

        /* And they are what goes out. */
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0xFFFFFFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
        for (uint32_t i = 2U; i < 26U; i++)
        {
            TEST_ASSERT_EQUAL_UINT8(strip.one, last_copy[i]);
        }
        tearDown();
    }
}

/*****************************************************************************************************/
static void test_a_timer_period_out_of_range_is_refused(void)
{
    const uint32_t arr[] = { 8U, 9U, 455U, 456U, 0xFFFFFFFFU };
    const bool     ok[]  = { false, true, true, false, false };

    for (uint32_t i = 0U; i < sizeof(arr) / sizeof(arr[0]); i++)
    {
        setUp();
        tim.ARR = arr[i];
        TEST_ASSERT_EQUAL(ok[i] ? WS28XX_ERR_NONE : WS28XX_ERR_INVALID, init(COUNT));
        TEST_ASSERT_EQUAL_UINT32(ok[i] ? 2U : 0U, frames);
    }
}

/*****************************************************************************************************/
static void test_bad_arguments_are_refused(void)
{
    const uint32_t channel[] = { 1U, 2U, 3U, 5U, 0x10U, TIM_CHANNEL_ALL };

    for (uint32_t i = 0U; i < sizeof(channel) / sizeof(channel[0]); i++)
    {
        TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID,
                          ws28xx_init(&strip, &board.timer, channel[i], WS28XX_ORDER_GRB, memory, COUNT));
    }

    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID,
                      ws28xx_init(&strip, &board.timer, TIM_CHANNEL_1, (ws28xx_order_t)6, memory, COUNT));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_init(&strip, &board.timer, TIM_CHANNEL_1, WS28XX_ORDER_GRB, memory, 0U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID,
                      ws28xx_init(&strip, &board.timer, TIM_CHANNEL_1, WS28XX_ORDER_GRB, memory, WS28XX_MAX + 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, frames);

    /* A handle that is not set up is refused by every call. */
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_set(&strip, 0U, 0xFFFFFFU));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_fill(&strip, 0xFFFFFFU));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_brightness(&strip, 10U));
    TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID, ws28xx_show(&strip));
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
                TEST_ASSERT_EQUAL(WS28XX_ERR_INVALID,
                                  ws28xx_init(&strip, &board.timer, other * 4U, WS28XX_ORDER_GRB, memory, COUNT));
            }
        }

        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_init(&strip, &board.timer, k * 4U, WS28XX_ORDER_GRB, memory, COUNT));
        TEST_ASSERT_EQUAL_PTR(&dma[k], asked);
        TEST_ASSERT_EQUAL_UINT32(k * 4U, last.channel);
    }
}

/*****************************************************************************************************/
static void test_every_order(void)
{
    /* Red 255, green 128 and blue 0 go out as 255, 55 and 0, in the strip's order. */
    const uint8_t expect[6][3] = {
        [WS28XX_ORDER_GRB] = { 55U, 255U, 0U }, [WS28XX_ORDER_RGB] = { 255U, 55U, 0U },
        [WS28XX_ORDER_BRG] = { 0U, 255U, 55U }, [WS28XX_ORDER_BGR] = { 0U, 55U, 255U },
        [WS28XX_ORDER_RBG] = { 255U, 0U, 55U }, [WS28XX_ORDER_GBR] = { 55U, 0U, 255U },
    };

    for (uint32_t order = 0U; order < 6U; order++)
    {
        setUp();
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE,
                          ws28xx_init(&strip, &board.timer, TIM_CHANNEL_1, (ws28xx_order_t)order, memory, 3U));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, 1U, WS28XX_RGB(255U, 128U, 0U)));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

        check_led(0U, 0U, 0U, 0U);
        check_led(1U, expect[order][0], expect[order][1], expect[order][2]);
        check_led(2U, 0U, 0U, 0U);
        tearDown();
    }
}

/*****************************************************************************************************/
static void test_the_curve_and_the_brightness(void)
{
    TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_init(&strip, &board.timer, TIM_CHANNEL_1, WS28XX_ORDER_RGB, memory, 1U));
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
    check_led(COUNT - 1U, 0U, 255U, 0U);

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
    TEST_ASSERT_EQUAL_HEX8_ARRAY(last_copy, last.data, last.length);
}

/*****************************************************************************************************/
static void test_show_waits_for_the_frame_and_the_reset(void)
{
    /* Called again and again, at once and with time between. tearDown() checks
       that no frame started over the last one or before its reset was over. */
    const uint16_t count[] = { 1U, 30U, 100U, 1000U };
    const uint64_t took[]  = { 100U, 1000U, 50000U, 400000U };

    for (uint32_t i = 0U; i < sizeof(count) / sizeof(count[0]); i++)
    {
        for (uint32_t t = 0U; t < sizeof(took) / sizeof(took[0]); t++)
        {
            setUp();
            step = took[t];
            TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count[i]));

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
       length goes over ms after ms, so the reset is cut as short as it gets. */
    for (uint16_t count = 1U; count <= 140U; count++)
    {
        for (uint64_t phase = 0U; phase < MS; phase += 50000U)
        {
            setUp();
            TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count));
            now = ((now / MS) + 1000U) * MS + phase;
            TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
            TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
            TEST_ASSERT_EQUAL_UINT32(4U, frames);
            tearDown();
        }
    }
}

/*****************************************************************************************************/
static void test_how_long_show_waits(void)
{
    /* At most the frame, the reset and 2 ms. 3 ms for 30 LEDs, as its comment says. */
    const uint16_t count[] = { 1U, 23U, 30U, 63U, 96U, 300U, WS28XX_MAX };

    for (uint32_t i = 0U; i < sizeof(count) / sizeof(count[0]); i++)
    {
        uint64_t frame_ns = ((uint64_t)count[i] * 24U + 4U) * BIT_NS;
        uint64_t called;

        setUp();
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count[i]));
        called = now;
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

        TEST_ASSERT_TRUE(last.at - frame[1].at <= frame_ns + RESET_NS + 2U * MS);
        if (count[i] == 30U)
        {
            TEST_ASSERT_TRUE(last.at - called <= 3U * MS);
        }

        /* After a long pause it does not wait at all. */
        now += 1000U * MS;
        called = now;
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));
        TEST_ASSERT_TRUE(last.at - called <= 3U * step);
        check_guard(count[i]);
        tearDown();
    }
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

    for (uint32_t i = 0U; i < sizeof(count) / sizeof(count[0]); i++)
    {
        setUp();
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, init(count[i]));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_fill(&strip, 0xFFFFFFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_set(&strip, (uint16_t)(count[i] - 1U), 0xFFFFFFU));
        TEST_ASSERT_EQUAL(WS28XX_ERR_NONE, ws28xx_show(&strip));

        /* What the DMA reads is the end of the memory. */
        TEST_ASSERT_EQUAL_UINT16(count[i] * 24U + 4U, last.length);
        TEST_ASSERT_EQUAL_PTR(&memory[WS28XX_SIZE(count[i]) - last.length], last.data);
        check_ends();
        check_guard(count[i]);
        tearDown();
    }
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
        (void)ws28xx_init(NULL, &board.timer, TIM_CHANNEL_1, WS28XX_ORDER_GRB, memory, COUNT);
        break;

    case 1:
        (void)ws28xx_init(&strip, NULL, TIM_CHANNEL_1, WS28XX_ORDER_GRB, memory, COUNT);
        break;

    case 2:
        (void)ws28xx_init(&strip, &board.timer, TIM_CHANNEL_1, WS28XX_ORDER_GRB, NULL, COUNT);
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
    RUN_TEST(test_the_high_times_fit_every_chip);
    RUN_TEST(test_a_timer_period_out_of_range_is_refused);
    RUN_TEST(test_bad_arguments_are_refused);
    RUN_TEST(test_each_channel_has_its_own_dma);
    RUN_TEST(test_every_order);
    RUN_TEST(test_the_curve_and_the_brightness);
    RUN_TEST(test_set_and_fill);
    RUN_TEST(test_a_frame_going_out_keeps_what_it_has);
    RUN_TEST(test_show_waits_for_the_frame_and_the_reset);
    RUN_TEST(test_the_reset_at_any_point_of_a_ms);
    RUN_TEST(test_how_long_show_waits);
    RUN_TEST(test_no_dma_interrupt_is_an_error);
    RUN_TEST(test_the_hal_refusing);
    RUN_TEST(test_the_counter_stands_still_for_the_start);
    RUN_TEST(test_the_memory_ws28xx_size_gives_is_enough);
    RUN_TEST(test_the_colour_macros);
    RUN_TEST(test_a_null_is_stopped);

    return UNITY_END();
}
