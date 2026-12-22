using System.Buffers.Binary;

namespace DeviceLink.Protocol;

/// <summary>A decoded frame.</summary>
/// <param name="Seq">Sequence number (0 = event).</param>
/// <param name="Cmd">Command or response code.</param>
/// <param name="Payload">Payload bytes.</param>
public sealed record class Frame(byte Seq, byte Cmd, byte[] Payload)
{
    /// <summary>Hex dump of the encoded frame, for example for a traffic log.</summary>
    /// <returns>"AA 55 …".</returns>
    public string ToHex() => Convert.ToHexString(FrameCodec.Encode(this)).Chunk(2).Select(c => new string(c)).Aggregate((a, b) => a + " " + b);
}

/// <summary>Frame encoder.</summary>
public static class FrameCodec
{
    /// <summary>Encodes a frame.</summary>
    /// <param name="seq">Sequence number.</param>
    /// <param name="cmd">Code.</param>
    /// <param name="payload">Payload (≤ 250 bytes).</param>
    /// <returns>The frame bytes.</returns>
    /// <exception cref="ArgumentException">Payload too long.</exception>
    public static byte[] Encode(byte seq, byte cmd, ReadOnlySpan<byte> payload)
    {
        if (payload.Length > Wire.MaxPayloadLimit) throw new ArgumentException("Payload longer than 250 bytes.", nameof(payload));
        var f = new byte[Wire.Overhead + payload.Length];
        f[0] = Wire.Sof1;
        f[1] = Wire.Sof2;
        f[2] = (byte)payload.Length;
        f[3] = seq;
        f[4] = cmd;
        payload.CopyTo(f.AsSpan(5));
        BinaryPrimitives.WriteUInt16LittleEndian(f.AsSpan(5 + payload.Length), Crc16.Compute(f.AsSpan(2, 3 + payload.Length)));
        return f;
    }

    /// <summary>Encodes a frame.</summary>
    /// <param name="f">The frame.</param>
    /// <returns>The frame bytes.</returns>
    public static byte[] Encode(Frame f) => Encode(f.Seq, f.Cmd, f.Payload);
}

/// <summary>
/// Byte-stream → frames. Skips noise between frames; a frame with a bad CRC or an oversized LEN is dropped and the
/// search for the next "AA 55" restarts right after its false start. Not thread-safe.
/// </summary>
public sealed class FrameParser
{
    private readonly List<byte> _buf = new();
    private int _maxPayload;

    /// <summary>Creates a parser.</summary>
    /// <param name="maxPayload">Largest LEN accepted.</param>
    /// <exception cref="ArgumentOutOfRangeException">Outside 0 … <see cref="Wire.MaxPayloadLimit"/>.</exception>
    public FrameParser(int maxPayload = Wire.MaxPayloadLimit) => MaxPayload = maxPayload;

    /// <summary>Largest LEN accepted; may be lowered once the peer's limit is known.</summary>
    /// <exception cref="ArgumentOutOfRangeException">Outside 0 … <see cref="Wire.MaxPayloadLimit"/>.</exception>
    public int MaxPayload
    {
        get => _maxPayload;
        set
        {
            if (value is < 0 or > Wire.MaxPayloadLimit) throw new ArgumentOutOfRangeException(nameof(value));
            _maxPayload = value;
        }
    }

    /// <summary>Frames dropped for a bad CRC.</summary>
    public int CrcErrors { get; private set; }

    /// <summary>Frames dropped for LEN &gt; <see cref="MaxPayload"/>.</summary>
    public int TooLong { get; private set; }

    /// <summary>Feeds bytes; complete frames are added to <paramref name="output"/>.</summary>
    /// <param name="data">Received bytes.</param>
    /// <param name="output">Receives the frames.</param>
    public void Feed(ReadOnlySpan<byte> data, ICollection<Frame> output)
    {
        foreach (var b in data) _buf.Add(b);
        while (true)
        {
            var start = IndexOfSof();
            if (start < 0)
            {
                // keep a trailing AA: it may be the first half of the next start marker
                var keep = _buf.Count > 0 && _buf[^1] == Wire.Sof1 ? 1 : 0;
                _buf.RemoveRange(0, _buf.Count - keep);
                return;
            }
            _buf.RemoveRange(0, start);
            if (_buf.Count < 3) return;
            int len = _buf[2];
            if (len > MaxPayload)
            {
                TooLong++;
                _buf.RemoveRange(0, 2);
                continue;
            }
            var total = Wire.Overhead + len;
            if (_buf.Count < total) return;
            var frame = _buf.GetRange(0, total).ToArray();
            var crc = BinaryPrimitives.ReadUInt16LittleEndian(frame.AsSpan(5 + len));
            if (Crc16.Compute(frame.AsSpan(2, 3 + len)) == crc)
            {
                output.Add(new Frame(frame[3], frame[4], frame.AsSpan(5, len).ToArray()));
                _buf.RemoveRange(0, total);
            }
            else
            {
                CrcErrors++;
                _buf.RemoveRange(0, 2);   // resynchronise after the false start
            }
        }
    }

    /// <summary>Forgets a partial frame.</summary>
    public void Reset() => _buf.Clear();

    private int IndexOfSof()
    {
        for (var i = 0; i + 1 < _buf.Count; i++)
            if (_buf[i] == Wire.Sof1 && _buf[i + 1] == Wire.Sof2) return i;
        return -1;
    }
}
