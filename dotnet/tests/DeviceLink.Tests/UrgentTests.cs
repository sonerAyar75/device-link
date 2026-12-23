using DeviceLink.Client;
using DeviceLink.Protocol;
using DeviceLink.Simulation;
using DeviceLink.Transport;

namespace DeviceLink.Tests;

/// <summary>Urgent messages (protocol §4.1).</summary>
public class UrgentTests
{
    private const byte Stop = 0x10;

    [Fact]
    public async Task An_urgent_message_reaches_the_board_with_its_data()
    {
        var (sim, client) = await Sim.ConnectAsync();
        using (sim) using (client)
        {
            (byte Code, byte[] Data)? got = null;
            sim.Device.OnUrgent((code, data) => { got = (code, data); return 0; });
            await client.SendUrgentAsync(Stop, new byte[] { 1, 2 });
            Assert.Equal(Stop, got!.Value.Code);
            Assert.Equal(new byte[] { 1, 2 }, got.Value.Data);
        }
    }

    [Fact]
    public async Task It_does_not_wait_for_an_open_request()
    {
        var sim = new TestDevice();
        sim.Device.OnUrgent((_, _) => 0);
        using (sim)
        using (var client = new ProtocolClient(sim.HostTransport, new ProtocolClientOptions(TimeSpan.FromSeconds(10), 1)))
        {
            await client.ConnectAsync();
            sim.Device.DropNextReplies = 1;
            var open = client.RequestAsync(TestDevice.Toggle, new byte[] { 2 });     // stays open for 10 s
            var queued = client.RequestAsync(TestDevice.Echo, new byte[] { 1 });
            await Sim.Until(() => sim.Device.Executions(TestDevice.Toggle) == 1);
            await client.SendUrgentAsync(Stop).WaitAsync(TimeSpan.FromSeconds(5));
            Assert.False(open.IsCompleted);
            Assert.False(queued.IsCompleted);
            client.Dispose();
            await Assert.ThrowsAsync<IOException>(() => open);
            await Assert.ThrowsAsync<IOException>(() => queued);
        }
    }

    [Fact]
    public async Task A_lost_confirmation_is_asked_for_again()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        var lossy = new LossyTransport(h);
        var calls = 0;
        using var device = new SimulatedDevice(d, "x", 0, 1, 0).OnUrgent((_, _) => { Interlocked.Increment(ref calls); return 0; });
        device.Start();
        using var client = new ProtocolClient(lossy, Sim.Fast);
        await client.ConnectAsync();
        lossy.DropIncoming = 1;
        await client.SendUrgentAsync(Stop);
        Assert.True(calls >= 2);
    }

    [Fact]
    public async Task A_refusal_becomes_an_exception()
    {
        var (sim, client) = await Sim.ConnectAsync();
        using (sim) using (client)
        {
            var e = await Assert.ThrowsAsync<DeviceNackException>(() => client.SendUrgentAsync(Stop));   // no handler
            Assert.Equal(ProtocolError.UnknownCommand, e.Error);
            await Assert.ThrowsAsync<ArgumentOutOfRangeException>(() => client.SendUrgentAsync(0x0F));
            await Assert.ThrowsAsync<ArgumentException>(() => client.SendUrgentAsync(Stop, new byte[63]));
        }
    }

    [Fact]
    public async Task A_board_from_before_1_1_still_works_and_says_so()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        using var device = new SimulatedDevice(d, "old", 0, 1, 0) { ProtocolMinor = 0 }.Route(0x12, p => DeviceResult.Ok(p));
        device.Start();
        using var client = new ProtocolClient(h, Sim.Fast);
        await client.ConnectAsync();
        await Assert.ThrowsAsync<NotSupportedException>(() => client.SendUrgentAsync(Stop));
        Assert.Equal(new byte[] { 5 }, await client.RequestAsync(0x12, new byte[] { 5 }));
    }

    [Fact]
    public async Task Without_an_answer_it_times_out()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        d.Open();
        var options = Sim.Fast with { Urgent = new UrgentTiming(TimeSpan.FromMilliseconds(10), TimeSpan.FromMilliseconds(60)) };
        using var client = new ProtocolClient(h, options);
        client.Open();
        await Assert.ThrowsAsync<TimeoutException>(() => client.SendUrgentAsync(Stop));
        d.Dispose();
    }

    [Fact]
    public async Task Closing_ends_an_urgent_message()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        d.Open();
        var client = new ProtocolClient(h, Sim.Fast with { Urgent = new UrgentTiming(TimeSpan.FromSeconds(20), TimeSpan.FromSeconds(20)) });
        client.Open();
        var urgent = client.SendUrgentAsync(Stop);
        await Task.Delay(30);
        client.Dispose();
        await Assert.ThrowsAsync<IOException>(() => urgent.WaitAsync(TimeSpan.FromSeconds(5)));
        d.Dispose();
    }

    [Fact]
    public async Task Frames_never_overlap_on_the_wire()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        var slow = new SlowTransport(h);
        using var device = new SimulatedDevice(d, "x", 0, 1, 0).Route(0x12, p => DeviceResult.Ok(p)).OnUrgent((_, _) => 0);
        device.Start();
        using var client = new ProtocolClient(slow, ProtocolClientOptions.Default);
        await client.ConnectAsync();
        await Task.WhenAll(Enumerable.Range(0, 20).Select(i =>
            i % 2 == 0 ? client.SendUrgentAsync(Stop) : client.RequestAsync(0x12, new[] { (byte)i })));
        Assert.Equal(1, slow.MostAtOnce);
        Assert.Equal(0, device.CrcErrors);
    }

    /// <summary>Counts how many writes run at the same time.</summary>
    private sealed class SlowTransport(IByteTransport inner) : IByteTransport
    {
        private int _now;
        public int MostAtOnce { get; private set; }
        public event Action<ReadOnlyMemory<byte>>? BytesReceived { add => inner.BytesReceived += value; remove => inner.BytesReceived -= value; }
        public event Action<Exception>? Faulted { add => inner.Faulted += value; remove => inner.Faulted -= value; }
        public bool IsOpen => inner.IsOpen;
        public void Open() => inner.Open();
        public async Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default)
        {
            MostAtOnce = Math.Max(MostAtOnce, Interlocked.Increment(ref _now));
            await Task.Delay(2, ct);
            await inner.WriteAsync(data, ct);
            Interlocked.Decrement(ref _now);
        }
        public void Dispose() => inner.Dispose();
    }
}
