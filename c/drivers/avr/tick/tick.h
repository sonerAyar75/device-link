/**
 * @file tick.h
 * @brief 1 ms time base for the ATmega328P and ATmega2560 on Timer0 (the AVR counterpart of HAL_GetTick).
 *
 * Timer0 runs in CTC mode and raises a compare interrupt every millisecond. The counter is 32 bits wide, which
 * an 8-bit CPU reads in four steps: tick_millis() therefore reads it with interrupts off, so it never returns a
 * value that is half old, half new. It wraps after ~49 days; comm compares times by subtraction, which is wrap-safe.
 */
#ifndef TICK_H
#define TICK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup tick_avr
 *  @{
 */

/** Starts Timer0 (prescaler 64, 1 kHz). Uses F_CPU. Global interrupts (sei) are the caller's business. */
void tick_init(void);

/**
 * Milliseconds since tick_init(). Safe from the main loop and from interrupts.
 * @return The counter; wraps after about 49 days.
 */
uint32_t tick_millis(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* TICK_H */
