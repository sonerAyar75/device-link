namespace DeviceLink.Client;

/// <summary>When an urgent message is repeated and given up.</summary>
/// <param name="Repeat">Pause between two attempts.</param>
/// <param name="Window">How long to try in all.</param>
public sealed record class UrgentTiming(TimeSpan Repeat, TimeSpan Window)
{
    /// <summary>Every 50 ms, for 2 s (protocol §4.1).</summary>
    public static UrgentTiming Default { get; } = new(TimeSpan.FromMilliseconds(50), TimeSpan.FromSeconds(2));
}

/// <summary>
/// Messages that do not wait for the requests before them, such as an emergency stop. Separate from
/// <see cref="IDeviceClient"/>, because most modules have no use for it.
/// </summary>
public interface IUrgentChannel
{
    /// <summary>
    /// Sends an urgent message at once, also while a request is open, and repeats it until the board confirms it. The
    /// board may run it more than once: use it only for actions that allow this.
    /// </summary>
    /// <param name="code">Urgent code of the application, 0x10 … 0xFF.</param>
    /// <param name="data">Data for the board.</param>
    /// <param name="ct">Cancellation. The board may have run the message all the same.</param>
    /// <returns>A task completed when the board has confirmed.</returns>
    /// <exception cref="NotSupportedException">The board speaks a protocol before 1.1 and would ignore the message.</exception>
    /// <exception cref="DeviceNackException">The board refused.</exception>
    /// <exception cref="TimeoutException">No confirmation. Whether the board ran it is unknown.</exception>
    /// <exception cref="IOException">The transport failed or was closed.</exception>
    Task SendUrgentAsync(byte code, ReadOnlyMemory<byte> data = default, CancellationToken ct = default);
}
