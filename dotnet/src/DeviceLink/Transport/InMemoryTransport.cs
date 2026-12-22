using System.Threading.Channels;

namespace DeviceLink.Transport;

/// <summary>
/// One end of an in-memory cable. What one end writes, the other receives — on a background thread and in
/// order, like a real port. Used by the simulator and by tests.
/// </summary>
public sealed class InMemoryTransport : IByteTransport
{
    private readonly Channel<byte[]> _outgoing = Channel.CreateUnbounded<byte[]>(new UnboundedChannelOptions { SingleReader = true });
    private InMemoryTransport? _peer;
    private Task? _pump;
    private volatile bool _open;

    private InMemoryTransport() { }

    /// <summary>Creates two connected ends.</summary>
    /// <returns>Both ends; what one writes, the other receives.</returns>
    public static InMemoryTransportPair CreatePair()
    {
        var a = new InMemoryTransport();
        var b = new InMemoryTransport();
        a._peer = b;
        b._peer = a;
        return new InMemoryTransportPair(a, b);
    }

    /// <inheritdoc/>
    public event Action<ReadOnlyMemory<byte>>? BytesReceived;

    /// <inheritdoc/>
    public event Action<Exception>? Faulted;

    /// <inheritdoc/>
    public bool IsOpen => _open;

    /// <inheritdoc/>
    public void Open()
    {
        if (_open) return;
        _open = true;
        _pump = Task.Run(PumpAsync);
    }

    /// <inheritdoc/>
    public Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default)
    {
        if (!_open) throw new InvalidOperationException("Transport is not open.");
        _outgoing.Writer.TryWrite(data.ToArray());
        return Task.CompletedTask;
    }

    /// <summary>Delivers this end's writes to the peer, one chunk at a time.</summary>
    private async Task PumpAsync()
    {
        await foreach (var chunk in _outgoing.Reader.ReadAllAsync().ConfigureAwait(false))
        {
            var peer = _peer;
            if (peer is { _open: true }) peer.BytesReceived?.Invoke(chunk);
        }
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        if (!_open) return;
        _open = false;
        _outgoing.Writer.TryComplete();
        var peer = _peer;
        if (peer is { _open: true }) peer.Faulted?.Invoke(new IOException("The other end was closed."));
    }
}

/// <summary>The two connected ends of an in-memory link.</summary>
/// <param name="Host">The PC's end.</param>
/// <param name="Device">The device's end.</param>
public readonly record struct InMemoryTransportPair(InMemoryTransport Host, InMemoryTransport Device);
