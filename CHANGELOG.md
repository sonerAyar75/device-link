# Changes

Versions are `MAJOR.MINOR.PATCH`. MAJOR changes when a project has to change its code or when the protocol's own major version changes. The protocol has a version of its own, see section 6 of [the protocol](docs/protocol.md).

## 1.4.1

- `c/comm`: a main loop that is busy for more than 50 ms no longer loses a request that was arriving at that moment. `comm_poll()` now gives up a frame whose bytes stop coming, not `comm_feed()`; an adapter calls it after passing on all received bytes, as those of the library do.

The protocol stays 1.1: PC programs need no update.

## 1.4.0

Parts that several projects had copied from each other. Nothing changes for a project that does not use them.

- `c/drivers/stm32f4/uart_port`: pins, clock, baud rate and interrupt of USART1 and USART2, for a firmware without CubeMX.
- `c/drivers/stm32f4/usb_serial`: the chip's own USB connector as a serial port, on ST's USB device library.
- `UsbTransportProvider`: lists only the ports with the USB identities that the project names. `WindowsUsbPortDirectory` finds them on Windows; for another system implement `IUsbPortDirectory`.

The protocol stays 1.1: boards need no update.

## 1.3.0

- Urgent messages for what cannot wait behind an open request, such as an emergency stop: `comm_config_t.on_urgent` on the board, `IUrgentChannel.SendUrgentAsync` on the PC.
- `SimulatedDevice.OnUrgent`, and `ProtocolMinor` to play an older board.
- `ProtocolClient` writes one frame at a time and never cancels a write halfway.

The protocol becomes 1.1. Old boards and old PC programs keep working; only urgent messages need 1.1 on both sides.

## 1.2.0

- `ProtocolClientOptions.BoardStart`: pauses for a board that is just starting. Without them the bootloader of an Arduino Mega takes the PINGs for an upload and the program never starts. Off unless set; `BoardStartTiming.Bootloader` has measured values.
- `ProtocolClient.WaitForBoardAsync`: the waiting of `ConnectAsync` for programs that open the port themselves.
- `ConnectWindow` may be `Timeout.InfiniteTimeSpan`.

The protocol stays 1.0: boards need no update.

## 1.1.1

Documentation and license only; no code changed.

- MIT license.
- Guides for the board and the PC, a description of the architecture, and a guide for contributors.
- API reference with Doxygen; gaps in it are reported as errors.
- The largest payload that fits each driver is documented: 121 bytes with the AVR driver, 249 with the USB adapter.

## 1.1.0

- `DeviceProgram`, `ConnectAsync(program)` and `IdentifyAsync(program)`: one check of protocol, program, version and capabilities.
- `ConnectAsync` throws `DeviceMismatchException` for another protocol; it is a `NotSupportedException`, as before.
- The headers of the UART drivers and of the AVR tick can be included from C++. A project that wrapped them in `extern "C"` may keep doing so.
- The UART adapter has tests.

The protocol stays 1.0: boards need no update.

## 1.0.0

- Protocol engine, ring buffer, USB and UART adapters, UART drivers for STM32F4 and AVR.
- .NET client, serial ports, simulated board.
- Protocol 1.0.
