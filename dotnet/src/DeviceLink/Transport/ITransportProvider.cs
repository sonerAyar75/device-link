namespace DeviceLink.Transport;

/// <summary>
/// A kind of connection the user can pick (serial ports, simulator, TCP …). The UI lists providers and their
/// endpoints; adding a transport means adding a provider, nothing else changes.
/// </summary>
public interface ITransportProvider
{
    /// <summary>Display name, for example "Serial port".</summary>
    string Name { get; }

    /// <summary>Currently available endpoints, for example COM ports.</summary>
    /// <returns>Endpoint names.</returns>
    IReadOnlyList<string> ListEndpoints();

    /// <summary>Creates a transport for an endpoint (not yet opened).</summary>
    /// <param name="endpoint">One of <see cref="ListEndpoints"/>.</param>
    /// <returns>The transport.</returns>
    IByteTransport Create(string endpoint);
}
