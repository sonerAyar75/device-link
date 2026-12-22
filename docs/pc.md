# PC guide

How to use a board from a .NET program. The board side is described in the [board guide](board.md).

Reference `DeviceLink.csproj`; it has no dependencies. Serial ports are in `DeviceLink.Serial.csproj`.

## 1. Connecting

```csharp
using DeviceLink.Client;
using DeviceLink.Serial;

var expected = new DeviceProgram("motor", Major: 1);

using var board = new ProtocolClient(new SerialPortTransport("COM5"));
try
{
    DeviceInfo info = await board.ConnectAsync(expected);
}
catch (DeviceMismatchException ex)
{
    // a board answered, but not the right one: ex.Mismatch is Protocol, Program, Version or Capabilities
}
catch (TimeoutException)
{
    // nobody answered
}
```

The check matters because the same command code means something else to every program. `new SerialTransportProvider().ListEndpoints()` lists the ports. Sending requests to unknown ports can disturb other devices, so filter them when you search for a board.

`ConnectAsync` keeps asking for the `ConnectWindow` of the options, because some boards restart when their port is opened. A program that waits for its board in its own way calls `Open()` once and then `IdentifyAsync(expected)` until it succeeds.

## 2. Requests

```csharp
byte[] reply = await board.RequestAsync(0x10, payload);
```

| Exception | Meaning |
|---|---|
| `DeviceNackException` | The board refused; `Code` is the error, `Error` its name when the protocol defines it |
| `TimeoutException` | No answer after all attempts. Whether the command ran is unknown |
| `IOException` | The port failed or was closed |
| `ArgumentException` | The payload is longer than the board accepts |

Let the parts of your program depend on `IDeviceClient`; they then work with any transport and in tests.

## 3. Timing

```csharp
var options = new ProtocolClientOptions(ReplyTimeout: TimeSpan.FromMilliseconds(200), Retries: 3, ConnectWindow: TimeSpan.FromSeconds(3));
using var board = new ProtocolClient(transport, options);
```

Without options these same values apply. `ReplyTimeout` has to be longer than the slowest handler of the board. Without a `ConnectWindow`, `ConnectAsync` makes one round of attempts only.

If the board uses the link watchdog, send something regularly, also when idle; `PingAsync()` is enough.

## 4. Events

```csharp
board.EventReceived += e => { if (e.Code == 0x10) queue.Post(e.Data); };
board.DeviceRestarted += () => { /* the board has forgotten everything */ };
board.Faulted += ex => { /* unplugged: dispose and connect again */ };
```

They come on the thread that received the bytes. Return quickly, switch to the UI thread before touching a window, and never wait for a request inside: its reply would arrive on the thread that is waiting.

`Traffic` reports every frame in both directions, which is handy for a log: `frame.ToHex()`.

## 5. Without a board

```csharp
var (host, end) = InMemoryTransport.CreatePair();
using var simulated = new SimulatedDevice(end, "motor", appMajor: 1, appMinor: 0, capabilities: 0)
    .Route(0x10, target => target.Length == 4 ? DeviceResult.Ok(target) : DeviceResult.Fail(ProtocolError.BadLength));
simulated.Start();

using var board = new ProtocolClient(host);
await board.ConnectAsync(expected);
simulated.DropNextReplies = 1;                   // the next reply gets lost on the way
await board.RequestAsync(0x10, new byte[4]);     // succeeds after a retry
Console.WriteLine(simulated.Executions(0x10));   // 1
```

## 6. Other cables

`StreamTransport` turns any `Stream` into a transport, for example a TCP connection. For everything else implement `IByteTransport`; what it has to keep to is written there and in [Architecture](architecture.md).
