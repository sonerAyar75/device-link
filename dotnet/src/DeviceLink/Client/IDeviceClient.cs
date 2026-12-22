using DeviceLink.Protocol;

namespace DeviceLink.Client;

/// <summary>What the device says about itself in the PING reply.</summary>
/// <param name="ProtocolMajor">Protocol major version.</param>
/// <param name="ProtocolMinor">Protocol minor version.</param>
/// <param name="MaxPayload">Largest LEN the device accepts.</param>
/// <param name="AppMajor">Application major version.</param>
/// <param name="AppMinor">Application minor version.</param>
/// <param name="Capabilities">Application-defined capability bits.</param>
public sealed record class DeviceInfo(byte ProtocolMajor, byte ProtocolMinor, byte MaxPayload, byte AppMajor, byte AppMinor, uint Capabilities)
{
    /// <summary>Whether all bits of <paramref name="required"/> are set.</summary>
    /// <param name="required">Capability mask.</param>
    /// <returns>true if supported.</returns>
    public bool Supports(uint required) => (Capabilities & required) == required;

    /// <summary>All fields as one line, for a log.</summary>
    /// <returns>The text.</returns>
    public override string ToString() => $"protocol {ProtocolMajor}.{ProtocolMinor}, app {AppMajor}.{AppMinor}, max payload {MaxPayload}, capabilities 0x{Capabilities:X}";
}

/// <summary>An unsolicited event (SEQ 0).</summary>
/// <param name="Code">Event code.</param>
/// <param name="Data">Event data.</param>
public sealed record class DeviceEvent(byte Code, byte[] Data);

/// <summary>Direction of a frame in the traffic log.</summary>
public enum TrafficDirection
{
    /// <summary>Host → device.</summary>
    Sent,
    /// <summary>Device → host.</summary>
    Received,
}

/// <summary>The device refused a request.</summary>
public sealed class DeviceNackException : Exception
{
    /// <summary>Creates the exception.</summary>
    /// <param name="command">Request code.</param>
    /// <param name="code">Error code.</param>
    public DeviceNackException(byte command, byte code) : base(Describe(command, code))
    {
        Command = command;
        Code = code;
    }

    /// <summary>The request that was refused.</summary>
    public byte Command { get; }

    /// <summary>Error code (see <see cref="ProtocolError"/>; ≥ 0x40 application-defined).</summary>
    public byte Code { get; }

    /// <summary>The code as a protocol error, or null for an application error.</summary>
    public ProtocolError? Error => Enum.IsDefined(typeof(ProtocolError), Code) ? (ProtocolError)Code : null;

    private static string Describe(byte cmd, byte code) =>
        Enum.IsDefined(typeof(ProtocolError), code)
            ? $"Device refused 0x{cmd:X2}: {(ProtocolError)code}"
            : $"Device refused 0x{cmd:X2}: application error 0x{code:X2}";
}

/// <summary>
/// Request/reply access to a device. Modules (LED, motor …) depend on this interface only, so they are tested
/// against a simulator and work over any transport.
/// </summary>
public interface IDeviceClient
{
    /// <summary>Raised for every device event (background thread). Events are not repeated, so one can get lost.</summary>
    event Action<DeviceEvent>? EventReceived;

    /// <summary>Device info from the last <see cref="PingAsync"/>, or null.</summary>
    DeviceInfo? Info { get; }

    /// <summary>Sends a request and returns the ACK data after the echoed command byte.</summary>
    /// <param name="command">Application command 0x10 … 0x7F (or a system command).</param>
    /// <param name="payload">Request payload.</param>
    /// <param name="ct">Cancellation.</param>
    /// <returns>Reply data.</returns>
    /// <exception cref="DeviceNackException">The device answered NACK.</exception>
    /// <exception cref="TimeoutException">No answer after all retries. Whether the board ran the command is unknown.</exception>
    /// <exception cref="ArgumentException">The payload is longer than the board accepts.</exception>
    /// <exception cref="IOException">The transport failed or was closed.</exception>
    Task<byte[]> RequestAsync(byte command, ReadOnlyMemory<byte> payload, CancellationToken ct = default);

    /// <summary>PING: versions, limits and capabilities; also stored in <see cref="Info"/>.</summary>
    /// <param name="ct">Cancellation.</param>
    /// <returns>The info.</returns>
    Task<DeviceInfo> PingAsync(CancellationToken ct = default);

    /// <summary>GET_NAME.</summary>
    /// <param name="ct">Cancellation.</param>
    /// <returns>The device name.</returns>
    Task<string> GetNameAsync(CancellationToken ct = default);
}
