using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.Core.Sampling;

public static class DominantColorExtractor
{
    private const int TopEdgeOffsetPx = 2;
    private const int TopEdgeHeightPx = 4;
    private const int BottomEdgeOffsetPx = 0;
    private const int BottomEdgeHeightPx = 3;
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
        TaskbarEdge edge)
    {
        if (edge == TaskbarEdge.Top)
        {
            int top = taskbarBounds.Bottom + TopEdgeOffsetPx;
            int bottom = Math.Min(monitorBounds.Bottom, top + TopEdgeHeightPx);
            return new IntRect(monitorBounds.Left, top, monitorBounds.Right, bottom);
        }
        else
        {
            // Flush 3-row strip [Top-3, Top) immediately above the bottom taskbar:
            // weighted [1, 2, 1] so row Top-2 dominates against both a 1px inner viewport
            // border (e.g. Edge #D7D7D7 at Top-3) and a 1px outer window edge at Top-1.
            int bottom = taskbarBounds.Top - BottomEdgeOffsetPx;
            int top = Math.Max(monitorBounds.Top, bottom - BottomEdgeHeightPx);
            return new IntRect(monitorBounds.Left, top, monitorBounds.Right, bottom);
        }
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

                int weight = (height == 3 && y == 1) ? 2 : 1;
                int key = ((r >> 2) << 12) | ((g >> 2) << 6) | (b >> 2);
                buckets.TryGetValue(key, out var bucket);
                bucket.Count += weight;
                bucket.SumR += r * weight;
                bucket.SumG += g * weight;
                bucket.SumB += b * weight;
                buckets[key] = bucket;
                totalSamples += weight;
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
