/**
 * @file uart.h
 * @brief Interrupt-driven USART driver for STM32F4 (LL based). Knows nothing about any protocol.
 *
 * Bytes received by the interrupt go into an RX ring buffer; uart_write() puts bytes into a TX ring buffer that
 * the TXE interrupt drains. Pins, baud rate and the NVIC line are configured by CubeMX (MX_USARTx_UART_Init);
 * uart_init() only attaches the buffers and enables the receive interrupt.
 *
 * Contexts: uart_write() and uart_read() from ONE thread context (the main loop); uart_irq_handler() from the
 * USARTx_IRQHandler only.
 */
#ifndef UART_H
#define UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ringbuf/ringbuf.h"
#include "stm32f4xx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup uart_stm32
 *  @{
 */

#ifndef UART_RX_BUFFER_SIZE
#define UART_RX_BUFFER_SIZE 256u   /**< power of two; ~22 ms of data at 115200 baud */
#endif
#ifndef UART_TX_BUFFER_SIZE
#define UART_TX_BUFFER_SIZE 512u   /**< power of two */
#endif

/** Error counters (diagnostics). */
typedef struct uart_errors_stm32 {
    volatile uint32_t rx_dropped;  /**< RX buffer full: byte lost */
    volatile uint32_t overrun;     /**< hardware overrun (the interrupt came too late) */
    volatile uint32_t framing;     /**< framing error (baud mismatch, line noise) */
    volatile uint32_t noise;       /**< noise detected on the line */
} uart_errors_t;

/** One USART instance. Allocate statically. */
typedef struct uart_stm32 {
    USART_TypeDef *regs;                  /**< the peripheral, for example USART2 */
    ringbuf_t rx;                         /**< received bytes: interrupt → main loop */
    ringbuf_t tx;                         /**< bytes to send: main loop → interrupt */
    uint8_t rx_mem[UART_RX_BUFFER_SIZE];  /**< storage of rx */
    uint8_t tx_mem[UART_TX_BUFFER_SIZE];  /**< storage of tx */
    uart_errors_t errors;                 /**< error counters */
} uart_t;

/**
 * Attaches the buffers and enables the RX interrupt. Call after MX_USARTx_UART_Init().
 * @param u     UART instance.
 * @param regs  The peripheral, e.g. USART2.
 * @return false if the buffer sizes are invalid.
 */
bool uart_init(uart_t *u, USART_TypeDef *regs);

/**
 * Queues bytes for sending (all or nothing) and starts the transmit interrupt.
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
 * Receives, sends and counts errors. Call from USARTx_IRQHandler.
 * @param u  UART instance.
 */
void uart_irq_handler(uart_t *u);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* UART_H */
