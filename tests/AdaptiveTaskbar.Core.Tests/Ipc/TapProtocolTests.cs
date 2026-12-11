using AdaptiveTaskbar.Core.Ipc;
using AdaptiveTaskbar.Core.Models;
using Xunit;

namespace AdaptiveTaskbar.Core.Tests.Ipc;

public sealed class TapProtocolTests
{
    [Fact]
    public void EncodeAndTryDecode_RoundTripsExact24Bytes()
    {
        var original = new TapCommandFrame(
            TapCommandType.SetTaskbarStyle,
            TaskbarAppearanceMode.Solid,
            TaskbarThemeMode.Light,
            HideBorder: true,
            ColorArgb: 0xFFE6EEF8u,
            TargetHwnd: 0x00000000001204A8ul);

        Span<byte> buf = stackalloc byte[TapProtocol.FrameSize];
        TapProtocol.Encode(original, buf);

        Assert.True(TapProtocol.TryDecode(buf, out var decoded));
        Assert.Equal(original, decoded);
    }

    [Fact]
    public void Encode_MatchesExactCPlusPlusByteOffsets()
    {
        var frame = new TapCommandFrame(
            TapCommandType.SetTaskbarStyle,
            TaskbarAppearanceMode.Solid,
            TaskbarThemeMode.Light,
            HideBorder: true,
            ColorArgb: 0xFFE6EEF8u,
            TargetHwnd: 0x0102030405060708ul);

        byte[] buf = new byte[24];
        TapProtocol.Encode(frame, buf);

        byte[] expected =
        [
            0x31, 0x50, 0x41, 0x54, // Magic 0x54415031 little-endian
            0x01,                   // Version = 1
            0x01,                   // CommandType = SetTaskbarStyle
            0x02,                   // Appearance = Solid
            0x01,                   // Theme = Light
            0x01,                   // Flags = HideBorder (bit 0)
            0x00, 0x00, 0x00,       // Reserved
            0xF8, 0xEE, 0xE6, 0xFF, // ColorArgb = 0xFFE6EEF8 LE
            0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01 // TargetHwnd LE
        ];

        Assert.Equal(expected, buf);
    }

    [Fact]
    public void TryDecode_RejectsWrongLengthWrongMagicOrWrongVersion()
    {
        byte[] valid = new byte[24];
        TapProtocol.Encode(new TapCommandFrame(TapCommandType.Ping, TaskbarAppearanceMode.Default, TaskbarThemeMode.Default, false, 0, 0), valid);

        Assert.False(TapProtocol.TryDecode(valid.AsSpan(0, 23), out _));

        byte[] tooLong = new byte[25];
        valid.CopyTo(tooLong, 0);
        Assert.False(TapProtocol.TryDecode(tooLong, out _));

        byte[] badMagic = (byte[])valid.Clone();
        badMagic[0] ^= 0xFF;
        Assert.False(TapProtocol.TryDecode(badMagic, out _));

        byte[] badVersion = (byte[])valid.Clone();
        badVersion[4] = 99;
        Assert.False(TapProtocol.TryDecode(badVersion, out _));

        byte[] badCommand = (byte[])valid.Clone();
        badCommand[5] = 0x7F;
        Assert.False(TapProtocol.TryDecode(badCommand, out _));
    }
}
