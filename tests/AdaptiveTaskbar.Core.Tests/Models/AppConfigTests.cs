using AdaptiveTaskbar.Core.Models;
using Xunit;

namespace AdaptiveTaskbar.Core.Tests.Models;

public sealed class AppConfigTests
{
    [Fact]
    public void Load_WhenFileMissing_ReturnsSpecDefaults()
    {
        var cfg = AppConfigStore.Load(Path.Combine(Path.GetTempPath(), Guid.NewGuid() + ".json"));
        Assert.True(cfg.Enabled);
        Assert.Equal(DesktopTextMode.Auto, cfg.DesktopTextMode);
        Assert.Equal(BottomTaskbarSamplingMode.BottomEdge, cfg.BottomTaskbarSamplingMode);
        Assert.Equal(160, cfg.TransitionDurationMs);
        Assert.Equal(300, cfg.PollIntervalMs);
        Assert.Equal(0.42, cfg.LuminanceHighThreshold);
        Assert.Equal(0.36, cfg.LuminanceLowThreshold);
        Assert.Equal(0.39, cfg.LuminanceInitialThreshold);
        Assert.Equal(6.0, cfg.ColorChangeMinDistance);
        Assert.Empty(cfg.ExcludedProcesses);
    }

    [Fact]
    public void SaveAndLoad_RoundTripsOptionsAndExcludedProcesses()
    {
        var path = Path.Combine(Path.GetTempPath(), Guid.NewGuid() + ".json");
        try
        {
            var cfg = new AppConfig
            {
                DesktopTextMode = DesktopTextMode.White,
                BottomTaskbarSamplingMode = BottomTaskbarSamplingMode.TopEdge,
                ExcludedProcesses = ["vlc", "notepad"]
            };
            AppConfigStore.Save(path, cfg);
            var loaded = AppConfigStore.Load(path);
            Assert.Equal(DesktopTextMode.White, loaded.DesktopTextMode);
            Assert.Equal(BottomTaskbarSamplingMode.TopEdge, loaded.BottomTaskbarSamplingMode);
            Assert.Equal(["vlc", "notepad"], loaded.ExcludedProcesses);
        }
        finally
        {
            if (File.Exists(path))
            {
                File.Delete(path);
            }
        }
    }

    [Fact]
    public void Load_WhenJsonMalformed_FallsBackToDefaults()
    {
        var path = Path.Combine(Path.GetTempPath(), Guid.NewGuid() + ".json");
        try
        {
            File.WriteAllText(path, "{ broken json !!!");
            var loaded = AppConfigStore.Load(path);
            Assert.True(loaded.Enabled);
            Assert.Equal(DesktopTextMode.Auto, loaded.DesktopTextMode);
            Assert.Empty(loaded.ExcludedProcesses);
        }
        finally
        {
            if (File.Exists(path))
            {
                File.Delete(path);
            }
        }
    }

    [Fact]
    public void RgbColor_LerpAndDistance_WorkAccurately()
    {
        var black = new RgbColor(0, 0, 0);
        var white = new RgbColor(255, 255, 255);
        Assert.Equal(new RgbColor(128, 128, 128), RgbColor.Lerp(black, white, 0.5));
        Assert.Equal(0xFF102030u, new RgbColor(0x10, 0x20, 0x30).ToArgb(0xFF));
        Assert.True(new RgbColor(0, 0, 0).DistanceTo(new RgbColor(3, 4, 0)) is >= 4.99 and <= 5.01);
    }
}
