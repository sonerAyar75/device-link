using DeviceLink.Protocol;

namespace DeviceLink.Client;

/// <summary>
/// The program a host expects on the board. Application codes mean something else to every program, so a host checks
/// this before its first application command.
/// </summary>
/// <param name="Name">The exact GET_NAME answer.</param>
/// <param name="Major">Application major version; another one is incompatible.</param>
/// <param name="Capabilities">Capability bits the host cannot do without.</param>
public sealed record class DeviceProgram(string Name, byte Major, uint Capabilities = 0);

/// <summary>What does not fit. Checked in this order: the later parts mean nothing when an earlier one is wrong.</summary>
public enum DeviceMismatch
{
    /// <summary>Another protocol major version.</summary>
    Protocol,
    /// <summary>Another program.</summary>
    Program,
    /// <summary>The right program with another major version.</summary>
    Version,
    /// <summary>A capability the host needs is missing.</summary>
    Capabilities,
}

/// <summary>A board answered, but it is not one this host can work with. Asking again does not help.</summary>
public sealed class DeviceMismatchException : NotSupportedException
{
    /// <summary>Creates the exception.</summary>
    /// <param name="mismatch">What does not fit.</param>
    /// <param name="info">What the device said about itself.</param>
    /// <param name="name">Its name, or null when it was not asked.</param>
    /// <param name="message">Text for a log.</param>
    public DeviceMismatchException(DeviceMismatch mismatch, DeviceInfo info, string? name, string message) : base(message)
    {
        Mismatch = mismatch;
        Info = info;
        Name = name;
    }

    /// <summary>What does not fit.</summary>
    public DeviceMismatch Mismatch { get; }

    /// <summary>What the device said about itself.</summary>
    public DeviceInfo Info { get; }

    /// <summary>The name of the program on the device; null when the protocol did not fit and it was not asked.</summary>
    public string? Name { get; }
}

/// <summary>Finds out whether the expected program is on the other end.</summary>
public static class DeviceIdentification
{
    /// <summary>Connects and checks the program, see <see cref="IDeviceConnection.ConnectAsync"/>.</summary>
    /// <param name="device">The device.</param>
    /// <param name="expected">The program the host needs.</param>
    /// <param name="ct">Cancellation.</param>
    /// <returns>The device info.</returns>
    /// <exception cref="DeviceMismatchException">Another program, version or protocol, or a capability is missing.</exception>
    /// <exception cref="TimeoutException">The device did not answer.</exception>
    public static async Task<DeviceInfo> ConnectAsync(this IDeviceConnection device, DeviceProgram expected, CancellationToken ct = default) =>
        await CheckAsync(device, await device.ConnectAsync(ct).ConfigureAwait(false), expected, ct).ConfigureAwait(false);

    /// <summary>Pings an open device once and checks the program; for hosts that wait for the board in their own way.</summary>
    /// <param name="device">The device, already open.</param>
    /// <param name="expected">The program the host needs.</param>
    /// <param name="ct">Cancellation.</param>
    /// <returns>The device info.</returns>
    /// <exception cref="DeviceMismatchException">Another program, version or protocol, or a capability is missing.</exception>
    /// <exception cref="TimeoutException">The device did not answer.</exception>
    public static async Task<DeviceInfo> IdentifyAsync(this IDeviceClient device, DeviceProgram expected, CancellationToken ct = default) =>
        await CheckAsync(device, await device.PingAsync(ct).ConfigureAwait(false), expected, ct).ConfigureAwait(false);

    /// <summary>Throws when the device speaks another protocol major version.</summary>
    internal static void CheckProtocol(DeviceInfo info)
    {
        if (info.ProtocolMajor != Wire.VersionMajor)
            throw new DeviceMismatchException(DeviceMismatch.Protocol, info, null,
                $"Device speaks protocol {info.ProtocolMajor}.{info.ProtocolMinor}; this client implements {Wire.VersionMajor}.x.");
    }

    private static async Task<DeviceInfo> CheckAsync(IDeviceClient device, DeviceInfo info, DeviceProgram expected, CancellationToken ct)
    {
        CheckProtocol(info);
        var name = await device.GetNameAsync(ct).ConfigureAwait(false);
        if (name != expected.Name)
            throw new DeviceMismatchException(DeviceMismatch.Program, info, name, $"The device runs '{name}', not '{expected.Name}'.");
        if (info.AppMajor != expected.Major)
            throw new DeviceMismatchException(DeviceMismatch.Version, info, name,
                $"'{name}' on the device has version {info.AppMajor}.{info.AppMinor}; this host needs {expected.Major}.x.");
        if (!info.Supports(expected.Capabilities))
            throw new DeviceMismatchException(DeviceMismatch.Capabilities, info, name,
                $"'{name}' on the device lacks the capabilities 0x{expected.Capabilities & ~info.Capabilities:X}.");
        return info;
    }
}
