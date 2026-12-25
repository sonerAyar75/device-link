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

The check matters because the same command code means something else to every program. `new SerialTransportProvider().ListEndpoints()` lists the ports. Sending requests to unknown ports can disturb other devices, so let only those through that belong to your boards:

```csharp
var ports = new UsbTransportProvider(new SerialTransportProvider(baud: 115200), new WindowsUsbPortDirectory(),
    "VID_0483&PID_5740",      // the chip's own USB connector, see usb_serial.h
    "VID_0483&PID_37");       // any ST-LINK
```

`WindowsUsbPortDirectory` works on Windows only. For another system implement `IUsbPortDirectory`.

**Let the user choose a port as well.** The filter is right for looking by itself, but it hides every board whose identity is not in the list: one behind a CH340 or FTDI adapter, a Bluetooth or RS-232 port, a new board. Offer all ports for a choice by hand, and use the filter only as long as nothing is chosen:

```csharp
public sealed class PortChoice(ITransportProvider likely, ITransportProvider all) : ITransportProvider
{
    public string? Chosen { get; set; }                                  // null: look for the board by itself
    public IReadOnlyList<string> Available => all.ListEndpoints();       // what the user can choose from
    public string Name => all.Name;

    public IReadOnlyList<string> ListEndpoints() => Chosen is null ? likely.ListEndpoints()
        : all.ListEndpoints().Where(port => port.Equals(Chosen, StringComparison.OrdinalIgnoreCase)).ToList();

    public IByteTransport Create(string endpoint) => all.Create(endpoint);
}

var all = new SerialTransportProvider(baud: 115200);
var choice = new PortChoice(new UsbTransportProvider(all, new WindowsUsbPortDirectory(), "VID_0483&PID_5740"), all);
```

Check the program with `ConnectAsync(expected)` on a chosen port too: the user can pick the wrong one. Reading the identities from a settings file lets a new board be added without a new version of the program.

`ConnectAsync` keeps asking for the `ConnectWindow` of the options, because some boards restart when their port is opened. A program that opens the port itself calls `Open()` once, then `WaitForBoardAsync()` and `IdentifyAsync(expected)`.

**Arduino Mega:** set `BoardStart`, see [Timing](#3-timing). Its bootloader takes any byte for the begin of an upload and then stays until the line is silent for 9 s. A PC that asks during the restart, and goes on asking, never reaches the program.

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

For a board with a serial bootloader:

```csharp
var options = ProtocolClientOptions.Default with { BoardStart = BoardStartTiming.Bootloader };
```

The PC then sends nothing for 1.5 s after opening the port, or until the board reports its start, and stays silent for 10 s after an unanswered attempt. Connecting to a board that does not restart takes 1.5 s longer; one whose bootloader was disturbed is reached after about 12 s. If the board is reset while requests are running, those requests can disturb the bootloader too: stop sending and connect again.

If the board uses the link watchdog, send something regularly, also when idle; `PingAsync()` is enough.

## 4. Events

```csharp
board.EventReceived += e => { if (e.Code == 0x10) queue.Post(e.Data); };
board.DeviceRestarted += () => { /* the board has forgotten everything */ };
board.Faulted += ex => { /* unplugged: dispose and connect again */ };
```

They come on the thread that received the bytes. Return quickly, switch to the UI thread before touching a window, and never wait for a request inside: its reply would arrive on the thread that is waiting.

`Traffic` reports every frame in both directions, which is handy for a log: `frame.ToHex()`.

## 5. Urgent messages

```csharp
await board.SendUrgentAsync(0x10);              // passes the requests that are waiting
```

It is repeated every 50 ms until the board confirms, for at most 2 s; `ProtocolClientOptions.Urgent` changes that. A board with a protocol before 1.1 does not know urgent messages: `NotSupportedException`. Send an ordinary request then. Parts of the program that need only this depend on `IUrgentChannel`.

It does not replace a switch that cuts the power.

## 6. Without a board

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

## 7. Other cables

`StreamTransport` turns any `Stream` into a transport, for example a TCP connection. For everything else implement `IByteTransport`; what it has to keep to is written there and in [Architecture](architecture.md).
