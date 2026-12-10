using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.Core.Sampling;

public static class LuminanceThemeDecider
{
    public static double ComputeRelativeLuminance(RgbColor color)
    {
        double r = Linearize(color.R);
        double g = Linearize(color.G);
        double b = Linearize(color.B);
        return 0.2126 * r + 0.7152 * g + 0.0722 * b;
    }

    public static TaskbarThemeMode DecideTheme(
        RgbColor color,
        TaskbarThemeMode currentTheme,
        double highThreshold = 0.42,
        double lowThreshold = 0.36,
        double initialThreshold = 0.39)
    {
        double luminance = ComputeRelativeLuminance(color);
        return currentTheme switch
        {
            TaskbarThemeMode.Dark => luminance > highThreshold ? TaskbarThemeMode.Light : TaskbarThemeMode.Dark,
            TaskbarThemeMode.Light => luminance < lowThreshold ? TaskbarThemeMode.Dark : TaskbarThemeMode.Light,
            _ => luminance >= initialThreshold ? TaskbarThemeMode.Light : TaskbarThemeMode.Dark
        };
    }

    private static double Linearize(byte channel)
    {
        double s = channel / 255.0;
        return s <= 0.03928 ? s / 12.92 : Math.Pow((s + 0.055) / 1.055, 2.4);
    }
}
