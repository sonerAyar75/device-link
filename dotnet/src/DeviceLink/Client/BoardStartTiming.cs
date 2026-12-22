namespace DeviceLink.Client;

/// <summary>
/// Peace for a board that may just be starting. Opening the port resets many Arduino boards, and the bootloader of the
/// Arduino Mega takes any byte for the begin of an upload: it then stays until the line has been silent for a while,
/// so a host that keeps asking keeps the program from starting.
/// </summary>
/// <param name="Listen">
/// How long to send nothing before the first PING. Ends early when the board reports its start (EVENT BOOT).
/// </param>
/// <param name="Silence">How long to send nothing after an unanswered PING. Ends early in the same way.</param>
public sealed record class BoardStartTiming(TimeSpan Listen, TimeSpan Silence)
{
    /// <summary>
    /// For boards with a serial bootloader. Measured on an Arduino Mega 2560: the program reports its start 0.9 s after
    /// the reset, and a bootloader that was disturbed gives up 9 s after the last byte.
    /// </summary>
    public static BoardStartTiming Bootloader { get; } = new(TimeSpan.FromSeconds(1.5), TimeSpan.FromSeconds(10));
}
