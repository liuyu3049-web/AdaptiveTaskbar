using System.Buffers.Binary;
using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.Core.Ipc;

public enum TapCommandType : byte
{
    SetTaskbarStyle = 1,
    RestoreAll = 2,
    Ping = 3
}

public readonly record struct TapCommandFrame(
    TapCommandType CommandType,
    TaskbarAppearanceMode Appearance,
    TaskbarThemeMode Theme,
    bool HideBorder,
    uint ColorArgb,
    ulong TargetHwnd);

public static class TapProtocol
{
    public const uint Magic = 0x54415031u; // "TAP1" little-endian
    public const byte Version = 1;
    public const int FrameSize = 24;
    private const byte FlagHideBorder = 0x01;

    public static void Encode(TapCommandFrame frame, Span<byte> destination)
    {
        if (destination.Length < FrameSize)
        {
            throw new ArgumentException($"Destination span must be at least {FrameSize} bytes.", nameof(destination));
        }

        BinaryPrimitives.WriteUInt32LittleEndian(destination[0..4], Magic);
        destination[4] = Version;
        destination[5] = (byte)frame.CommandType;
        destination[6] = (byte)frame.Appearance;
        destination[7] = (byte)frame.Theme;
        destination[8] = frame.HideBorder ? FlagHideBorder : (byte)0;
        destination[9] = 0;
        destination[10] = 0;
        destination[11] = 0;
        BinaryPrimitives.WriteUInt32LittleEndian(destination[12..16], frame.ColorArgb);
        BinaryPrimitives.WriteUInt64LittleEndian(destination[16..24], frame.TargetHwnd);
    }

    public static bool TryDecode(ReadOnlySpan<byte> source, out TapCommandFrame frame)
    {
        frame = default;
        if (source.Length != FrameSize)
        {
            return false;
        }

        uint magic = BinaryPrimitives.ReadUInt32LittleEndian(source[0..4]);
        if (magic != Magic)
        {
            return false;
        }

        if (source[4] != Version)
        {
            return false;
        }

        byte cmdByte = source[5];
        if (!Enum.IsDefined(typeof(TapCommandType), cmdByte))
        {
            return false;
        }

        byte appearanceByte = source[6];
        if (!Enum.IsDefined(typeof(TaskbarAppearanceMode), appearanceByte))
        {
            return false;
        }

        byte themeByte = source[7];
        if (!Enum.IsDefined(typeof(TaskbarThemeMode), themeByte))
        {
            return false;
        }

        bool hideBorder = (source[8] & FlagHideBorder) != 0;
        uint colorArgb = BinaryPrimitives.ReadUInt32LittleEndian(source[12..16]);
        ulong targetHwnd = BinaryPrimitives.ReadUInt64LittleEndian(source[16..24]);

        frame = new TapCommandFrame(
            (TapCommandType)cmdByte,
            (TaskbarAppearanceMode)appearanceByte,
            (TaskbarThemeMode)themeByte,
            hideBorder,
            colorArgb,
            targetHwnd);
        return true;
    }
}
