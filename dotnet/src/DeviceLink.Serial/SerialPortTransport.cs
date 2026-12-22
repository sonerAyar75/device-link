using System.IO.Ports;
using DeviceLink.Transport;

namespace DeviceLink.Serial;

/// <summary>
/// <see cref="IByteTransport"/> over a COM port (Nucleo ST-LINK virtual COM, USB-UART adapter …). A loop reads
/// only the bytes that have already arrived; the DataReceived event merely wakes it. A read that waits for data is
/// not portable: the Windows driver of the CH340 aborts it at once when nothing has arrived.
/// </summary>
public sealed class SerialPortTransport : IByteTransport
{
    /// <summary>How often the loop looks by itself, in case an event is missed or the board is unplugged.</summary>
    private static readonly TimeSpan IdlePoll = TimeSpan.FromMilliseconds(50);

    private readonly SerialPort _port;
    private readonly SemaphoreSlim _arrived = new(0);
    private CancellationTokenSource? _cts;
    private int _faulted;

    /// <summary>Creates the transport (the port is opened by <see cref="Open"/>).</summary>
    /// <param name="portName">"COM5", "/dev/ttyACM0" …</param>
    /// <param name="baud">Baud rate; a USB port ignores it.</param>
    public SerialPortTransport(string portName, int baud = 115200)
    {
        _port = new SerialPort(portName, baud, Parity.None, 8, StopBits.One)
        {
            DtrEnable = false,          // Arduino-style boards reset on DTR; the Nucleo does not, but stay neutral
            RtsEnable = false,
            ReadBufferSize = 16 * 1024,
            WriteBufferSize = 4 * 1024,
        };
    }

    /// <inheritdoc/>
    public event Action<ReadOnlyMemory<byte>>? BytesReceived;

    /// <inheritdoc/>
    public event Action<Exception>? Faulted;

    /// <inheritdoc/>
    public bool IsOpen => _port.IsOpen;

    /// <inheritdoc/>
    public void Open()
    {
        _port.DataReceived += OnDataReceived;
        _port.Open();
        _port.DiscardInBuffer();
        _cts = new CancellationTokenSource();
        _ = Task.Run(() => ReadLoopAsync(_cts.Token));
    }

    private async Task ReadLoopAsync(CancellationToken ct)
    {
        var buf = new byte[1024];
        while (!ct.IsCancellationRequested)
        {
            int n;
            try
            {
                n = Math.Min(_port.BytesToRead, buf.Length); // throws when the board is unplugged
                if (n == 0)
                {
                    await _arrived.WaitAsync(IdlePoll, ct).ConfigureAwait(false);
                    continue;
                }
                n = _port.Read(buf, 0, n);                   // does not block: the bytes are already here
            }
            catch (Exception ex) when (ex is IOException or ObjectDisposedException or InvalidOperationException
                                           or UnauthorizedAccessException or OperationCanceledException)
            {
                if (!ct.IsCancellationRequested && Interlocked.Exchange(ref _faulted, 1) == 0) Faulted?.Invoke(ex);
                return;                                      // port closed or board unplugged
            }
            if (n > 0) BytesReceived?.Invoke(buf.AsMemory(0, n).ToArray());
        }
    }

    private void OnDataReceived(object sender, SerialDataReceivedEventArgs e)
    {
        if (_arrived.CurrentCount == 0) _arrived.Release();
    }

    /// <inheritdoc/>
    public Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default) =>
        _port.BaseStream.WriteAsync(data, ct).AsTask();

    /// <inheritdoc/>
    public void Dispose()
    {
        _cts?.Cancel();                                      // ends the read loop
        _port.DataReceived -= OnDataReceived;
        _port.Dispose();
        _cts?.Dispose();
    }
}

/// <summary>Lists COM ports and opens them at a fixed baud rate.</summary>
/// <param name="baud">Baud rate.</param>
public sealed class SerialTransportProvider(int baud = 115200) : ITransportProvider
{
    /// <inheritdoc/>
    public string Name => "Serial port";

    /// <inheritdoc/>
    public IReadOnlyList<string> ListEndpoints() => SerialPort.GetPortNames().Distinct().OrderBy(p => p.Length).ThenBy(p => p).ToList();

    /// <inheritdoc/>
    public IByteTransport Create(string endpoint) => new SerialPortTransport(endpoint, baud);
}
