namespace DeviceLink.Transport;

/// <summary>
/// A bidirectional byte pipe (the "port" of the client; Adapter pattern for COM ports, TCP, simulators, fakes).
/// Knows nothing about frames.
/// </summary>
/// <remarks>
/// What an implementation has to keep to:
/// <list type="bullet">
/// <item>Bytes arrive in order. How they are cut into chunks does not matter, and lost ones are recovered by the
/// protocol.</item>
/// <item>The memory given to <see cref="BytesReceived"/> stays unchanged afterwards.</item>
/// <item>Closing the pipe from this side does not raise <see cref="Faulted"/>.</item>
/// </list>
/// For anything that already is a stream, use <see cref="StreamTransport"/>.
/// </remarks>
public interface IByteTransport : IDisposable
{
    /// <summary>Raised on a background thread with each chunk received, in order.</summary>
    event Action<ReadOnlyMemory<byte>>? BytesReceived;

    /// <summary>Raised once if the pipe fails (cable unplugged, process gone).</summary>
    event Action<Exception>? Faulted;

    /// <summary>Whether the pipe is open.</summary>
    bool IsOpen { get; }

    /// <summary>Opens the pipe and starts receiving.</summary>
    void Open();

    /// <summary>Sends bytes.</summary>
    /// <param name="data">Bytes.</param>
    /// <param name="ct">Cancellation.</param>
    /// <returns>A task completed when the bytes are handed to the pipe.</returns>
    Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default);
}
