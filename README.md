# device-link

The protocol between a small board and a PC, and the parts around it, for use in several projects. Portable C99 for the board, .NET 8 for the PC. No project's own commands live here.

```
docs/protocol.md            the protocol, with test vectors; both implementations check them
c/comm                      frames, CRC, ACK/NACK, duplicate suppression, events, watchdog
c/ringbuf                   lock-free ring buffer between an interrupt and the main loop
c/adapters/comm_cdc         USB serial port ↔ comm; reaches the USB stack through a small port
c/adapters/comm_uart        UART driver ↔ comm
c/drivers                   interrupt-driven UART for STM32F4 and AVR, 1 ms tick for AVR
dotnet/src/DeviceLink       codec, client with retries, transports, simulated device
dotnet/src/DeviceLink.Serial  serial ports
```

## Using it

Add it as a submodule. The relative address works while the two repositories lie side by side, on a disk or on a server:

```
git -c protocol.file.allow=always submodule add ../device-link external/device-link
```

- **Board, CMake:** `set(DEVICE_LINK_MAX_PAYLOAD 192)`, `add_subdirectory(external/device-link)`, link `device_link_comm` and `device_link_cdc`. The UART parts need the headers of a chip, so the firmware project compiles them.
- **Board, IDE project:** link the folders and add their include folders.
- **PC:** reference `DeviceLink.csproj` and `DeviceLink.Serial.csproj`.

All C headers can be included from C++ as they are.

The codes of the commands mean something else to every program, so the PC makes sure of the right one before its first command:

```csharp
static readonly DeviceProgram Lamp = new("lamp", Major: 2);

using var board = new ProtocolClient(new SerialPortTransport("COM5"));
await board.ConnectAsync(Lamp);     // DeviceMismatchException tells what does not fit
```

`IdentifyAsync` does the same on an open connection, for a program that waits for its board in its own way.

A project stays on the version it has until it takes a newer one:

```
cd external/device-link
git -c protocol.file.allow=always fetch --tags
git checkout v1.1.0
```

Then run the project's tests and commit the changed submodule.

## Versions

Tags are `vMAJOR.MINOR.PATCH`. MAJOR changes when a project has to change its code or when the protocol's own major version changes. The version of the protocol is separate; see section 6 of [docs/protocol.md](docs/protocol.md).

A part belongs here once a second project really uses it.

### 1.1.0

- `DeviceProgram`, `ConnectAsync(program)` and `IdentifyAsync(program)`: one check of protocol, program, version and capabilities.
- `ConnectAsync` throws `DeviceMismatchException` for another protocol; it is a `NotSupportedException`, as before.
- The headers of the UART drivers and of the AVR tick can be included from C++. A project that wrapped them in `extern "C"` may keep doing so.
- The UART adapter has tests.

The protocol stays 1.0: boards need no update.

## Tests

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
dotnet test dotnet/DeviceLink.sln
```
