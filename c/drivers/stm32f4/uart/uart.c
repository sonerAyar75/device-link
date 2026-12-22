/** @file uart.c @brief Interrupt-driven USART driver (see uart.h). */
#include "uart.h"

#include "stm32f4xx_ll_usart.h"

bool uart_init(uart_t *u, USART_TypeDef *regs)
{
    u->regs = regs;
    u->errors.rx_dropped = u->errors.overrun = u->errors.framing = u->errors.noise = 0u;
    if (!ringbuf_init(&u->rx, u->rx_mem, sizeof u->rx_mem) || !ringbuf_init(&u->tx, u->tx_mem, sizeof u->tx_mem))
        return false;
    LL_USART_DisableIT_TXE(regs);
    (void)LL_USART_ReceiveData8(regs);            /* drop a byte that may be waiting from before */
    LL_USART_EnableIT_RXNE(regs);                 /* RXNEIE also raises the interrupt on overrun */
    LL_USART_EnableIT_ERROR(regs);
    return true;
}

bool uart_write(uart_t *u, const uint8_t *data, size_t len)
{
    if (len > ringbuf_free(&u->tx)) return false; /* all or nothing: never send half a frame */
    ringbuf_write(&u->tx, data, len);
    LL_USART_EnableIT_TXE(u->regs);               /* the interrupt fires at once if the data register is empty */
    return true;
}

size_t uart_read(uart_t *u, uint8_t *dst, size_t max) { return ringbuf_read(&u->rx, dst, max); }

size_t uart_tx_pending(const uart_t *u) { return ringbuf_count(&u->tx); }

void uart_irq_handler(uart_t *u)
{
    USART_TypeDef *r = u->regs;
    const uint32_t sr = r->SR;

    /* Receive. On F4, reading SR and then DR clears RXNE and the error flags (ORE, FE, NE). */
    if (sr & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE | USART_SR_NE)) {
        const uint8_t b = (uint8_t)r->DR;
        if (sr & USART_SR_ORE) u->errors.overrun++;
        if (sr & USART_SR_FE) u->errors.framing++;
        if (sr & USART_SR_NE) u->errors.noise++;
        if ((sr & USART_SR_RXNE) && !(sr & USART_SR_FE)) {
            if (!ringbuf_put(&u->rx, b)) u->errors.rx_dropped++;
        }
    }

    /* Transmit: one byte per TXE; when the buffer is empty, stop the interrupt. */
    if ((sr & USART_SR_TXE) && LL_USART_IsEnabledIT_TXE(r)) {
        uint8_t b;
        if (ringbuf_get(&u->tx, &b)) r->DR = b;
        else LL_USART_DisableIT_TXE(r);
    }
}
