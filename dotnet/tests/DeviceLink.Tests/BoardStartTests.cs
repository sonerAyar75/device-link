using System.Collections.Concurrent;
using System.Diagnostics;
using DeviceLink.Client;
using DeviceLink.Protocol;
using DeviceLink.Transport;

namespace DeviceLink.Tests;

/// <summary>Pauses for a board that is just starting.</summary>
public class BoardStartTests
{
    private static readonly TimeSpan Long = TimeSpan.FromSeconds(30);
    private static readonly TimeSpan Limit = TimeSpan.FromSeconds(5);

    /// <summary>A board whose bootloader stays as long as bytes keep coming, like that of the Arduino Mega.</summary>
    private sealed class BootloaderPort(TimeSpan start, TimeSpan giveUp) : IByteTransport
    {
        private readonly object _sync = new();
        private readonly Stopwatch _clock = new();
        private TimeSpan _programStarts = start;

        public ConcurrentQueue<TimeSpan> Writes { get; } = new();
        public event Action<ReadOnlyMemory<byte>>? BytesReceived;
        public event Action<Exception>? Faulted;
        public bool IsOpen { get; private set; }

        public void Open()
        {
            IsOpen = true;
            _clock.Start();
        }

        public void Announce() => BytesReceived?.Invoke(FrameCodec.Encode(new Frame(0, Codes.Event, [SystemEvents.Boot, 1, 0])));
        public void Fail() { IsOpen = false; Faulted?.Invoke(new IOException("unplugged")); }

        public Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default)
        {
            if (!IsOpen) throw new IOException("closed");
            var now = _clock.Elapsed;
            Writes.Enqueue(now);
            lock (_sync)
            {
                if (now < _programStarts)
                {
                    _programStarts = now + giveUp;
                    return Task.CompletedTask;
                }
            }
            byte[] info = [Codes.Ping, 1, 0, 64, 1, 0, 0, 0, 0, 0];
            BytesReceived?.Invoke(FrameCodec.Encode(new Frame(data.Span[3], Codes.Ack, info)));
            return Task.CompletedTask;
        }

        public void Dispose() => IsOpen = false;
    }

    private static ProtocolClientOptions Options(TimeSpan window, BoardStartTiming? start) =>
        new(TimeSpan.FromMilliseconds(40), 1, window) { BoardStart = start };

    [Fact]
    public async Task A_disturbed_bootloader_is_reached_after_a_silence()
    {
        var port = new BootloaderPort(start: TimeSpan.FromMilliseconds(400), giveUp: TimeSpan.FromMilliseconds(400));
        var start = new BoardStartTiming(TimeSpan.Zero, TimeSpan.FromMilliseconds(700));
        using var client = new ProtocolClient(port, Options(TimeSpan.FromSeconds(3), start));
        await client.ConnectAsync().WaitAsync(Limit);
        Assert.Equal(3, port.Writes.Count);                               // two attempts, the silence, the answered one
    }

    [Fact]
    public async Task Without_the_pauses_it_is_never_reached()
    {
        var port = new BootloaderPort(start: TimeSpan.FromMilliseconds(400), giveUp: TimeSpan.FromMilliseconds(400));
        using var client = new ProtocolClient(port, Options(TimeSpan.FromSeconds(1.5), null));
        await Assert.ThrowsAsync<TimeoutException>(() => client.ConnectAsync().WaitAsync(Limit));
    }

    [Fact]
    public async Task Nothing_is_sent_until_the_board_reports_its_start()
    {
        var port = new BootloaderPort(TimeSpan.Zero, TimeSpan.Zero);
        using var client = new ProtocolClient(port, Options(default, new BoardStartTiming(Long, Long)));
        var connecting = client.ConnectAsync();
        await Task.Delay(200);
        Assert.Empty(port.Writes);
        port.Announce();
        await connecting.WaitAsync(Limit);
        Assert.Single(port.Writes);
    }

    [Fact]
    public async Task A_start_reported_before_the_waiting_counts()
    {
        var port = new BootloaderPort(TimeSpan.Zero, TimeSpan.Zero);
        using var client = new ProtocolClient(port, Options(default, new BoardStartTiming(Long, Long)));
        client.Open();
        port.Announce();
        await client.WaitForBoardAsync().WaitAsync(Limit);
    }

    [Theory]
    [InlineData(false)]
    [InlineData(true)]
    public async Task A_pause_ends_with_the_connection(bool unplugged)
    {
        var port = new BootloaderPort(TimeSpan.Zero, TimeSpan.Zero);
        using var client = new ProtocolClient(port, Options(Timeout.InfiniteTimeSpan, new BoardStartTiming(Long, Long)));
        var connecting = client.ConnectAsync();
        if (unplugged) port.Fail(); else client.Dispose();
        await Assert.ThrowsAsync<IOException>(() => connecting.WaitAsync(Limit));
    }

    [Fact]
    public async Task An_endless_window_lasts_until_it_is_cancelled()
    {
        var port = new BootloaderPort(Long, Long);
        using var client = new ProtocolClient(port, Options(Timeout.InfiniteTimeSpan, null));
        using var stop = new CancellationTokenSource(TimeSpan.FromMilliseconds(500));
        await Assert.ThrowsAnyAsync<OperationCanceledException>(() => client.ConnectAsync(stop.Token).WaitAsync(Limit));
        Assert.True(port.Writes.Count > 2);
    }
}
