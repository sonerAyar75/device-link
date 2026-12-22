/** @file uart.c @brief Interrupt-driven USART0 driver for the ATmega328P and ATmega2560 (see uart.h). */
#include "uart.h"

#include <avr/io.h>

#ifndef F_CPU
#error "F_CPU must be defined (16000000UL on the Arduino Uno and the ATmega2560 Pro)"
#endif

bool uart_init(uart_t *u, uint32_t baud)
{
    u->errors.rx_dropped = u->errors.overrun = u->errors.framing = u->errors.parity = 0u;
    if (!ringbuf_init(&u->rx, u->rx_mem, sizeof u->rx_mem) || !ringbuf_init(&u->tx, u->tx_mem, sizeof u->tx_mem))
        return false;

    /* Double speed: UBRR = F_CPU / (8 · baud) − 1, rounded. 16 MHz / 115200 → 16 (+2.1 %), the same divisor the
       Uno's USB bridge and bootloader use, so both ends are off in the same direction. */
    const uint16_t ubrr = (uint16_t)((F_CPU + 4UL * baud) / (8UL * baud) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8);
    UBRR0L = (uint8_t)ubrr;
    UCSR0A = (uint8_t)(1u << U2X0);
    UCSR0C = (uint8_t)((1u << UCSZ01) | (1u << UCSZ00));                    /* 8 data bits, no parity, 1 stop */
    UCSR0B = (uint8_t)((1u << RXEN0) | (1u << TXEN0) | (1u << RXCIE0));    /* UDRIE0 is set by uart_write */
    return true;
}

bool uart_write(uart_t *u, const uint8_t *data, size_t len)
{
    if (len > ringbuf_free(&u->tx)) return false;  /* all or nothing: never send half a frame */
    ringbuf_write(&u->tx, data, len);
    UCSR0B |= (uint8_t)(1u << UDRIE0);             /* fires at once if the data register is empty */
    return true;
}

size_t uart_read(uart_t *u, uint8_t *dst, size_t max) { return ringbuf_read(&u->rx, dst, max); }

size_t uart_tx_pending(const uart_t *u) { return ringbuf_count(&u->tx); }

void uart_rx_isr(uart_t *u)
{
    const uint8_t status = UCSR0A;                 /* the error flags belong to the byte in UDR0: read them first */
    const uint8_t b = UDR0;
    if (status & (1u << DOR0)) u->errors.overrun++;
    if (status & (1u << UPE0)) u->errors.parity++;
    if (status & (1u << FE0)) {
        u->errors.framing++;
        return;                                    /* a broken byte is not passed on */
    }
    if (!ringbuf_put(&u->rx, b)) u->errors.rx_dropped++;
}

void uart_udre_isr(uart_t *u)
{
    uint8_t b;
    if (ringbuf_get(&u->tx, &b)) UDR0 = b;
    else UCSR0B &= (uint8_t)~(1u << UDRIE0);       /* nothing left: stop the interrupt */
}
