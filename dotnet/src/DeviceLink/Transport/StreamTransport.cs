namespace DeviceLink.Transport;

/// <summary>
/// <see cref="IByteTransport"/> over any <see cref="Stream"/>: a TCP <c>NetworkStream</c>, a named pipe, or a
/// pseudo-terminal opened as a file (Linux/macOS). Reads on a dedicated thread.
/// </summary>
/// <example>
/// <code>
/// var transport = new StreamTransport(() =&gt; new TcpClient("192.168.1.20", 5000).GetStream());
/// </code>
/// </example>
public sealed class StreamTransport : IByteTransport
{
    private readonly Func<Stream> _open;
    private Stream? _stream;
    private Thread? _reader;
    private volatile bool _running;
    private int _faulted;

    /// <summary>Creates the transport; the stream is created by <see cref="Open"/>.</summary>
    /// <param name="open">Opens the stream.</param>
    public StreamTransport(Func<Stream> open) => _open = open ?? throw new ArgumentNullException(nameof(open));

    /// <inheritdoc/>
    public event Action<ReadOnlyMemory<byte>>? BytesReceived;

    /// <inheritdoc/>
    public event Action<Exception>? Faulted;

    /// <inheritdoc/>
    public bool IsOpen => _running;

    /// <inheritdoc/>
    public void Open()
    {
        if (_running) return;
        _stream = _open();
        _running = true;
        _reader = new Thread(ReadLoop) { IsBackground = true, Name = "StreamTransport reader" };
        _reader.Start();
    }

    private void ReadLoop()
    {
        var buf = new byte[1024];
        try
        {
            while (_running)
            {
                var n = _stream!.Read(buf, 0, buf.Length);
                if (n <= 0) throw new EndOfStreamException("The stream was closed by the other side.");
                BytesReceived?.Invoke(buf.AsMemory(0, n).ToArray());
            }
        }
        catch (Exception ex) when (_running)
        {
            _running = false;
            if (Interlocked.Exchange(ref _faulted, 1) == 0) Faulted?.Invoke(ex);
        }
        catch
        {
            // closed by Dispose
        }
    }

    /// <inheritdoc/>
    public async Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default)
    {
        var s = _stream ?? throw new InvalidOperationException("Transport is not open.");
        await s.WriteAsync(data, ct).ConfigureAwait(false);
        await s.FlushAsync(ct).ConfigureAwait(false);
    }

    /// <inheritdoc/>
    public void Dispose()
    {
        _running = false;
        _stream?.Dispose();
    }
}
