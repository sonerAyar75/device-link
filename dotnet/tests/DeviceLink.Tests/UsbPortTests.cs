using DeviceLink.Serial;
using DeviceLink.Transport;

namespace DeviceLink.Tests;

public class UsbPortTests
{
    private const string OwnUsb = "VID_0483&PID_5740", StLink = "VID_0483&PID_37";

    [Fact]
    public void Ports_come_in_the_order_of_the_identities()
    {
        var usb = new Directory { [StLink] = ["COM3"], [OwnUsb] = ["COM11"] };

        Assert.Equal(["COM11", "COM3"], new UsbTransportProvider(new Ports("COM3", "COM11"), usb, OwnUsb, StLink).ListEndpoints());
    }

    [Fact]
    public void Unplugged_and_unknown_ports_are_left_out()
    {
        var usb = new Directory { [OwnUsb] = ["COM11", "COM12"] };   // Windows remembers COM12 from last week

        Assert.Equal(["COM11"], new UsbTransportProvider(new Ports("COM1", "COM11"), usb, OwnUsb, StLink).ListEndpoints());
    }

    [Fact]
    public void A_port_is_listed_once_however_it_is_written()
    {
        var usb = new Directory { [OwnUsb] = ["COM11"], [StLink] = ["com11"] };

        Assert.Single(new UsbTransportProvider(new Ports("COM11"), usb, OwnUsb, StLink).ListEndpoints());
    }

    [Fact]
    public void Opening_is_left_to_the_ports()
    {
        var ports = new Ports("COM11");
        using var transport = new UsbTransportProvider(ports, new Directory(), OwnUsb).Create("COM11");

        Assert.Equal("COM11", ports.Created);
    }

    [Fact]
    public void Windows_can_be_asked()
    {
        if (!OperatingSystem.IsWindows()) return;

        Assert.All(new WindowsUsbPortDirectory().PortsOf("VID_"), port => Assert.False(string.IsNullOrWhiteSpace(port)));
        Assert.Empty(new WindowsUsbPortDirectory().PortsOf("VID_none"));
    }

    private sealed class Directory : Dictionary<string, string[]>, IUsbPortDirectory
    {
        public IEnumerable<string> PortsOf(string identity) => TryGetValue(identity, out var ports) ? ports : [];
    }

    private sealed class Ports(params string[] present) : ITransportProvider
    {
        public string? Created { get; private set; }
        public string Name => "Test";
        public IReadOnlyList<string> ListEndpoints() => present;

        public IByteTransport Create(string endpoint)
        {
            Created = endpoint;
            var (host, _) = InMemoryTransport.CreatePair();
            return host;
        }
    }
}
