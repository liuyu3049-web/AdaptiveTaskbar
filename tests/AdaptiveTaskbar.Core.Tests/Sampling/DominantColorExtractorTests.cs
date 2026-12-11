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
    public void ComputeSamplingStrip_TopTaskbar_AutoSamplesTopEdgeJustBelowTaskbar()
    {
        var monitor = new IntRect(0, 0, 1920, 1080);
        var taskbar = new IntRect(0, 0, 1920, 48);

        var strip = DominantColorExtractor.ComputeSamplingStrip(monitor, taskbar, TaskbarEdge.Top);

        Assert.Equal(new IntRect(0, 50, 1920, 54), strip);
    }

    [Fact]
    public void ComputeSamplingStrip_BottomTaskbar_AutoSamplesFlush3PxBottomEdgeAboveTaskbar()
    {
        var monitor = new IntRect(0, 0, 1920, 1080);
        var taskbar = new IntRect(0, 1032, 1920, 1080);

        var strip = DominantColorExtractor.ComputeSamplingStrip(monitor, taskbar, TaskbarEdge.Bottom);

        Assert.Equal(new IntRect(0, 1029, 1920, 1032), strip);
    }

    [Fact]
    public void ExtractFromBgraStrip_3RowWeighting_BeatsInnerViewportStrokeLikeEdge()
    {
        var edgeFrame = new RgbColor(239, 239, 239);
        var innerStroke = new RgbColor(215, 215, 215);
        // Row 0 = Top-3 (Edge inner stroke #D7D7D7), Row 1 = Top-2 (#EFEFEF), Row 2 = Top-1 (#EFEFEF)
        var buffer = CreateStripBuffer(1000, 3, (_, y) => y == 0 ? innerStroke : edgeFrame);

        var result = DominantColorExtractor.ExtractFromBgraStrip(
            buffer, 1000, 3, stripLeftScreenX: 0, occludingRects: [], stripTopScreenY: 1029, stripBottomScreenY: 1032);

        Assert.Equal(edgeFrame, result);
    }

    [Fact]
    public void ExtractFromBgraStrip_3RowWeighting_BeatsOuter1PxWindowBorder()
    {
        var windowBg = new RgbColor(255, 255, 255);
        var outerBorder = new RgbColor(180, 180, 180);
        // Row 0 = Top-3 (bg), Row 1 = Top-2 (bg), Row 2 = Top-1 (1px border)
        var buffer = CreateStripBuffer(1000, 3, (_, y) => y == 2 ? outerBorder : windowBg);

        var result = DominantColorExtractor.ExtractFromBgraStrip(
            buffer, 1000, 3, stripLeftScreenX: 0, occludingRects: [], stripTopScreenY: 1029, stripBottomScreenY: 1032);

        Assert.Equal(windowBg, result);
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
