using DeviceLink.Protocol;
using DeviceLink.Transport;

namespace DeviceLink.Client;

/// <summary>
/// A device session as the shell sees it: request/reply access plus connection life-cycle and diagnostics events.
/// Modules still depend on the narrower <see cref="IDeviceClient"/> only.
/// </summary>
public interface IDeviceConnection : IDeviceClient, IDisposable
{
    /// <summary>
    /// Raised when the device reports a restart (EVENT BOOT): everything it was told before is forgotten. Also comes
    /// right after connecting to a board that resets when its port is opened.
    /// </summary>
    event Action? DeviceRestarted;

    /// <summary>Every frame sent or received, for a traffic log (background thread).</summary>
    event Action<TrafficDirection, Frame>? Traffic;

    /// <summary>Raised when the transport fails. The session is over: dispose it and create a new one to connect again.</summary>
    event Action<Exception>? Faulted;

    /// <summary>Opens the transport and pings the device.</summary>
    /// <param name="ct">Cancellation.</param>
    /// <returns>The device info.</returns>
    /// <exception cref="DeviceMismatchException">The device speaks another protocol major version.</exception>
    /// <exception cref="TimeoutException">The device did not answer.</exception>
    Task<DeviceInfo> ConnectAsync(CancellationToken ct = default);
}

/// <summary>Creates a device session on a transport (abstract factory: the shell does not pick the protocol client).</summary>
public interface IDeviceConnectionFactory
{
    /// <summary>Creates a session; the transport is opened by <see cref="IDeviceConnection.ConnectAsync"/>.</summary>
    /// <param name="transport">The byte pipe; the session owns and disposes it.</param>
    /// <returns>The session.</returns>
    IDeviceConnection Create(IByteTransport transport);
}

/// <summary>Creates <see cref="ProtocolClient"/> sessions with fixed timing.</summary>
/// <param name="options">Client timing; null = <see cref="ProtocolClientOptions.Default"/>.</param>
public sealed class ProtocolClientFactory(ProtocolClientOptions? options = null) : IDeviceConnectionFactory
{
    /// <inheritdoc/>
    public IDeviceConnection Create(IByteTransport transport) => new ProtocolClient(transport, options);
}
