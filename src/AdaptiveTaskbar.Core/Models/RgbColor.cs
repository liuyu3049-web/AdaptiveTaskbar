namespace AdaptiveTaskbar.Core.Models;

public readonly record struct RgbColor(byte R, byte G, byte B)
{
    public double DistanceTo(RgbColor other)
    {
        double dr = R - other.R;
        double dg = G - other.G;
        double db = B - other.B;
        return Math.Sqrt(dr * dr + dg * dg + db * db);
    }

    public static RgbColor Lerp(RgbColor from, RgbColor to, double t)
    {
        double clamped = Math.Clamp(t, 0.0, 1.0);
        byte r = (byte)Math.Clamp((int)Math.Round(from.R + (to.R - from.R) * clamped), 0, 255);
        byte g = (byte)Math.Clamp((int)Math.Round(from.G + (to.G - from.G) * clamped), 0, 255);
        byte b = (byte)Math.Clamp((int)Math.Round(from.B + (to.B - from.B) * clamped), 0, 255);
        return new RgbColor(r, g, b);
    }

    public uint ToArgb(byte alpha = 255)
    {
        return ((uint)alpha << 24) | ((uint)R << 16) | ((uint)G << 8) | B;
    }
}
