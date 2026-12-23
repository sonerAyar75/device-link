using System.Buffers.Binary;
using System.Text;
using DeviceLink.Protocol;
using DeviceLink.Transport;

namespace DeviceLink.Simulation;

/// <summary>What a simulated command handler returns.</summary>
/// <param name="Error">0 = ACK, otherwise the NACK code.</param>
/// <param name="Data">ACK data (after the echoed command byte).</param>
public sealed record class DeviceResult(byte Error, byte[] Data)
{
    /// <summary>ACK with data.</summary>
    /// <param name="data">Reply data.</param>
    /// <returns>The result.</returns>
    public static DeviceResult Ok(params byte[] data) => new(0, data);

    /// <summary>NACK.</summary>
    /// <param name="error">Error code.</param>
    /// <returns>The result.</returns>
    public static DeviceResult Fail(ProtocolError error) => new((byte)error, []);
}

/// <summary>
/// The device side of the protocol in C# — the same rules as c/comm (system commands, routes, duplicate
/// suppression, events). Runs on one end of an <see cref="InMemoryTransport"/> pair: for tests, and for working on
/// the UI without the board. Fault injection lets tests lose replies on purpose.
/// </summary>
/// <example>
/// <code>
/// var (host, end) = InMemoryTransport.CreatePair();
/// using var board = new SimulatedDevice(end, "motor", appMajor: 1, appMinor: 0, capabilities: 0)
///     .Route(0x10, target =&gt; target.Length == 4 ? DeviceResult.Ok(target) : DeviceResult.Fail(ProtocolError.BadLength));
/// board.Start();
/// using var client = new ProtocolClient(host);
/// </code>
/// </example>
public sealed class SimulatedDevice : IDisposable
{
    private readonly IByteTransport _transport;
    private readonly FrameParser _parser;
    private readonly Dictionary<byte, Func<byte[], DeviceResult>> _routes = new();
    private readonly Dictionary<byte, int> _executions = new();
    private readonly object _lock = new();
    private Func<byte, byte[], byte>? _urgent;
    private byte[]? _lastReply;
    private byte _lastSeq;
    private ushort _lastCrc;

    /// <summary>Creates a device on its end of a transport (opened by <see cref="Start"/>).</summary>
    /// <param name="transport">Device end.</param>
    /// <param name="name">GET_NAME answer.</param>
    /// <param name="appMajor">Application major version.</param>
    /// <param name="appMinor">Application minor version.</param>
    /// <param name="capabilities">Capability bits.</param>
    /// <param name="maxPayload">Largest LEN accepted.</param>
    public SimulatedDevice(IByteTransport transport, string name, byte appMajor, byte appMinor, uint capabilities, byte maxPayload = 64)
    {
        _transport = transport;
        Name = name;
        AppMajor = appMajor;
        AppMinor = appMinor;
        Capabilities = capabilities;
        MaxPayload = maxPayload;
        _parser = new FrameParser(maxPayload);
        _transport.BytesReceived += OnBytes;
    }

    /// <summary>GET_NAME answer.</summary>
    public string Name { get; }

    /// <summary>Application version.</summary>
    public byte AppMajor { get; }

    /// <summary>Application version.</summary>
    public byte AppMinor { get; }

    /// <summary>Capability bits.</summary>
    public uint Capabilities { get; }

    /// <summary>Largest LEN accepted.</summary>
    public byte MaxPayload { get; }

    /// <summary>Protocol minor version; 0 plays a board from before the urgent messages.</summary>
    public byte ProtocolMinor { get; init; } = Wire.VersionMinor;

    /// <summary>Fault injection: the next N replies are computed (and cached) but not sent.</summary>
    public int DropNextReplies { get; set; }

    /// <summary>Retransmissions answered from the cache.</summary>
    public int Duplicates { get; private set; }

    /// <summary>Valid frames received.</summary>
    public int RxFrames { get; private set; }

    /// <summary>Frames dropped for a bad CRC.</summary>
    public int CrcErrors { get { lock (_lock) return _parser.CrcErrors; } }

    /// <summary>Adds an application command handler.</summary>
    /// <param name="command">0x10 … 0x7F.</param>
    /// <param name="handler">Request payload → result.</param>
    /// <returns>This device (fluent).</returns>
    public SimulatedDevice Route(byte command, Func<byte[], DeviceResult> handler)
    {
        if (command is < Codes.AppFirst or > Codes.AppLast) throw new ArgumentOutOfRangeException(nameof(command));
        if (!_routes.TryAdd(command, handler)) throw new ArgumentException($"Command 0x{command:X2} already routed.", nameof(command));
        return this;
    }

