using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.Core.Sampling;

public static class DominantColorExtractor
{
    private const int StripOffsetPx = 4;
    private const int StripHeightPx = 6;
    private const double HorizontalMarginRatio = 0.04;
    private const int MaxCandidateColumns = 64;
    private const double MaxOccludedRatio = 0.80;

    private struct ColorBucket
    {
        public int Count;
        public long SumR;
        public long SumG;
        public long SumB;
    }

    public static IntRect ComputeSamplingStrip(
        IntRect monitorBounds,
        IntRect taskbarBounds,
        TaskbarEdge edge,
        BottomTaskbarSamplingMode bottomMode = BottomTaskbarSamplingMode.BottomEdge)
    {
        int top;
        if (edge == TaskbarEdge.Top)
        {
            top = taskbarBounds.Bottom + StripOffsetPx;
        }
        else if (bottomMode == BottomTaskbarSamplingMode.BottomEdge)
        {
            int bottom = taskbarBounds.Top - StripOffsetPx;
            top = Math.Max(monitorBounds.Top, bottom - StripHeightPx);
        }
        else
        {
            top = monitorBounds.Top + StripOffsetPx;
        }

        return new IntRect(monitorBounds.Left, top, monitorBounds.Right, top + StripHeightPx);
    }

    public static RgbColor? ExtractFromBgraStrip(
        ReadOnlySpan<byte> bgraPixels,
        int width,
        int height,
        int stripLeftScreenX,
        IReadOnlyList<IntRect> occludingRects,
        int stripTopScreenY,
        int stripBottomScreenY)
    {
        if (width <= 0 || height <= 0 || bgraPixels.Length < width * height * 4)
        {
            return null;
        }

        int marginX = (int)Math.Floor(width * HorizontalMarginRatio);
        int startX = marginX;
        int endX = width - marginX;
        if (endX <= startX)
        {
            startX = 0;
            endX = width;
        }

        int spanWidth = endX - startX;
        int columnCount = Math.Min(MaxCandidateColumns, spanWidth);
        if (columnCount <= 0)
        {
            return null;
        }

        var activeOcclusions = new List<IntRect>();
        for (int i = 0; i < occludingRects.Count; i++)
        {
            var r = occludingRects[i];
            if (r.Top < stripBottomScreenY && r.Bottom > stripTopScreenY && r.Right > r.Left)
            {
                activeOcclusions.Add(r);
            }
        }

        var buckets = new Dictionary<int, ColorBucket>(32);
        int occludedColumns = 0;
        int totalSamples = 0;

        for (int c = 0; c < columnCount; c++)
        {
            int x = columnCount == 1
                ? startX
                : startX + (int)Math.Round(c * (double)(spanWidth - 1) / (columnCount - 1));
            int screenX = stripLeftScreenX + x;

            if (IsColumnOccluded(screenX, activeOcclusions))
            {
                occludedColumns++;
                continue;
            }

            for (int y = 0; y < height; y++)
            {
                int idx = (y * width + x) * 4;
                byte b = bgraPixels[idx];
                byte g = bgraPixels[idx + 1];
                byte r = bgraPixels[idx + 2];

                int key = ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
                buckets.TryGetValue(key, out var bucket);
                bucket.Count++;
                bucket.SumR += r;
                bucket.SumG += g;
                bucket.SumB += b;
                buckets[key] = bucket;
                totalSamples++;
            }
        }

        if (totalSamples == 0 || (double)occludedColumns / columnCount > MaxOccludedRatio)
        {
            return null;
        }

        ColorBucket best = default;
        foreach (var bucket in buckets.Values)
        {
            if (bucket.Count > best.Count)
            {
                best = bucket;
            }
        }

        byte avgR = (byte)Math.Clamp((int)Math.Round(best.SumR / (double)best.Count), 0, 255);
        byte avgG = (byte)Math.Clamp((int)Math.Round(best.SumG / (double)best.Count), 0, 255);
        byte avgB = (byte)Math.Clamp((int)Math.Round(best.SumB / (double)best.Count), 0, 255);
        return new RgbColor(avgR, avgG, avgB);
    }

    private static bool IsColumnOccluded(int screenX, List<IntRect> activeOcclusions)
    {
        for (int i = 0; i < activeOcclusions.Count; i++)
        {
            var r = activeOcclusions[i];
            if (screenX >= r.Left && screenX < r.Right)
            {
                return true;
            }
        }
        return false;
    }
}
