using System.Buffers.Binary;
using System.Collections.Concurrent;
using System.Text;
using DeviceLink.Protocol;
using DeviceLink.Transport;

namespace DeviceLink.Client;

/// <summary>Client timing.</summary>
/// <param name="ReplyTimeout">
/// How long to wait for each attempt. It must be longer than the slowest handler on the board: a retry in the meantime
/// does no harm, but after the last one the request counts as failed although the board has run it.
/// </param>
/// <param name="Retries">Extra attempts after the first (the same frame, byte for byte).</param>
/// <param name="ConnectWindow">
/// How long <see cref="ProtocolClient.ConnectAsync"/> keeps pinging a silent device. An Arduino Uno resets when
/// the port opens and its bootloader is silent for about a second; zero = a single PING,
/// <see cref="Timeout.InfiniteTimeSpan"/> = until it answers.
/// </param>
public sealed record class ProtocolClientOptions(TimeSpan ReplyTimeout, int Retries, TimeSpan ConnectWindow = default)
{
    /// <summary>
    /// When to send nothing because the board may be starting; null = ask at once and without pauses. A pause that has
    /// begun is finished, and followed by a PING, also when the <see cref="ConnectWindow"/> ends meanwhile.
    /// </summary>
    public BoardStartTiming? BoardStart { get; init; }

    /// <summary>Repeats of <see cref="ProtocolClient.SendUrgentAsync"/>.</summary>
    public UrgentTiming Urgent { get; init; } = UrgentTiming.Default;

    /// <summary>200 ms, 3 retries (protocol §4.4); connecting waits up to 3 s for a resetting board.</summary>
    public static ProtocolClientOptions Default { get; } = new(TimeSpan.FromMilliseconds(200), 3, TimeSpan.FromSeconds(3));
}

/// <summary>
/// The host side of the protocol over an <see cref="IByteTransport"/>.
/// <list type="bullet">
/// <item>One request at a time: the device caches only its last reply, so a retransmission is answered
/// correctly only if no other request came in between. Concurrent callers are queued.</item>
/// <item>SEQ runs 1 … 255 and starts at a random value (protocol §4.7).</item>
/// <item>A lost reply is recovered by resending the identical frame; the device does not execute it twice.</item>
/// <item>Urgent messages pass the queue: they only wait for the frame that is being written.</item>
/// </list>
/// </summary>
/// <remarks>
/// All members may be called from any thread. The events come on the thread that received the bytes: return quickly,
/// and never wait for a request inside a handler, because its reply arrives on that same thread.
/// </remarks>
/// <example>
/// <code>
/// using var board = new ProtocolClient(new SerialPortTransport("COM5"));
/// await board.ConnectAsync(new DeviceProgram("motor", Major: 1));
/// byte[] position = await board.RequestAsync(0x10, new byte[] { 0x2E, 0xFB, 0xFF, 0xFF });
/// </code>
/// </example>
public sealed class ProtocolClient : IDeviceConnection, IUrgentChannel
{
    private readonly IByteTransport _transport;
    private readonly ProtocolClientOptions _options;
    private readonly FrameParser _parser = new();
    private readonly object _parseLock = new();
    private readonly SemaphoreSlim _gate = new(1, 1);
    private readonly SemaphoreSlim _wake = new(0);               // ends a pause: the board has started, or the connection is over
    private readonly SemaphoreSlim _writeGate = new(1, 1);          // frames of requests and urgent messages must not mix
    private readonly ConcurrentDictionary<byte, TaskCompletionSource<byte>> _urgent = new();   // by id
    private Pending? _pending;
    private int _urgentId;
    private int _seq;
    private int _strayFrames;
    private volatile bool _disposed;

    private sealed record class Pending(byte Seq, byte Cmd, TaskCompletionSource<Frame> Reply);

