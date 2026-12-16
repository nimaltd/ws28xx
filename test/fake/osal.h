/**
 * @file        osal.h
 * @brief       Host fake standing in for nimaltd/osal, so the tests see every pause.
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
 * @note        This file exists only so the library can be tested on a PC. It
 *              is not part of the shipped library: a real build uses osal.h
 *              from nimaltd/osal. ws28xx calls osal_pause() alone, which the
 *              tests implement and keep count of: a sleep to the next tick, as
 *              an RTOS has it, or nothing at all, as bare metal has it.
 */

#ifndef OSAL_H
#define OSAL_H

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Pause a loop that waits on hardware, so every other thread runs meanwhile.
 */
void osal_pause(void);

#ifdef __cplusplus
}
#endif

#endif /* OSAL_H */
