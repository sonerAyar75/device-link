namespace DeviceLink.Protocol;

/// <summary>Wire constants of docs/protocol.md (frame: AA 55 | LEN | SEQ | CMD | PAYLOAD | CRC16-LE).</summary>
public static class Wire
{
    /// <summary>Protocol major version this library implements.</summary>
    public const byte VersionMajor = 1;

    /// <summary>Protocol minor version this library implements.</summary>
    public const byte VersionMinor = 1;

    /// <summary>First start byte of a frame.</summary>
    public const byte Sof1 = 0xAA;

    /// <summary>Second start byte of a frame.</summary>
    public const byte Sof2 = 0x55;

    /// <summary>SOF1 SOF2 LEN SEQ CMD + CRC(2).</summary>
    public const int Overhead = 7;

    /// <summary>Largest LEN the format allows; a device announces its own (smaller) limit in PING.</summary>
    public const int MaxPayloadLimit = 250;
}

/// <summary>Command and response codes (protocol §5.1).</summary>
public static class Codes
{
    /// <summary>System command: version, limits, capabilities.</summary>
    public const byte Ping = 0x01;
    /// <summary>System command: device name.</summary>
    public const byte GetName = 0x02;
    /// <summary>Last code reserved for system commands.</summary>
    public const byte SystemLast = 0x0F;
    /// <summary>First application command.</summary>
    public const byte AppFirst = 0x10;
    /// <summary>Last application command.</summary>
    public const byte AppLast = 0x7F;
    /// <summary>Positive reply: [request cmd, data…].</summary>
    public const byte Ack = 0x80;
    /// <summary>Negative reply: [request cmd, error].</summary>
    public const byte Nack = 0x81;
    /// <summary>Unsolicited event, SEQ 0: [event code, data…].</summary>
    public const byte Event = 0x82;
    /// <summary>Host → device outside the request order, SEQ 0: [urgent code, id, data…] (§4.1).</summary>
    public const byte Urgent = 0x83;
    /// <summary>First urgent code of the application.</summary>
    public const byte UrgentAppFirst = 0x10;
}

/// <summary>Protocol-defined NACK codes (§5.3). Values ≥ 0x40 are application errors.</summary>
public enum ProtocolError : byte
{
    /// <summary>No such command.</summary>
    UnknownCommand = 0x01,
    /// <summary>Payload length not what the command expects.</summary>
    BadLength = 0x02,
    /// <summary>A field is out of range.</summary>
    BadValue = 0x03,
    /// <summary>Try again later.</summary>
    Busy = 0x04,
    /// <summary>Not allowed in the current state.</summary>
    NotReady = 0x05,
    /// <summary>Known but not available.</summary>
    NotSupported = 0x06,
    /// <summary>Unexpected failure in the device.</summary>
    Internal = 0x07,
}

/// <summary>System event codes (§5.4). Values ≥ 0x10 are application events.</summary>
public static class SystemEvents
{
    /// <summary>The device (re)started: [protocol major, protocol minor].</summary>
    public const byte Boot = 0x01;
    /// <summary>An urgent message was handled: [urgent code, id, result].</summary>
    public const byte UrgentDone = 0x02;
    /// <summary>First application event code.</summary>
    public const byte AppFirst = 0x10;
}
