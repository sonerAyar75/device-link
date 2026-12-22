using DeviceLink.Client;
using DeviceLink.Protocol;
using DeviceLink.Transport;
using DeviceLink.Simulation;

namespace DeviceLink.Tests;

/// <summary>ProtocolClient against the C# device simulator.</summary>
public class ClientTests
{
    [Fact]
    public async Task Connect_reads_versions_capabilities_and_name()
    {
        var (sim, client) = await Sim.ConnectAsync();
        using (sim) using (client)
        {
            var info = client.Info!;
            Assert.Equal((byte)1, info.ProtocolMajor);
            Assert.Equal((byte)64, info.MaxPayload);
            Assert.True(info.Supports(TestDevice.Capabilities));
            Assert.Equal("test-device", await client.GetNameAsync());
        }
    }

    [Fact]
    public async Task Nack_becomes_a_typed_exception()
    {
        var (sim, client) = await Sim.ConnectAsync();
        using (sim) using (client)
        {
            var e = await Assert.ThrowsAsync<DeviceNackException>(() => client.RequestAsync(0x55, ReadOnlyMemory<byte>.Empty));
            Assert.Equal(ProtocolError.UnknownCommand, e.Error);
            e = await Assert.ThrowsAsync<DeviceNackException>(() => client.RequestAsync(TestDevice.Toggle, new byte[] { 9 }));
            Assert.Equal(ProtocolError.BadValue, e.Error);
            Assert.Equal(TestDevice.Toggle, e.Command);
        }
    }

    [Fact]
    public async Task Lost_reply_is_recovered_without_executing_twice()
    {
        var sim = new TestDevice();
        using (sim)
        using (var client = new ProtocolClient(sim.HostTransport, Sim.Fast))
        {
            await client.ConnectAsync();
            sim.Device.DropNextReplies = 2;                               // two replies vanish on the wire
            var r = await client.RequestAsync(TestDevice.Toggle, new byte[] { (byte)2 });   // toggle
            Assert.Equal(new byte[] { 1 }, r);
            Assert.Equal(1, sim.Device.Executions(TestDevice.Toggle));   // executed once
            Assert.Equal(2, sim.Device.Duplicates);                      // the two resends were answered from the cache
            Assert.True(sim.IsOn);
        }
    }

