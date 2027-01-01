/**
 * @file        main.h
 * @brief       Host stub standing in for the CubeMX generated main.h and the HAL.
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
 * @note        This file exists only so the library can be compiled and tested
 *              on a PC. It is not part of the shipped library, and it is never
 *              on the include path of a real STM32 build.
 */

#ifndef MAIN_H
#define MAIN_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define __IO                    volatile

/* As the HAL defines it with USE_FULL_ASSERT set, so the tests see a NULL
   argument stopped. The tests define assert_failed(). */
#define assert_param(expr)      ((expr) ? (void)0U : assert_failed((uint8_t *)__FILE__, __LINE__))

/* The values the HAL has. */
#define HAL_MAX_DELAY           0xFFFFFFFFU

#define TIM_CR1_CEN             (0x1UL << 0U)
#define TIM_EGR_UG              (0x1UL << 0U)

#define TIM_CHANNEL_1           0x00000000U
#define TIM_CHANNEL_2           0x00000004U
#define TIM_CHANNEL_3           0x00000008U
#define TIM_CHANNEL_4           0x0000000CU
#define TIM_CHANNEL_ALL         0x0000003CU

#define TIM_DMA_ID_CC1          ((uint16_t)0x0001)

/* TIM2 and TIM5 of most MCUs. The tests say whether theirs is one. */
#define IS_TIM_32B_COUNTER_INSTANCE(INSTANCE) (((INSTANCE) != NULL) && stub_tim_32b)

/* The three kinds of DMA the HAL has, and their widths. */
#if defined(STUB_GPDMA)
#define DMA_CBR1_BNDT               0xFFFFUL
#define DMA_NORMAL                  0x00U
#define DMA_LINKEDLIST_CIRCULAR     0x81U
#define DMA_SRC_DATAWIDTH_BYTE      0x00000000U
#define DMA_SRC_DATAWIDTH_HALFWORD  (0x1UL << 0U)
#define DMA_SRC_DATAWIDTH_WORD      (0x2UL << 0U)
#define DMA_DEST_DATAWIDTH_BYTE     0x00000000U
#define DMA_DEST_DATAWIDTH_HALFWORD (0x1UL << 16U)
#define DMA_DEST_DATAWIDTH_WORD     (0x2UL << 16U)
#define DMA_SINC_FIXED              0x00000000U
#define DMA_SINC_INCREMENTED        (0x1UL << 3U)
#define DMA_MEMORY_TO_PERIPH        (0x1UL << 10U)
#else
#define DMA_PDATAALIGN_BYTE         0x00000000U
#define DMA_PDATAALIGN_HALFWORD     (0x1UL << 8U)
#define DMA_PDATAALIGN_WORD         (0x2UL << 8U)
#define DMA_MDATAALIGN_BYTE         0x00000000U
#define DMA_MDATAALIGN_HALFWORD     (0x1UL << 10U)
#define DMA_MDATAALIGN_WORD         (0x2UL << 10U)
#define DMA_MINC_DISABLE            0x00000000U
#define DMA_MINC_ENABLE             (0x1UL << 7U)
#define DMA_MEMORY_TO_PERIPH        (0x1UL << 4U)
#endif
#define DMA_PERIPH_TO_MEMORY        0x00000000U
#if defined(STUB_FIFO)
#define DMA_FIFOMODE_ENABLE         (0x1UL << 2U)
#endif

/* As the HAL has them: the period goes into the handle as well. */
#define __HAL_TIM_SET_PRESCALER(__HANDLE__, __PRESC__) ((__HANDLE__)->Instance->PSC = (__PRESC__))
#define __HAL_TIM_SET_AUTORELOAD(__HANDLE__, __AUTORELOAD__)                                          \
    do                                                                                                \
    {                                                                                                 \
        (__HANDLE__)->Instance->ARR = (__AUTORELOAD__);                                               \
        (__HANDLE__)->Init.Period   = (__AUTORELOAD__);                                               \
    }                                                                                                 \
    while (0)

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What HAL functions return.
 */
typedef enum
{
    HAL_OK      = 0, /**< Done.    */
    HAL_ERROR   = 1, /**< Refused. */
    HAL_BUSY    = 2, /**< Busy.    */
    HAL_TIMEOUT = 3, /**< Late.    */

} HAL_StatusTypeDef;

/*****************************************************************************************************/
/**
 * @brief The states of a DMA, as far as the library looks.
 */
