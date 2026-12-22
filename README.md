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

## Tests

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
dotnet test dotnet/DeviceLink.sln
```
