# device-link

A small, reliable link between a microcontroller board and a PC. The board side is portable C99, the PC side is .NET 8. The library moves requests, replies and events; what they mean is up to each project.

- **Reliable:** every frame carries a CRC. A lost request or reply is sent again, and a repeated request never runs twice, so a motor does not move twice because a reply got lost.
- **Small:** no heap, no blocking calls. The engine needs about 290 bytes of RAM with 64-byte payloads and runs on an ATmega2560 as well as on an STM32F4.
- **Independent of the cable:** UART and USB serial port are included; another transport needs one small adapter and no change to the protocol.
- **Safe to connect:** the PC checks the program, its version and its capabilities before the first command.
- **Testable without hardware:** a simulated board in C#, and tests of the C code that run on a PC.

## Contents

```
c/comm                        protocol engine: frames, CRC, ACK/NACK, duplicate suppression, events, watchdog
c/ringbuf                     lock-free ring buffer between an interrupt and the main loop
c/adapters/comm_uart          UART driver ↔ engine
c/adapters/comm_cdc           USB serial port ↔ engine; reaches the USB stack through a small port
c/drivers                     interrupt-driven UART for STM32F4 and AVR, USB serial port for STM32F4, 1 ms tick for AVR
dotnet/src/DeviceLink         client with retries, frames, transports, simulated board
dotnet/src/DeviceLink.Serial  serial ports, and finding those of a certain USB device
docs                          protocol, architecture and guides
```

| Document | For |
|---|---|
| [Board guide](docs/board.md) | Putting the link into a firmware |
| [PC guide](docs/pc.md) | Using a board from a .NET program |
| [Protocol](docs/protocol.md) | The bytes on the wire, with test vectors |
| [Architecture](docs/architecture.md) | How the parts depend on each other, and how to add a transport |
| [Changes](CHANGELOG.md) | What each version brought |
| [Contributing](CONTRIBUTING.md) | Building, testing, documentation, releases |

## A first look

A board that takes a position as command `0x10`:

```c
static uint8_t on_move(void *ctx, const comm_request_t *req, comm_reply_t *reply)
{
    (void)ctx;
    if (req->len != 4u) return COMM_ERR_BAD_LENGTH;
    comm_put_i32(reply->data, motor_move(comm_get_i32(req->data)));   /* reply: the accepted position */
    reply->len = 4u;
    return COMM_OK;
}

static const comm_route_t routes[] = { { 0x10, on_move, NULL } };
static const comm_config_t config = { .name = "motor", .app_version_major = 1 };
```

The PC that uses it:

```csharp
using var board = new ProtocolClient(new SerialPortTransport("COM5"));
await board.ConnectAsync(new DeviceProgram("motor", Major: 1));

var target = new byte[4];
BinaryPrimitives.WriteInt32LittleEndian(target, -1234);
byte[] accepted = await board.RequestAsync(0x10, target);
```

The guides show the rest: wiring the engine to a UART or USB, events, errors and tests.

## Adding it to a project

As a git submodule. The relative address works while the two repositories lie side by side, on a server or on a disk:

```
git submodule add ../device-link external/device-link
```

Git refuses submodules from a folder on the disk unless it is told otherwise: `git -c protocol.file.allow=always submodule add …`.

| Side | How |
|---|---|
| Board, CMake | `set(DEVICE_LINK_MAX_PAYLOAD 192)`, `add_subdirectory(external/device-link)`, link `device_link_comm` and `device_link_cdc` |
| Board, IDE project | Link the folders, add their include folders, define `COMM_MAX_PAYLOAD` for the whole project |
| PC | Reference `DeviceLink.csproj`, and `DeviceLink.Serial.csproj` for serial ports |

A project stays on the version it has until it takes a newer one:

```
cd external/device-link
git fetch --tags
git checkout v1.4.0
```

Then run the project's tests and commit the changed submodule.

## Tests

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
dotnet test dotnet/DeviceLink.sln
```

## License

MIT, see the file `LICENSE`. Drivers for STM32F4 use ST's LL library, the USB serial port also ST's HAL and USB device library. These come with their own licenses and are not part of this repository.
