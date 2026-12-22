/** @file tick.c @brief Timer0 1 ms time base (see tick.h). */
#include "tick.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/atomic.h>

#ifndef F_CPU
#error "F_CPU must be defined (16000000UL on the Arduino Uno and the ATmega2560 Pro)"
#endif

#define TICK_PRESCALER 64UL   /**< Timer0 clock divider (CS01 | CS00) */
/** Compare value for 1 ms: 249 at 16 MHz. */
#define TICK_TOP ((F_CPU / TICK_PRESCALER / 1000UL) - 1UL)

#if TICK_TOP > 255
#error "Timer0 cannot reach 1 ms with prescaler 64 at this F_CPU"
#endif

static volatile uint32_t g_ms;   /**< milliseconds since tick_init() */

void tick_init(void)
{
    TCCR0A = (uint8_t)(1u << WGM01);                     /* CTC: count 0 … OCR0A */
    OCR0A = (uint8_t)TICK_TOP;
    TCCR0B = (uint8_t)((1u << CS01) | (1u << CS00));     /* clk / 64 */
    TIMSK0 = (uint8_t)(1u << OCIE0A);
}

uint32_t tick_millis(void)
{
    uint32_t t;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { t = g_ms; }
    return t;
}

/** Timer0 compare match, once per millisecond. */
ISR(TIMER0_COMPA_vect) { g_ms++; }
