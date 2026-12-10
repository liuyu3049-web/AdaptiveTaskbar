using AdaptiveTaskbar.Core.Models;
using AdaptiveTaskbar.Core.Sampling;
using Xunit;

namespace AdaptiveTaskbar.Core.Tests.Sampling;

public sealed class LuminanceThemeDeciderTests
{
    [Fact]
    public void ComputeRelativeLuminance_BlackIsZero_WhiteIsOne()
    {
        Assert.InRange(LuminanceThemeDecider.ComputeRelativeLuminance(new RgbColor(0, 0, 0)), 0.0, 0.0001);
        Assert.InRange(LuminanceThemeDecider.ComputeRelativeLuminance(new RgbColor(255, 255, 255)), 0.9999, 1.0);
    }

    [Fact]
    public void DecideTheme_InitialCall_UsesInitialThreshold()
    {
        Assert.Equal(TaskbarThemeMode.Light, LuminanceThemeDecider.DecideTheme(new RgbColor(0xE6, 0xEE, 0xF8), TaskbarThemeMode.Default));
        Assert.Equal(TaskbarThemeMode.Dark, LuminanceThemeDecider.DecideTheme(new RgbColor(0x1E, 0x1E, 0x1E), TaskbarThemeMode.Default));
    }

    [Fact]
    public void HoldsCurrentTheme_InsideHysteresisBand()
    {
        // RGB(166,166,166) has WCAG relative luminance ~0.381 (inside [0.36, 0.42])
        var midGray = new RgbColor(166, 166, 166);
        double midL = LuminanceThemeDecider.ComputeRelativeLuminance(midGray);
        Assert.InRange(midL, 0.36, 0.42);

        Assert.Equal(TaskbarThemeMode.Dark, LuminanceThemeDecider.DecideTheme(midGray, TaskbarThemeMode.Dark));
        Assert.Equal(TaskbarThemeMode.Light, LuminanceThemeDecider.DecideTheme(midGray, TaskbarThemeMode.Light));

        // RGB(180,180,180) has L ~0.456 (> 0.42) -> flips Dark to Light
        Assert.Equal(TaskbarThemeMode.Light, LuminanceThemeDecider.DecideTheme(new RgbColor(180, 180, 180), TaskbarThemeMode.Dark));

        // RGB(150,150,150) has L ~0.305 (< 0.36) -> flips Light to Dark
        Assert.Equal(TaskbarThemeMode.Dark, LuminanceThemeDecider.DecideTheme(new RgbColor(150, 150, 150), TaskbarThemeMode.Light));
    }
}
