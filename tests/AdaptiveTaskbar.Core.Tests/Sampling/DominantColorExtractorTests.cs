using AdaptiveTaskbar.Core.Models;
using AdaptiveTaskbar.Core.Sampling;
using Xunit;

namespace AdaptiveTaskbar.Core.Tests.Sampling;

public sealed class DominantColorExtractorTests
{
    private static byte[] CreateStripBuffer(int width, int height, Func<int, int, RgbColor> pixelColor)
    {
        var buffer = new byte[width * height * 4];
        for (int y = 0; y < height; y++)
        {
            for (int x = 0; x < width; x++)
            {
                var c = pixelColor(x, y);
                int idx = (y * width + x) * 4;
                buffer[idx] = c.B;
                buffer[idx + 1] = c.G;
                buffer[idx + 2] = c.R;
                buffer[idx + 3] = 255;
            }
        }
        return buffer;
    }

    [Fact]
    public void ComputeSamplingStrip_TopTaskbar_PlacesStrip4PxBelowTaskbar()
    {
        var monitor = new IntRect(0, 0, 1920, 1080);
        var taskbar = new IntRect(0, 0, 1920, 48);

        var strip = DominantColorExtractor.ComputeSamplingStrip(monitor, taskbar, TaskbarEdge.Top);

        Assert.Equal(new IntRect(0, 52, 1920, 58), strip);
    }

    [Fact]
    public void ComputeSamplingStrip_BottomTaskbar_TopEdgeMode_PlacesStripAtWindowTopEdge()
    {
        var monitor = new IntRect(0, 0, 1920, 1080);
        var taskbar = new IntRect(0, 1032, 1920, 1080);

        var strip = DominantColorExtractor.ComputeSamplingStrip(
            monitor, taskbar, TaskbarEdge.Bottom, BottomTaskbarSamplingMode.TopEdge);

        Assert.Equal(new IntRect(0, 4, 1920, 10), strip);
    }

    [Fact]
    public void ComputeSamplingStrip_BottomTaskbar_BottomEdgeMode_PlacesStrip4PxAboveTaskbar()
    {
        var monitor = new IntRect(0, 0, 1920, 1080);
        var taskbar = new IntRect(0, 1032, 1920, 1080);

        var strip = DominantColorExtractor.ComputeSamplingStrip(
            monitor, taskbar, TaskbarEdge.Bottom, BottomTaskbarSamplingMode.BottomEdge);

        Assert.Equal(new IntRect(0, 1022, 1920, 1028), strip);
    }

    [Fact]
    public void ExtractFromBgraStrip_IgnoresActiveWhiteTabAndPicksDominantTitlebarColor()
    {
        var titlebar = new RgbColor(0xE6, 0xEE, 0xF8);
        var activeTab = new RgbColor(0xFF, 0xFF, 0xFF);
        var buffer = CreateStripBuffer(1000, 6, (x, _) => x < 200 ? activeTab : titlebar);

        var result = DominantColorExtractor.ExtractFromBgraStrip(
            buffer, 1000, 6, stripLeftScreenX: 0, occludingRects: [], stripTopScreenY: 52, stripBottomScreenY: 58);

        Assert.Equal(titlebar, result);
    }

    [Fact]
    public void ExtractFromBgraStrip_ExcludesOccludedHorizontalIntervals()
    {
        var titlebar = new RgbColor(0xE6, 0xEE, 0xF8);
        var popupBlack = new RgbColor(0x00, 0x00, 0x00);
        var buffer = CreateStripBuffer(1000, 6, (x, _) => x < 500 ? popupBlack : titlebar);
        var occlusions = new[] { new IntRect(0, 40, 500, 300) };

        var result = DominantColorExtractor.ExtractFromBgraStrip(
            buffer, 1000, 6, stripLeftScreenX: 0, occludingRects: occlusions, stripTopScreenY: 52, stripBottomScreenY: 58);

        Assert.Equal(titlebar, result);
    }

    [Fact]
    public void ReturnsNull_WhenMoreThan80PercentOccluded()
    {
        var titlebar = new RgbColor(0xE6, 0xEE, 0xF8);
        var buffer = CreateStripBuffer(1000, 6, (_, _) => titlebar);
        var occlusions = new[] { new IntRect(0, 40, 850, 300) };

        var result = DominantColorExtractor.ExtractFromBgraStrip(
            buffer, 1000, 6, stripLeftScreenX: 0, occludingRects: occlusions, stripTopScreenY: 52, stripBottomScreenY: 58);

        Assert.Null(result);
    }
}
