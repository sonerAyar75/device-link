namespace DeviceLink.Protocol;

/// <summary>CRC-16/CCITT-FALSE: poly 0x1021, init 0xFFFF, no reflection, no final XOR. Check("123456789") = 0x29B1.</summary>
public static class Crc16
{
    /// <summary>Computes (or continues) the CRC.</summary>
    /// <param name="data">Bytes.</param>
    /// <param name="crc">Start value; 0xFFFF for a new CRC.</param>
    /// <returns>The CRC.</returns>
    public static ushort Compute(ReadOnlySpan<byte> data, ushort crc = 0xFFFF)
    {
        uint c = crc;
        foreach (var b in data)
        {
            c ^= (uint)b << 8;
            for (var i = 0; i < 8; i++) c = (c & 0x8000) != 0 ? (c << 1) ^ 0x1021 : c << 1;
            c &= 0xFFFF;
        }
        return (ushort)c;
    }
}
