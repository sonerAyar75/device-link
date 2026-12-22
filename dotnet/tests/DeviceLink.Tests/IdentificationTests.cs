using DeviceLink.Client;
using DeviceLink.Simulation;
using DeviceLink.Transport;

namespace DeviceLink.Tests;

/// <summary>The check for the expected program.</summary>
public class IdentificationTests
{
    private static readonly DeviceProgram Expected = new("lamp", 2, 0b101);

    private static (SimulatedDevice Device, ProtocolClient Client) Board(string name, byte major, uint capabilities)
    {
        var (host, board) = InMemoryTransport.CreatePair();
        var device = new SimulatedDevice(board, name, major, 3, capabilities);
        device.Start();
        return (device, new ProtocolClient(host, Sim.Fast));
    }

    [Theory]
    [InlineData(0b101u)]
    [InlineData(0b111u)]
    public async Task The_expected_program_is_accepted(uint capabilities)
    {
        var (device, client) = Board("lamp", 2, capabilities);
        using (device) using (client)
        {
            Assert.Equal((byte)3, (await client.ConnectAsync(Expected)).AppMinor);
            Assert.Equal(client.Info, await client.IdentifyAsync(Expected));
        }
    }

    [Theory]
    [InlineData("motor", 1, 0u, DeviceMismatch.Program)]       // version and capabilities of another program mean nothing
    [InlineData("Lamp", 2, 0b101u, DeviceMismatch.Program)]
    [InlineData("lamp", 1, 0u, DeviceMismatch.Version)]
    [InlineData("lamp", 3, 0b101u, DeviceMismatch.Version)]
    [InlineData("lamp", 2, 0b100u, DeviceMismatch.Capabilities)]
    public async Task Anything_else_is_refused_with_the_reason(string name, byte major, uint capabilities, DeviceMismatch reason)
    {
        var (device, client) = Board(name, major, capabilities);
        using (device) using (client)
        {
            var connecting = await Assert.ThrowsAsync<DeviceMismatchException>(() => client.ConnectAsync(Expected));
            var asking = await Assert.ThrowsAsync<DeviceMismatchException>(() => client.IdentifyAsync(Expected));
            Assert.Equal((reason, name, major), (connecting.Mismatch, connecting.Name, connecting.Info.AppMajor));
            Assert.Equal(reason, asking.Mismatch);
        }
    }

    [Fact]
    public async Task Another_protocol_is_refused_before_anything_else_is_asked()
    {
        using var client = new OtherProtocol();
        var plain = await Assert.ThrowsAsync<DeviceMismatchException>(() => client.IdentifyAsync(Expected));
        Assert.Equal(DeviceMismatch.Protocol, plain.Mismatch);
        Assert.Null(plain.Name);
    }

    [Fact]
    public async Task A_silent_board_is_not_a_wrong_one()
    {
        var (host, board) = InMemoryTransport.CreatePair();
        board.Open();
        using (board)
        using (var client = new ProtocolClient(host, new ProtocolClientOptions(TimeSpan.FromMilliseconds(20), 1)))
            await Assert.ThrowsAsync<TimeoutException>(() => client.ConnectAsync(Expected));
    }

    private sealed class OtherProtocol : IDeviceClient, IDisposable
    {
        public event Action<DeviceEvent>? EventReceived { add { } remove { } }
        public DeviceInfo? Info => null;
        public Task<byte[]> RequestAsync(byte command, ReadOnlyMemory<byte> payload, CancellationToken ct = default) => throw new InvalidOperationException();
        public Task<DeviceInfo> PingAsync(CancellationToken ct = default) => Task.FromResult(new DeviceInfo(9, 0, 64, 2, 0, 0b101));
        public Task<string> GetNameAsync(CancellationToken ct = default) => throw new InvalidOperationException("asked for the name");
        public void Dispose() { }
    }
}
