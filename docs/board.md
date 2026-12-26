# Board guide

How to put the link into a firmware. The PC side is described in the [PC guide](pc.md).

## 1. Which files

| Part | Files | Needed for |
|---|---|---|
| Engine | `c/comm/src/*.c`, include `c/comm/include` | always |
| Ring buffer | `c/ringbuf/src/ringbuf.c`, include `c/ringbuf/include` | both adapters |
| UART adapter | `c/adapters/comm_uart` | UART |
| UART driver | `c/drivers/stm32f4/uart` or `c/drivers/avr/uart` | UART |
| UART setup | `c/drivers/stm32f4/uart_port` | UART without CubeMX |
| Tick | `c/drivers/avr/tick` | AVR without another millisecond counter |
| USB adapter | `c/adapters/comm_cdc` | USB serial port |
| USB driver | `c/drivers/stm32f4/usb_serial` | USB serial port without CubeMX |

With CMake, link `device_link_comm` and, for USB, `device_link_cdc`. The UART parts need the headers of the chip, so add their files to the firmware target itself.

## 2. Settings

Define them for **every** file of the firmware, C and C++ alike: they set the size of the structures.

| Macro | Default | Meaning |
|---|---|---|
| `COMM_MAX_PAYLOAD` | 64 | Largest payload, 16 to 250. CMake: `DEVICE_LINK_MAX_PAYLOAD` |
| `COMM_INTERBYTE_TIMEOUT_MS` | 50 | A frame whose bytes stop coming is given up after this time; 0 = never. Bytes that wait in the receive buffer while the main loop is busy do not count as missing |
| `UART_RX_BUFFER_SIZE`, `UART_TX_BUFFER_SIZE` | 256, 512 (STM32F4); 128, 128 (AVR) | Powers of two |
| `RINGBUF_INDEX_T` | `uint16_t` | Must be `uint8_t` on AVR |

A frame is 7 bytes longer than its payload and must fit into the send buffer as a whole:

| Transport | Largest `COMM_MAX_PAYLOAD` |
|---|---|
| UART driver, AVR | 121 |
| USB adapter | 249 |
| UART driver, STM32F4 | 250 |

Reply data and event data are one byte shorter than the payload, because the code of the command or event comes first.

## 3. Commands

A handler checks the length, does its work and fills the reply:

```c
static uint8_t on_move(void *ctx, const comm_request_t *req, comm_reply_t *reply)
{
    motor_t *motor = ctx;
    if (req->len != 4u) return COMM_ERR_BAD_LENGTH;
    if (!motor_homed(motor)) return COMM_ERR_NOT_READY;
    comm_put_i32(reply->data, motor_move(motor, comm_get_i32(req->data)));
    reply->len = 4u;
    return COMM_OK;
}

static const comm_route_t routes[] = {
    { 0x10, on_move, &motor },
};

static const comm_config_t config = {
    .name = "motor",              /* the PC looks for exactly this name */
    .app_version_major = 1,       /* change it when an older PC program could misunderstand the board */
    .app_version_minor = 0,
    .link_timeout_ms = 500,       /* no valid frame for this long: the link is down */
    .on_link_change = on_link,    /* for example: stop the motor */
    .link_ctx = &motor,
};
```

- Commands are `0x10` to `0x7F`, errors of your own `0x40` to `0xFF`, events of your own `0x10` to `0xFF`.
- A handler must not block. The PC waits 200 ms by default. Start longer work, answer at once, and report the end with an event.
- Numbers are little-endian. Use the functions of `comm/bytes.h`; they work at any address.
- A handler is not called again for a repeated request, so it needs no protection against that.

## 4. Wiring: UART

STM32F4, with the UART configured by CubeMX:

```c
static uart_t uart;
static comm_t link;
static comm_uart_t adapter;

void USART2_IRQHandler(void) { uart_irq_handler(&uart); }

void link_start(void)
{
    uart_init(&uart, USART2);
    comm_uart_bind(&adapter, &uart, &link, HAL_GetTick);
    comm_init(&link, &adapter.io, &config, routes, sizeof routes / sizeof routes[0]);
    comm_announce_boot(&link);
}

void link_poll(void) { comm_uart_poll(&adapter); }     /* in every turn of the main loop */
```