    /// <summary>Sets the handler of urgent messages. It runs again for every repeat.</summary>
    /// <param name="handler">Urgent code and data → 0 or an error code.</param>
    /// <returns>This device (fluent).</returns>
    public SimulatedDevice OnUrgent(Func<byte, byte[], byte> handler)
    {
        _urgent = handler;
        return this;
    }

    /// <summary>How many times a command was really executed (retransmissions excluded).</summary>
    /// <param name="command">Command code.</param>
    /// <returns>Count.</returns>
    public int Executions(byte command) { lock (_lock) return _executions.GetValueOrDefault(command); }

    /// <summary>Opens the transport and announces BOOT, like a freshly reset board.</summary>
    public void Start()
    {
        _transport.Open();
        SendEvent(SystemEvents.Boot, Wire.VersionMajor, ProtocolMinor);
    }

    /// <summary>Simulates pressing RESET: forgets the reply cache and sends BOOT again.</summary>
    public void Reset()
    {
        lock (_lock) _lastReply = null;
        SendEvent(SystemEvents.Boot, Wire.VersionMajor, ProtocolMinor);
    }

    /// <summary>Sends an unsolicited event.</summary>
    /// <param name="code">Event code.</param>
    /// <param name="data">Event data.</param>
    public void SendEvent(byte code, params byte[] data) =>
        _ = _transport.WriteAsync(FrameCodec.Encode(0, Codes.Event, [code, .. data]));

    private void OnBytes(ReadOnlyMemory<byte> data)
    {
        lock (_lock)
        {
            var frames = new List<Frame>();
            _parser.Feed(data.Span, frames);
            RxFrames += frames.Count;
            foreach (var f in frames) Handle(f);
        }
    }

    private void Handle(Frame f)
    {
        if (f.Seq == 0 && f.Cmd == Codes.Urgent && ProtocolMinor >= 1)
        {
            if (f.Payload.Length < 2) return;
            var known = f.Payload[0] >= Codes.UrgentAppFirst && _urgent is not null;
            var outcome = known ? _urgent!(f.Payload[0], f.Payload[2..]) : (byte)ProtocolError.UnknownCommand;
            SendEvent(SystemEvents.UrgentDone, f.Payload[0], f.Payload[1], outcome);
            return;
        }
        if (f.Seq == 0 || f.Cmd == 0 || f.Cmd >= Codes.Ack) return;      // not a request
        var crc = BinaryPrimitives.ReadUInt16LittleEndian(FrameCodec.Encode(f).AsSpan(5 + f.Payload.Length));
        if (_lastReply is not null && f.Seq == _lastSeq && crc == _lastCrc)
        {
            Duplicates++;
            Send(_lastReply);                                         // retransmission: repeat, do not execute
            return;
        }

        var result = Execute(f);
        var reply = result.Error == 0
            ? FrameCodec.Encode(f.Seq, Codes.Ack, [f.Cmd, .. result.Data])
            : FrameCodec.Encode(f.Seq, Codes.Nack, [f.Cmd, result.Error]);
        _lastReply = reply;
        _lastSeq = f.Seq;
        _lastCrc = crc;
        Send(reply);
    }

    private DeviceResult Execute(Frame f)
    {
        if (f.Cmd <= Codes.SystemLast)
        {
            if (f.Payload.Length != 0) return DeviceResult.Fail(ProtocolError.BadLength);
            if (f.Cmd == Codes.Ping)
            {
                var caps = new byte[4];
                BinaryPrimitives.WriteUInt32LittleEndian(caps, Capabilities);
                return DeviceResult.Ok([Wire.VersionMajor, ProtocolMinor, MaxPayload, AppMajor, AppMinor, .. caps]);
            }
            if (f.Cmd == Codes.GetName) return DeviceResult.Ok(Encoding.UTF8.GetBytes(Name));
            return DeviceResult.Fail(ProtocolError.UnknownCommand);
        }
        if (!_routes.TryGetValue(f.Cmd, out var handler)) return DeviceResult.Fail(ProtocolError.UnknownCommand);
        _executions[f.Cmd] = _executions.GetValueOrDefault(f.Cmd) + 1;
        var r = handler(f.Payload);
        return r.Error == 0 && r.Data.Length > MaxPayload - 1 ? DeviceResult.Fail(ProtocolError.Internal) : r;
    }

    private void Send(byte[] frame)
    {
        if (DropNextReplies > 0)
        {
            DropNextReplies--;
            return;
        }
        _ = _transport.WriteAsync(frame);
    }

    /// <summary>Closes the device end.</summary>
    public void Dispose()
    {
        _transport.BytesReceived -= OnBytes;
        _transport.Dispose();
    }
}
