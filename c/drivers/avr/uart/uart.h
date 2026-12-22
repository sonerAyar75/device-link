/**
 * @file uart.h
 * @brief Interrupt-driven USART0 driver for the ATmega328P and ATmega2560. Knows nothing about any protocol.
 *
 * Same API as c/drivers/stm32f4/uart, so the comm_uart adapter works unchanged on both MCUs.
 * Bytes received by the RX interrupt go into an RX ring buffer; uart_write() puts bytes into a TX ring buffer that
 * the UDRE (data register empty) interrupt drains.
 *
 * Contexts: uart_write() and uart_read() from the main loop only; uart_rx_isr() and uart_udre_isr() from the
 * board's RX and UDRE interrupts only. The vectors are USART_RX_vect and USART_UDRE_vect on the ATmega328P,
 * USART0_RX_vect and USART0_UDRE_vect on the ATmega2560.
 *
 * Build with RINGBUF_INDEX_T=uint8_t: on an 8-bit CPU a 16-bit index is not read in one instruction, so an
 * interrupt could see half an update. With 8-bit indices a buffer holds at most 128 bytes.
 */
#ifndef UART_H
#define UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ringbuf/ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup uart_avr
 *  @{
 */

#ifndef UART_RX_BUFFER_SIZE
#define UART_RX_BUFFER_SIZE 128u   /**< power of two, ≤ 128; ~11 ms of data at 115200 baud */
#endif
#ifndef UART_TX_BUFFER_SIZE
#define UART_TX_BUFFER_SIZE 128u   /**< power of two, ≤ 128; must hold the longest frame (7 + COMM_MAX_PAYLOAD) */
#endif

/** Error counters (diagnostics). Read them with interrupts off: a 32-bit read is not atomic on AVR. */
typedef struct uart_errors_avr {
    volatile uint32_t rx_dropped;  /**< RX buffer full: byte lost */
    volatile uint32_t overrun;     /**< DOR0: the interrupt came too late */
    volatile uint32_t framing;     /**< FE0: baud mismatch, line noise */
    volatile uint32_t parity;      /**< UPE0 (only with parity enabled; reported in the "noise" slot) */
} uart_errors_t;

/** The USART0 instance. Allocate statically. */
typedef struct uart_avr {
    ringbuf_t rx;                         /**< received bytes: interrupt → main loop */
    ringbuf_t tx;                         /**< bytes to send: main loop → interrupt */
    uint8_t rx_mem[UART_RX_BUFFER_SIZE];  /**< storage of rx */
    uint8_t tx_mem[UART_TX_BUFFER_SIZE];  /**< storage of tx */
    uart_errors_t errors;                 /**< error counters */
} uart_t;

/**
 * Configures USART0 as 8N1 at @p baud (double speed, U2X0) and enables the receive interrupt. Global interrupts
 * (sei) are the caller's business. Uses F_CPU.
 * @param u     UART instance.
 * @param baud  Baud rate, e.g. 115200.
 * @return false if the buffer sizes are invalid.
 */
bool uart_init(uart_t *u, uint32_t baud);

/**
 * Queues bytes for sending (all or nothing) and starts the UDRE interrupt.
 * @param u     UART instance.
 * @param data  Bytes to send; copied.
 * @param len   Number of bytes.
 * @return false if they do not fit into the TX buffer (nothing queued).
 */
bool uart_write(uart_t *u, const uint8_t *data, size_t len);

/**
 * Takes received bytes out of the RX buffer.
 * @param u    UART instance.
 * @param dst  Receives the bytes.
 * @param max  Size of @p dst.
 * @return Number of bytes copied; 0 when nothing is waiting.
 */
size_t uart_read(uart_t *u, uint8_t *dst, size_t max);

/**
 * How much is still waiting in the TX buffer.
 * @param u  UART instance.
 * @return Number of bytes.
 */
size_t uart_tx_pending(const uart_t *u);

/**
 * Stores the received byte. Call from the board's USART0 RX interrupt.
 * @param u  UART instance.
 */
void uart_rx_isr(uart_t *u);

/**
 * Sends the next byte, or disables its own interrupt when there is none. Call from the board's USART0 UDRE interrupt.
 * @param u  UART instance.
 */
void uart_udre_isr(uart_t *u);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* UART_H */