Without CubeMX, `uart_port_open()` also sets up pins, clock, baud rate and interrupt. It brings the handlers of USART1 and USART2, so leave out your own:

```c
comm_uart_bind(&adapter, &uart, &link, millis);
comm_init(&link, &adapter.io, &config, routes, sizeof routes / sizeof routes[0]);
uart_port_open(&uart, UART_PORT_2, 115200u);           /* the ST-LINK of a Nucleo-64 */
```

ATmega2560; on the ATmega328P the interrupts are `USART_RX_vect` and `USART_UDRE_vect`:

```c
ISR(USART0_RX_vect) { uart_rx_isr(&uart); }
ISR(USART0_UDRE_vect) { uart_udre_isr(&uart); }

void link_start(void)
{
    tick_init();                                       /* takes Timer0 */
    uart_init(&uart, 115200UL);
    comm_uart_bind(&adapter, &uart, &link, tick_millis);
    comm_init(&link, &adapter.io, &config, routes, sizeof routes / sizeof routes[0]);
    sei();
    comm_announce_boot(&link);
}
```

## 5. Wiring: USB

The adapter reaches the USB stack through three functions: is a host connected, is a transfer still running, start a transfer. An example for ST's library is in `comm_cdc.h`. Bind the adapter before the USB stack starts:

```c
comm_cdc_bind(&adapter, &port, &link, HAL_GetTick);
comm_init(&link, &adapter.io, &config, routes, sizeof routes / sizeof routes[0]);
MX_USB_DEVICE_Init();
for (;;) comm_cdc_poll(&adapter);
```

Pass received bytes to `comm_cdc_on_receive()` in the receive callback. While no host is connected, frames are dropped and not kept.

Without CubeMX, `usb_serial.h` drives the USB connector of an STM32F4:

```c
static bool usb_connected(void *ctx) { (void)ctx; return usb_serial_connected(); }
static bool usb_busy(void *ctx) { (void)ctx; return usb_serial_busy(); }
static bool usb_send(void *ctx, const uint8_t *data, uint16_t len) { (void)ctx; return usb_serial_send(data, len); }
static void on_receive(const uint8_t *data, uint32_t len) { comm_cdc_on_receive(&adapter, data, len); }

static const cdc_port_t port = { NULL, usb_connected, usb_busy, usb_send };
static const usb_serial_config_t usb = { "Maker", "Product", on_receive };

comm_cdc_bind(&adapter, &port, &link, usb_serial_millis);
comm_init(&link, &adapter.io, &config, routes, sizeof routes / sizeof routes[0]);
usb_serial_begin(&usb, SystemCoreClock);
```

What it needs from ST's package is written in the header.

## 6. Events

```c
uint8_t data[4];
comm_put_i32(data, position);
comm_send_event(&link, 0x10, data, sizeof data);
```

Call it from the main loop, never from an interrupt. Events are not repeated when they get lost.

## 7. Urgent messages

For what cannot wait until the open request is settled, such as an emergency stop:

```c
static uint8_t on_urgent(void *ctx, uint8_t code, const uint8_t *data, uint8_t len)
{
    if (code != 0x10u) return COMM_ERR_UNKNOWN_CMD;
    motor_stop(ctx);
    return COMM_OK;
}
```

Set `.on_urgent` and `.urgent_ctx` in `comm_config_t`. The engine confirms by itself. The handler runs again for every repeat of the PC, so it must do no harm the second time. It runs in the main loop like every handler: a loop that is busy for 100 ms stops the motor 100 ms late.

## 8. When something does not work

`comm_stats()` and the counters of the drivers show where frames are lost:

| Counter | Likely reason |
|---|---|
| `crc_errors`, `framing` | baud rate, noise, a loose ground wire |
| `rx_dropped`, `overrun` | the main loop or an interrupt takes too long |
| `tx_dropped` | the send buffer is too small for the frames, or no USB host |
| `too_long` | the PC sends more than `COMM_MAX_PAYLOAD` |
| `duplicates` | replies get lost, or handlers are slower than the PC waits |
| `unknown_cmd` | the PC program and the firmware do not match |

Strange values or crashes after changing `COMM_MAX_PAYLOAD`: some files were compiled with the old value. Rebuild everything.