    [Fact]
    public async Task Late_duplicate_replies_are_ignored()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        var lossy = new LossyTransport(h);
        var device = new SimulatedDevice(d, "x", 0, 1, 0);
        device.Start();
        using var client = new ProtocolClient(lossy, Sim.Fast);
        client.Open();
        await Task.Delay(50);                                             // let BOOT pass
        lossy.DropIncoming = 1;                                           // the first PING reply is lost …
        var info = await client.PingAsync();                              // … the retry gets the cached one
        Assert.Equal((byte)1, info.ProtocolMajor);
        Assert.Equal(1, device.Duplicates);
        device.Dispose();
    }

    [Fact]
    public async Task No_reply_times_out_after_all_retries()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        d.Open();                                                         // a "device" that never answers
        var sent = 0;
        d.BytesReceived += _ => Interlocked.Increment(ref sent);
        using var client = new ProtocolClient(h, new ProtocolClientOptions(TimeSpan.FromMilliseconds(30), 2));
        client.Open();
        await Assert.ThrowsAsync<TimeoutException>(() => client.PingAsync());
        await Sim.Until(() => Volatile.Read(ref sent) == 3);
        d.Dispose();
    }

    [Fact]
    public async Task Concurrent_requests_are_serialised()
    {
        var (sim, client) = await Sim.ConnectAsync();
        using (sim) using (client)
        {
            var tasks = Enumerable.Range(0, 50).Select(i => client.RequestAsync(TestDevice.Echo, new[] { (byte)i })).ToArray();
            var replies = await Task.WhenAll(tasks);
            for (var i = 0; i < 50; i++) Assert.Equal(new[] { (byte)i }, replies[i]);   // every caller got its own answer
            Assert.Equal(0, sim.Device.Duplicates);
        }
    }

    [Fact]
    public async Task Payload_above_the_device_limit_is_refused_locally()
    {
        var (sim, client) = await Sim.ConnectAsync();
        using (sim) using (client)
            await Assert.ThrowsAsync<ArgumentException>(() => client.RequestAsync(TestDevice.Echo, new byte[65]));
    }

    [Fact]
    public async Task Events_and_restart_are_reported()
    {
        var (sim, client) = await Sim.ConnectAsync();
        using (sim) using (client)
        {
            var restarted = 0;
            DeviceEvent? last = null;
            client.DeviceRestarted += () => Interlocked.Increment(ref restarted);
            client.EventReceived += e => last = e;
            sim.Device.Reset();
            await Sim.Until(() => Volatile.Read(ref restarted) == 1);
            sim.Device.SendEvent(0x20, 1, 2);
            await Sim.Until(() => last?.Code == 0x20);
            Assert.Equal(new byte[] { 1, 2 }, last!.Data);
        }
    }

    [Fact]
    public async Task Seq_skips_zero_when_it_wraps()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        var device = new SimulatedDevice(d, "x", 0, 1, 0);
        device.Start();
        var seqs = new List<byte>();
        using var client = new ProtocolClient(h, Sim.Fast, initialSeq: 253);
        client.Traffic += (dir, f) => { if (dir == TrafficDirection.Sent) lock (seqs) seqs.Add(f.Seq); };
        client.Open();
        for (var i = 0; i < 4; i++) await client.PingAsync();
        Assert.Equal(new byte[] { 254, 255, 1, 2 }, seqs.Distinct());   // a retry under load repeats its SEQ
        device.Dispose();
    }

    [Fact]
    public async Task Transport_failure_fails_the_pending_request()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        d.Open();
        using var client = new ProtocolClient(h, new ProtocolClientOptions(TimeSpan.FromSeconds(5), 0));
        client.Open();
        var t = client.PingAsync();
        await Task.Delay(30);
        d.Dispose();                                                      // the other end goes away
        await Assert.ThrowsAsync<IOException>(() => t);
    }

    [Fact]
    public async Task Dispose_ends_the_pending_and_the_queued_requests()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        d.Open();                                                         // a "device" that never answers
        var client = new ProtocolClient(h, new ProtocolClientOptions(TimeSpan.FromSeconds(30), 0));
        client.Open();
        var pending = client.PingAsync();
        var queued = client.GetNameAsync();
        await Task.Delay(30);
        client.Dispose();
        await Assert.ThrowsAsync<IOException>(() => pending.WaitAsync(TimeSpan.FromSeconds(5)));
        await Assert.ThrowsAsync<IOException>(() => queued.WaitAsync(TimeSpan.FromSeconds(5)));
        client.Dispose();                                                 // a second call does nothing
        d.Dispose();
    }

    [Fact]
    public async Task Connect_waits_for_a_board_that_is_still_resetting()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        var device = new SimulatedDevice(d, "uno", 0, 1, 0);
        device.Start();
        device.DropNextReplies = 3;                                       // silent for a while, like a bootloader
        using var client = new ProtocolClient(h, new ProtocolClientOptions(TimeSpan.FromMilliseconds(30), 0, TimeSpan.FromSeconds(2)));
        var info = await client.ConnectAsync();
        Assert.Equal((byte)1, info.ProtocolMajor);
        device.Dispose();
    }

    [Fact]
    public async Task Connect_without_a_window_pings_once()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        var device = new SimulatedDevice(d, "uno", 0, 1, 0);
        device.Start();
        device.DropNextReplies = 1;
        using var client = new ProtocolClient(h, new ProtocolClientOptions(TimeSpan.FromMilliseconds(30), 0));
        await Assert.ThrowsAsync<TimeoutException>(() => client.ConnectAsync());
        device.Dispose();
    }

    [Fact]
    public async Task After_ping_the_parser_uses_the_device_limit()
    {
        var (h, d) = InMemoryTransport.CreatePair();
        var device = new SimulatedDevice(d, "x", 0, 1, 0, maxPayload: 64);
        device.Start();
        using var client = new ProtocolClient(h, Sim.Fast);
        await client.ConnectAsync();
        // a false start marker whose LEN (100) is fine for the protocol but above what this device ever sends
        await d.WriteAsync(new byte[] { 0xAA, 0x55, 100, 0x00 });
        await Sim.Until(() => client.TooLongFrames == 1);
        Assert.Equal("x", await client.GetNameAsync());                    // the real reply is not held back
        device.Dispose();
    }

    [Fact]
    public async Task A_port_that_takes_no_bytes_times_out()
    {
        using var client = new ProtocolClient(new StuckTransport(), Sim.Fast);
        client.Open();
        await Assert.ThrowsAsync<TimeoutException>(() => client.PingAsync().WaitAsync(TimeSpan.FromSeconds(20)));
        await Assert.ThrowsAsync<TimeoutException>(() => client.PingAsync().WaitAsync(TimeSpan.FromSeconds(5)));   // and is not blocked
    }

    private sealed class StuckTransport : IByteTransport
    {
        public event Action<ReadOnlyMemory<byte>>? BytesReceived { add { } remove { } }
        public event Action<Exception>? Faulted { add { } remove { } }
        public bool IsOpen => true;
        public void Open() { }
        public Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default) => new TaskCompletionSource().Task;
        public void Dispose() { }
    }
}