    /// <summary>Creates the client.</summary>
    /// <param name="transport">The byte pipe (not yet opened).</param>
    /// <param name="options">Timing; null = <see cref="ProtocolClientOptions.Default"/>.</param>
    /// <param name="initialSeq">First SEQ minus one; null = random.</param>
    public ProtocolClient(IByteTransport transport, ProtocolClientOptions? options = null, int? initialSeq = null)
    {
        _transport = transport ?? throw new ArgumentNullException(nameof(transport));
        _options = options ?? ProtocolClientOptions.Default;
        _seq = initialSeq ?? Random.Shared.Next(1, 256);
        _transport.BytesReceived += OnBytes;
        _transport.Faulted += OnFaulted;
    }

    /// <inheritdoc/>
    public event Action<DeviceEvent>? EventReceived;

    /// <inheritdoc/>
    public event Action? DeviceRestarted;

    /// <inheritdoc/>
    public event Action<TrafficDirection, Frame>? Traffic;

    /// <inheritdoc/>
    public event Action<Exception>? Faulted;

    /// <inheritdoc/>
    public DeviceInfo? Info { get; private set; }

    /// <summary>Frames that matched no request (late replies, unknown codes).</summary>
    public int StrayFrames => Volatile.Read(ref _strayFrames);

    /// <summary>Frames dropped by the parser for a bad CRC.</summary>
    public int CrcErrors { get { lock (_parseLock) return _parser.CrcErrors; } }

    /// <summary>Frames dropped because LEN exceeded the limit (250 before PING, the device's max payload after).</summary>
    public int TooLongFrames { get { lock (_parseLock) return _parser.TooLong; } }

    /// <summary>Whether the transport is open.</summary>
    public bool IsOpen => _transport.IsOpen;

    /// <summary>Opens the transport.</summary>
    public void Open() => _transport.Open();

    /// <inheritdoc/>
    public async Task<DeviceInfo> ConnectAsync(CancellationToken ct = default)
    {
        Open();
        var info = await WaitForBoardAsync(ct).ConfigureAwait(false);
        DeviceIdentification.CheckProtocol(info);
        return info;
    }

    /// <summary>
    /// Pings until the board answers, with the <see cref="ProtocolClientOptions.ConnectWindow"/> and the
    /// <see cref="ProtocolClientOptions.BoardStart"/> of the options. <see cref="ConnectAsync"/> does this by itself; it is
    /// for programs that call <see cref="Open"/> on their own. The protocol of the board is not checked.
    /// </summary>
    /// <param name="ct">Cancellation.</param>
    /// <returns>The device info.</returns>
    /// <exception cref="TimeoutException">The device did not answer within the window.</exception>
    /// <exception cref="IOException">The connection was closed or failed.</exception>
    public async Task<DeviceInfo> WaitForBoardAsync(CancellationToken ct = default)
    {
        var deadline = _options.ConnectWindow == Timeout.InfiniteTimeSpan ? DateTime.MaxValue : DateTime.UtcNow + _options.ConnectWindow;
        for (var pause = _options.BoardStart?.Listen; ; pause = _options.BoardStart?.Silence)
        {
            if (pause is { } quiet) await _wake.WaitAsync(quiet, ct).ConfigureAwait(false);
            try
            {
                return await PingAsync(ct).ConfigureAwait(false);
            }
            catch (TimeoutException) when (DateTime.UtcNow < deadline)
            {
                // the board may still be in its bootloader after an auto-reset: ask again
            }
        }
    }

