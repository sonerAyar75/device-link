namespace DeviceLink.Transport;

/// <summary>
/// A bidirectional byte pipe (the "port" of the client; Adapter pattern for COM ports, TCP, simulators, fakes).
/// Knows nothing about frames.
/// </summary>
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
