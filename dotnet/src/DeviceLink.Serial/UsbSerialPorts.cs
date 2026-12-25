using System.Runtime.Versioning;
using DeviceLink.Transport;
using Microsoft.Win32;

namespace DeviceLink.Serial;

/// <summary>Knows which serial ports belong to which USB devices. Every operating system keeps this elsewhere.</summary>
public interface IUsbPortDirectory
{
    /// <summary>Ports of the devices with a USB identity.</summary>
    /// <param name="identity">Vendor and product as Windows writes them, "VID_0483&amp;PID_5740"; the end may be missing to mean a
    /// family of products, "VID_0483&amp;PID_37".</param>
    /// <returns>Names such as COM11. Ports of devices that are not connected now may be among them.</returns>
    IEnumerable<string> PortsOf(string identity);
}

/// <summary>Reads the list of USB devices that Windows keeps in its registry, with all that were ever connected.</summary>
[SupportedOSPlatform("windows")]
public sealed class WindowsUsbPortDirectory : IUsbPortDirectory
{
    private const string Devices = @"SYSTEM\CurrentControlSet\Enum\USB";

    /// <inheritdoc/>
    public IEnumerable<string> PortsOf(string identity)
    {
        using var devices = Registry.LocalMachine.OpenSubKey(Devices);
        foreach (var kind in devices?.GetSubKeyNames().Where(k => k.StartsWith(identity, StringComparison.OrdinalIgnoreCase)) ?? [])
        {
            using var boards = devices!.OpenSubKey(kind);
            foreach (var board in boards?.GetSubKeyNames() ?? [])
            {
                using var parameters = boards!.OpenSubKey($@"{board}\Device Parameters");
                if (parameters?.GetValue("PortName") is string port) yield return port;
            }
        }
    }
}

/// <summary>
/// Only the ports with a USB identity that the project expects: a request to an unknown port could disturb another device.
/// </summary>
/// <param name="ports">Lists the ports that are present and opens them.</param>
/// <param name="usb">Tells whose ports they are.</param>
/// <param name="identities">What to look for, see <see cref="IUsbPortDirectory.PortsOf"/>; the best guess first.</param>
public sealed class UsbTransportProvider(ITransportProvider ports, IUsbPortDirectory usb, params string[] identities) : ITransportProvider
{
    /// <inheritdoc/>
    public string Name => ports.Name;

    /// <summary>Ports that are present now and have one of the identities, in the order of the identities.</summary>
    /// <returns>Names such as COM11.</returns>
    public IReadOnlyList<string> ListEndpoints()
    {
        var present = ports.ListEndpoints();
        return identities.SelectMany(usb.PortsOf).Distinct(StringComparer.OrdinalIgnoreCase)
            .Where(port => present.Contains(port, StringComparer.OrdinalIgnoreCase)).ToList();
    }

    /// <inheritdoc/>
    public IByteTransport Create(string endpoint) => ports.Create(endpoint);
}