typedef enum
{
    HAL_DMA_STATE_RESET = 0, /**< Not set up.       */
    HAL_DMA_STATE_READY = 1, /**< Set up and idle.  */
    HAL_DMA_STATE_BUSY  = 2, /**< Moving data.      */

} HAL_DMA_StateTypeDef;

/*****************************************************************************************************/
/**
 * @brief The registers of a timer the library touches.
 */
typedef struct
{
    __IO uint32_t CR1; /**< Control, with the counter's enable.       */
    __IO uint32_t EGR; /**< Events: UG loads the prescaler and period. */
    __IO uint32_t PSC; /**< The prescaler, the clock's divider less 1. */
    __IO uint32_t ARR; /**< The period, less one.                     */

} TIM_TypeDef;

/*****************************************************************************************************/
/**
 * @brief A DMA's setup, as far as the library looks.
 */
typedef struct
{
    uint32_t Direction;           /**< To memory, or from it.       */
#if defined(STUB_GPDMA)
    uint32_t SrcInc;              /**< The address in memory moves. */
    uint32_t SrcDataWidth;        /**< The width it reads.          */
    uint32_t DestDataWidth;       /**< The width it writes.         */
#else
    uint32_t MemInc;              /**< The address in memory moves. */
    uint32_t PeriphDataAlignment; /**< The width it writes.         */
    uint32_t MemDataAlignment;    /**< The width it reads.          */
#endif

} DMA_InitTypeDef;

/*****************************************************************************************************/
/**
 * @brief A DMA. The tests know it by its address, and its state is in their model.
 */
typedef struct
{
    DMA_InitTypeDef Init; /**< Its setup.                */
#if defined(STUB_GPDMA)
    uint32_t        Mode; /**< Normal, or a linked list. */
#endif

} DMA_HandleTypeDef;

/*****************************************************************************************************/
/**
 * @brief What the HAL keeps of a timer's setup, as far as the library touches it.
 */
typedef struct
{
    uint32_t Period; /**< The period, less one. */

} TIM_Base_InitTypeDef;

/*****************************************************************************************************/
/**
 * @brief A timer, as CubeMX sets it up.
 */
typedef struct
{
    TIM_TypeDef          *Instance; /**< Its registers.                          */
    TIM_Base_InitTypeDef Init;      /**< Its setup.                              */
    DMA_HandleTypeDef    *hdma[7];  /**< The DMA linked to each of its requests. */

} TIM_HandleTypeDef;

/*
 * ****************************************************************************************************
 * Variables
 * ****************************************************************************************************
*/

/* The timer of the test has 32 bits. */
extern bool stub_tim_32b;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Where a failed assert_param lands. The tests define it.
 */
void assert_failed(uint8_t *file, uint32_t line);

/*****************************************************************************************************/
/**
 * @brief The ms since start up. In the model, every call takes a little time.
 */
uint32_t HAL_GetTick(void);

/*****************************************************************************************************/
/**
 * @brief Wait. osal calls it bare metal; ws28xx and its tests do not.
 */
void HAL_Delay(uint32_t Delay);

/*****************************************************************************************************/
/**
 * @brief Busy while a frame goes out, and ready after its interrupt.
 */
HAL_DMA_StateTypeDef HAL_DMA_GetState(DMA_HandleTypeDef *hdma);

/*****************************************************************************************************/
/**
 * @brief Start a frame, the way the HAL does: busy while the last one goes out.
 */
HAL_StatusTypeDef HAL_TIM_PWM_Start_DMA(TIM_HandleTypeDef *htim, uint32_t Channel, const uint32_t *pData,
                                        uint16_t Length);

/*****************************************************************************************************/
/**
 * @brief The exception running, 0 in thread mode. CMSIS core gives the real one; osal asks it.
 */
uint32_t __get_IPSR(void);

/*****************************************************************************************************/
/**
 * @brief PRIMASK, 1 while every interrupt is masked. osal's critical section reads it.
 */
uint32_t __get_PRIMASK(void);

/*****************************************************************************************************/
/**
 * @brief Set PRIMASK, as osal's critical section does on its way out.
 */
void __set_PRIMASK(uint32_t priMask);

/*****************************************************************************************************/
/**
 * @brief Mask every interrupt, as osal's critical section does on its way in.
 */
void __disable_irq(void);

#endif /* MAIN_H */
