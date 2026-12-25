# Architecture

## Layers

```
            Board (C99)                                     PC (.NET)

   the project's handlers                          the project's program
             │ comm_route_t                                 │ IDeviceClient
   ┌─────────▼──────────┐                         ┌─────────▼──────────┐
   │ comm: engine       │   requests, replies,    │ ProtocolClient     │
   │ comm: frames, CRC  │◄──────  events  ───────►│ FrameParser, CRC   │
   └─────────┬──────────┘                         └─────────┬──────────┘
             │ comm_io_t                                    │ IByteTransport
   ┌─────────▼──────────┐                         ┌─────────▼──────────┐
   │ adapter            │                         │ SerialPort-,       │
   │ (UART, USB)        │                         │ Stream-, InMemory- │
   └─────────┬──────────┘                         │ Transport          │
   ┌─────────▼──────────┐                         └────────────────────┘
   │ driver, USB stack  │        bytes, over any cable
   └────────────────────┘
```

Each side has one interface below the protocol and one above it. The engine defines `comm_io_t` and the client `IByteTransport`; drivers and ports adapt to them, never the other way round. That is why the protocol runs in tests without any hardware.

| Part | Knows | Does not know |
|---|---|---|
| Handlers of the project | what a command means | frames, retries, cables |
| Engine | the protocol | what a command means, any driver |
| Adapter | one driver and the engine | what a command means |
| Driver | the registers | that a protocol exists |
| `ProtocolClient` | requests, retries, events | what a command means, any port |
| Transport | how bytes travel | frames |

## The way of a request

1. `RequestAsync` waits for its turn, takes the next sequence number, encodes the frame and hands it to the transport.
2. On the board, an interrupt puts the bytes into a ring buffer. Nothing else happens there.
3. The main loop calls the poll function of the adapter, which passes the bytes to `comm_feed()`.
4. A complete frame with a correct CRC goes to the handler of its command. The handler returns a result and the reply data.
5. The engine sends ACK or NACK and keeps a copy of that reply.
6. No reply within the timeout: the client sends the same frame again. The board recognises it by its sequence number and CRC, and repeats the reply it kept without calling the handler.

## Why one request at a time

The board keeps exactly one reply. That is enough because the client never sends a new request before the last one is settled, and it keeps the RAM on the board small and fixed. Several callers on the PC may ask at the same time; the client queues them.

## Threads and interrupts

| Where | Runs in |
|---|---|
| `uart_*_isr`, `uart_irq_handler`, `comm_cdc_on_receive` | the interrupt |
| Everything else in C, including the handlers | the main loop, or one task of an RTOS |
| `RequestAsync` and the other methods of the client | any thread |
| Events of the client | the thread that received the bytes |

The ring buffer needs no lock because it has one writer and one reader, and each changes only its own index.

## Limits

- **At most once, until a restart.** The board forgets the reply it kept when it restarts. A request that was sent again across a restart can run once before and once after it. The event BOOT tells the PC that this may have happened.
- **Urgent messages may run twice.** They are repeated until confirmed and are not recognised as repeats. That keeps the reply for the open request untouched.
- **Events can get lost.** They are not acknowledged. Offer a command to read any state that must not be missed.
- **A failed request is an open question.** After a timeout the PC does not know whether the command ran. Read the state back before deciding.
- **Payloads are at most 250 bytes,** and less with small buffers, see the [board guide](board.md). Split larger data in the project's own commands.
- **No encryption and no authentication.** The CRC protects against noise, not against people. Over a network or a radio, use a transport that brings its own protection.

## Adding a transport

**On the board**, fill a `comm_io_t`: `write` queues one whole frame or refuses it, `millis` returns a millisecond counter. Pass received bytes to `comm_feed()` and call `comm_poll()` in the main loop. The two adapters in `c/adapters` are short and make good templates.

**On the PC**, implement `IByteTransport`, or wrap an existing `Stream` in `StreamTransport`. Add an `ITransportProvider` when the user should be able to choose among several endpoints.

The bytes must arrive in order. Everything else, such as pieces of any size, noise and losses, the protocol handles.

## Adding a chip

A UART driver with the functions `uart_write` and `uart_read` in a header named `uart.h` works with the existing adapter. Take one of the folders in `c/drivers` as a template. Its write function must take a whole frame or nothing.

Everything that knows a chip stays in `c/drivers/<family>`, so a new board never touches the engine or the adapters. What exists today:

| Board | Way to the PC | Drivers |
|---|---|---|
| Arduino Uno (ATmega328P), Mega (ATmega2560) | UART | `avr/uart`, `avr/tick` |
| Nucleo-F446RE | UART to the ST-LINK | `stm32f4/uart`, and `stm32f4/uart_port` without CubeMX |
| STM32F407 Discovery | its own USB connector | `stm32f4/usb_serial`, or the code of CubeMX |

A project compiles only the folders it needs.
