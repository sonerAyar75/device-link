# Changes

Versions are `MAJOR.MINOR.PATCH`. MAJOR changes when a project has to change its code or when the protocol's own major version changes. The protocol has a version of its own, see section 6 of [the protocol](docs/protocol.md).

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
