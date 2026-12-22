using DeviceLink.Client;
using DeviceLink.Protocol;
using DeviceLink.Transport;
using DeviceLink.Simulation;

namespace DeviceLink.Tests;

/// <summary>A device with two commands, on the other end of an in-memory cable.</summary>
internal sealed class TestDevice : IDisposable
{
    public const byte Toggle = 0x10;   // [2] → [new state]
    public const byte Echo = 0x12;
    public const uint Capabilities = 5;

    public TestDevice()
    {
        var (host, end) = InMemoryTransport.CreatePair();
        HostTransport = host;
        Device = new SimulatedDevice(end, "test-device", 0, 1, Capabilities)
            .Route(Toggle, p =>
            {
                if (p is not [2]) return DeviceResult.Fail(ProtocolError.BadValue);
                IsOn = !IsOn;
                return DeviceResult.Ok(IsOn ? (byte)1 : (byte)0);
            })
            .Route(Echo, p => DeviceResult.Ok(p));
        Device.Start();
    }

    public InMemoryTransport HostTransport { get; }
    public SimulatedDevice Device { get; }
    public bool IsOn { get; private set; }

    public void Dispose() => Device.Dispose();
}

/// <summary>Shared setup: a simulator and a client connected to it.</summary>
internal static class Sim
{
    /// <summary>Short timeouts so failure cases finish fast.</summary>
    public static readonly ProtocolClientOptions Fast = new(TimeSpan.FromMilliseconds(60), 3);

    public static async Task<(TestDevice Sim, ProtocolClient Client)> ConnectAsync(ProtocolClientOptions? options = null)
    {
        var sim = new TestDevice();
        var client = new ProtocolClient(sim.HostTransport, options ?? Fast);
        await client.ConnectAsync();
        return (sim, client);
    }

    /// <summary>Waits until a condition holds (events cross threads).</summary>
    public static async Task Until(Func<bool> cond, int ms = 2000)
    {
        var end = DateTime.UtcNow.AddMilliseconds(ms);
        while (!cond())
        {
            if (DateTime.UtcNow > end) throw new TimeoutException("condition not met");
            await Task.Delay(5);
        }
    }
}

/// <summary>Decorator: a transport that loses data on purpose.</summary>
internal sealed class LossyTransport(IByteTransport inner) : IByteTransport
{
    /// <summary>Incoming chunks to drop.</summary>
    public int DropIncoming { get; set; }

    public event Action<ReadOnlyMemory<byte>>? BytesReceived;
    public event Action<Exception>? Faulted;
    public bool IsOpen => inner.IsOpen;

    public void Open()
    {
        inner.BytesReceived += d =>
        {
            if (DropIncoming > 0) { DropIncoming--; return; }
            BytesReceived?.Invoke(d);
        };
        inner.Faulted += e => Faulted?.Invoke(e);
        inner.Open();
    }

    public Task WriteAsync(ReadOnlyMemory<byte> data, CancellationToken ct = default) => inner.WriteAsync(data, ct);
    public void Dispose() => inner.Dispose();
}
