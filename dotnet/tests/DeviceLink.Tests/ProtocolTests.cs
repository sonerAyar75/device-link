using DeviceLink.Protocol;

namespace DeviceLink.Tests;

/// <summary>The C# codec against docs/protocol.md §7 — the same vectors as c/comm checks.</summary>
public class ProtocolTests
{
    private static readonly (byte Seq, byte Cmd, string Payload, string Frame)[] Vectors =
    [
        (1, 0x01, "", "AA550001018CEF"),
        (1, 0x80, "01010040000305000000", "AA550A0180010100400003050000005228"),
        (2, 0x02, "", "AA55000202BC8A"),
        (2, 0x80, "02626F6172642D6C6162", "AA550A028002626F6172642D6C61622253"),
        (3, 0x10, "2EFBFFFF", "AA550403102EFBFFFF0A61"),
        (3, 0x80, "102EFBFFFF", "AA55050380102EFBFFFFC0EA"),
        (4, 0x81, "5501", "AA5502048155017F72"),
        (0, 0x82, "010100", "AA55030082010100A1F4"),
        (0, 0x83, "1001", "AA550200831001D724"),
        (0, 0x82, "02100100", "AA550400820210010061CB"),
    ];

    private static byte[] Hex(string s) => Convert.FromHexString(s.Replace(" ", ""));

    [Fact]
    public void Crc_check_value() => Assert.Equal((ushort)0x29B1, Crc16.Compute("123456789"u8));

    [Fact]
    public void Encodes_the_document_vectors()
    {
        foreach (var v in Vectors)
            Assert.Equal(Hex(v.Frame), FrameCodec.Encode(v.Seq, v.Cmd, Hex(v.Payload)));
    }

    [Fact]
    public void Decodes_the_document_vectors()
    {
        foreach (var v in Vectors)
        {
            var frames = new List<Frame>();
            new FrameParser().Feed(Hex(v.Frame), frames);
            var f = Assert.Single(frames);
            Assert.Equal(v.Seq, f.Seq);
            Assert.Equal(v.Cmd, f.Cmd);
            Assert.Equal(Hex(v.Payload), f.Payload);
        }
    }

    [Fact]
    public void Parser_skips_noise_and_bad_frames_byte_by_byte()
    {
        var good = FrameCodec.Encode(7, 0x10, [1, 2]);
        var bad = FrameCodec.Encode(8, 0x10, [3]);
        bad[5] ^= 1;
        byte[] stream = [0x00, 0xAA, 0x13, .. bad, 0xAA, .. good];
        var p = new FrameParser();
        var frames = new List<Frame>();
        foreach (var b in stream) p.Feed([b], frames);
        var f = Assert.Single(frames);
        Assert.Equal((byte)7, f.Seq);
        Assert.Equal(1, p.CrcErrors);
    }

    [Fact]
    public void Parser_rejects_lengths_above_its_limit()
    {
        var p = new FrameParser(maxPayload: 16);
        var frames = new List<Frame>();
        p.Feed(FrameCodec.Encode(1, 0x12, new byte[17]), frames);
        p.Feed(FrameCodec.Encode(2, 0x12, new byte[16]), frames);
        Assert.Equal((byte)2, Assert.Single(frames).Seq);
        Assert.Equal(1, p.TooLong);
    }

    [Fact]
    public void Frame_hex_dump() => Assert.Equal("AA 55 00 01 01 8C EF", new Frame(1, 0x01, []).ToHex());
}
