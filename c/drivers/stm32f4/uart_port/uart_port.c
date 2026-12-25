/** @file uart_port.c @brief Pins, clock, baud rate and interrupt of a USART (see uart_port.h). */
#include "uart_port.h"

/** @cond private */

static uart_t *on_usart1, *on_usart2;

static uint32_t bus_hz(uint32_t divider_bits) { return SystemCoreClock >> APBPrescTable[divider_bits]; }

static void use_pin(uint32_t pin)   /* of port A */
{
    const uint32_t usart = 7u, alternate = 2u, pull_up = 1u, fast = 2u;
    const uint32_t two = 2u * pin, four = 4u * (pin % 8u);
    GPIOA->AFR[pin / 8u] = (GPIOA->AFR[pin / 8u] & ~(15uL << four)) | usart << four;
    GPIOA->PUPDR = (GPIOA->PUPDR & ~(3uL << two)) | pull_up << two;   /* an open line is quiet */
    GPIOA->OSPEEDR = (GPIOA->OSPEEDR & ~(3uL << two)) | fast << two;
    GPIOA->MODER = (GPIOA->MODER & ~(3uL << two)) | alternate << two;
}

/** @endcond */

bool uart_port_open(uart_t *u, uart_port_t port, uint32_t baud)
{
    const bool first = port == UART_PORT_1;
    USART_TypeDef *regs = first ? USART1 : USART2;
    const IRQn_Type interrupt = first ? USART1_IRQn : USART2_IRQn;

    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    if (first) RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    else RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;                                               /* the clock needs a moment */
    use_pin(first ? 9u : 2u);
    use_pin(first ? 10u : 3u);

    const uint32_t hz = first ? bus_hz((RCC->CFGR & RCC_CFGR_PPRE2) >> RCC_CFGR_PPRE2_Pos)
                              : bus_hz((RCC->CFGR & RCC_CFGR_PPRE1) >> RCC_CFGR_PPRE1_Pos);
    regs->CR1 = 0u;
    regs->CR2 = 0u;
    regs->CR3 = 0u;
    regs->BRR = (hz + baud / 2u) / baud;
    regs->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;

    if (first) on_usart1 = u;
    else on_usart2 = u;
    if (!uart_init(u, regs)) return false;
    NVIC_SetPriority(interrupt, UART_PORT_IRQ_PRIORITY);
    NVIC_EnableIRQ(interrupt);
    return true;
}

/** @cond private */
void USART1_IRQHandler(void);
void USART2_IRQHandler(void);

void USART1_IRQHandler(void) { uart_irq_handler(on_usart1); }
void USART2_IRQHandler(void) { uart_irq_handler(on_usart2); }
/** @endcond */