    /// <inheritdoc/>
    public async Task<byte[]> RequestAsync(byte command, ReadOnlyMemory<byte> payload, CancellationToken ct = default)
    {
        if (command is 0 or > Codes.AppLast) throw new ArgumentOutOfRangeException(nameof(command), "Requests use codes 0x01 … 0x7F.");
        var max = Info?.MaxPayload ?? Wire.MaxPayloadLimit;
        if (payload.Length > max) throw new ArgumentException($"Payload of {payload.Length} bytes exceeds the device limit of {max}.", nameof(payload));

        await _gate.WaitAsync(ct).ConfigureAwait(false);
        try
        {
            var seq = NextSeq();
            var frame = new Frame(seq, command, payload.ToArray());
            var bytes = FrameCodec.Encode(frame);
            var pending = new Pending(seq, command, new TaskCompletionSource<Frame>(TaskCreationOptions.RunContinuationsAsynchronously));
            Volatile.Write(ref _pending, pending);
            if (_disposed) throw Closed();                       // it was queued while the connection closed

            for (var attempt = 0; attempt <= _options.Retries; attempt++)
            {
                // a device that hangs does not take the bytes either: the port would wait for ever
                await WriteFrameAsync(bytes, _options.ReplyTimeout, ct).ConfigureAwait(false);
                Traffic?.Invoke(TrafficDirection.Sent, frame);
                var done = await Task.WhenAny(pending.Reply.Task, Task.Delay(_options.ReplyTimeout, ct)).ConfigureAwait(false);
                if (done != pending.Reply.Task)
                {
                    ct.ThrowIfCancellationRequested();
                    continue;                                   // resend the identical frame
                }
                var reply = await pending.Reply.Task.ConfigureAwait(false);
                if (reply.Cmd == Codes.Nack) throw new DeviceNackException(command, reply.Payload[1]);
                return reply.Payload[1..];
            }
            throw new TimeoutException($"No reply to 0x{command:X2} (SEQ {seq}) after {_options.Retries + 1} attempts.");
        }
        finally
        {
            Volatile.Write(ref _pending, null);
            _gate.Release();
        }
    }

    /// <inheritdoc/>
    public async Task<DeviceInfo> PingAsync(CancellationToken ct = default)
    {
        var d = await RequestAsync(Codes.Ping, ReadOnlyMemory<byte>.Empty, ct).ConfigureAwait(false);
        if (d.Length < 9) throw new InvalidDataException("PING reply too short.");
        var info = new DeviceInfo(d[0], d[1], d[2], d[3], d[4], BinaryPrimitives.ReadUInt32LittleEndian(d.AsSpan(5)));
        // from now on a false start marker in line noise can swallow at most the device's own frame size
        lock (_parseLock) _parser.MaxPayload = Math.Min((int)info.MaxPayload, Wire.MaxPayloadLimit);
        Info = info;
        return info;
    }

    /// <inheritdoc/>
    public async Task<string> GetNameAsync(CancellationToken ct = default) =>
        Encoding.UTF8.GetString(await RequestAsync(Codes.GetName, ReadOnlyMemory<byte>.Empty, ct).ConfigureAwait(false));

    /// <inheritdoc/>
    public async Task SendUrgentAsync(byte code, ReadOnlyMemory<byte> data = default, CancellationToken ct = default)
    {
        if (code < Codes.UrgentAppFirst) throw new ArgumentOutOfRangeException(nameof(code), "Urgent codes are 0x10 … 0xFF.");
        if (Info is { ProtocolMajor: 1, ProtocolMinor: < 1 }) throw new NotSupportedException("The device does not know urgent messages (protocol 1.1).");
        var max = (Info?.MaxPayload ?? Wire.MaxPayloadLimit) - 2;
        if (data.Length > max) throw new ArgumentException($"Data of {data.Length} bytes exceeds the device limit of {max}.", nameof(data));

        var done = new TaskCompletionSource<byte>(TaskCreationOptions.RunContinuationsAsynchronously);
        byte id;
        do id = (byte)Interlocked.Increment(ref _urgentId); while (!_urgent.TryAdd(id, done));
        try
        {
            if (_disposed) throw Closed();
            var frame = new Frame(0, Codes.Urgent, [code, id, .. data.Span]);
            var bytes = FrameCodec.Encode(frame);
            var end = DateTime.UtcNow + _options.Urgent.Window;
            do
            {
                await WriteFrameAsync(bytes, _options.Urgent.Window, ct).ConfigureAwait(false);
                Traffic?.Invoke(TrafficDirection.Sent, frame);
                if (await Task.WhenAny(done.Task, Task.Delay(_options.Urgent.Repeat, ct)).ConfigureAwait(false) == done.Task)
                {
                    var result = await done.Task.ConfigureAwait(false);
                    if (result != 0) throw new DeviceNackException(code, result);
                    return;
                }
                ct.ThrowIfCancellationRequested();
            }
            while (DateTime.UtcNow < end);
            throw new TimeoutException($"No confirmation of the urgent message 0x{code:X2}.");
        }
        finally
        {
            _urgent.TryRemove(id, out _);
        }
    }

    /// <summary>
    /// Writes one whole frame. The gate opens again when the port has taken the bytes, not when the caller stops
    /// waiting, so a frame is never cut in two by another one.
    /// </summary>
    private async Task WriteFrameAsync(byte[] bytes, TimeSpan timeout, CancellationToken ct)
    {
        if (!await _writeGate.WaitAsync(timeout, ct).ConfigureAwait(false)) throw new TimeoutException("The port takes no bytes.");
        Task write;
        try
        {
            write = _transport.WriteAsync(bytes, CancellationToken.None);     // cancelling could leave half a frame
        }
        catch
        {
            _writeGate.Release();
            throw;
        }
        _ = write.ContinueWith(t => { _ = t.Exception; _writeGate.Release(); }, CancellationToken.None,
            TaskContinuationOptions.ExecuteSynchronously, TaskScheduler.Default);
        await write.WaitAsync(timeout, ct).ConfigureAwait(false);
    }

    /// <summary>1 … 255, never 0.</summary>
    private byte NextSeq()
    {
        _seq = _seq % 255 + 1;
        return (byte)_seq;
    }

    private void OnBytes(ReadOnlyMemory<byte> data)
    {
        var frames = new List<Frame>();
        lock (_parseLock) _parser.Feed(data.Span, frames);
        foreach (var f in frames) Dispatch(f);
    }

    private void Dispatch(Frame f)
    {
        Traffic?.Invoke(TrafficDirection.Received, f);
        if (f.Seq == 0 && f.Cmd == Codes.Event && f.Payload.Length >= 1)
        {
            if (f.Payload[0] == SystemEvents.UrgentDone)
            {
                if (f.Payload.Length >= 4 && _urgent.TryGetValue(f.Payload[2], out var urgent)) urgent.TrySetResult(f.Payload[3]);
                return;
            }
            var e = new DeviceEvent(f.Payload[0], f.Payload[1..]);
            if (e.Code == SystemEvents.Boot)
            {
                Wake();
                DeviceRestarted?.Invoke();
            }
            EventReceived?.Invoke(e);
            return;
        }
        var p = Volatile.Read(ref _pending);
        var isReply = (f.Cmd == Codes.Ack && f.Payload.Length >= 1) || (f.Cmd == Codes.Nack && f.Payload.Length >= 2);
        if (p is not null && isReply && f.Seq == p.Seq && f.Payload[0] == p.Cmd && p.Reply.TrySetResult(f)) return;
        Interlocked.Increment(ref _strayFrames);                                        // e.g. a second copy of a reply after a retry
    }

    private void OnFaulted(Exception ex)
    {
        Fail(new IOException("Transport failed.", ex));
        Wake();
        Faulted?.Invoke(ex);
    }

    /// <summary>Ends the pause that runs, or the next one. Restarts while nobody waits do not add up.</summary>
    private void Wake()
    {
        if (_wake.CurrentCount == 0) _wake.Release();
    }

    /// <summary>Ends the open request and the urgent messages.</summary>
    private void Fail(IOException error)
    {
        Volatile.Read(ref _pending)?.Reply.TrySetException(error);
        foreach (var urgent in _urgent.Values) urgent.TrySetException(error);
    }

    private static IOException Closed() => new("The connection was closed.");

    /// <summary>Closes the transport. Requests in progress or in the queue end with an <see cref="IOException"/>.</summary>
    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;
        _transport.BytesReceived -= OnBytes;
        _transport.Faulted -= OnFaulted;
        _transport.Dispose();
        Fail(Closed());
        Wake();
        // _gate is not disposed: queued requests still pass through it to learn that the connection is closed
    }
}
