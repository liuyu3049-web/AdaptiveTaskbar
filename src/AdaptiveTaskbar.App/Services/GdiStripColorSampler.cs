using System.Runtime.InteropServices;
using AdaptiveTaskbar.App.Native;
using AdaptiveTaskbar.Core.Models;
using AdaptiveTaskbar.Core.Sampling;

namespace AdaptiveTaskbar.App.Services;

internal sealed class GdiStripColorSampler
{
    private byte[] _pixelBuffer = [];

    public RgbColor? SampleStrip(IntRect strip, IReadOnlyList<IntRect> occludingRects)
    {
        int width = strip.Width;
        int height = strip.Height;
        if (width <= 0 || height <= 0)
        {
            return null;
        }

        int requiredBytes = width * height * 4;
        if (_pixelBuffer.Length < requiredBytes)
        {
            _pixelBuffer = new byte[requiredBytes];
        }

        nint screenDc = 0;
        nint memDc = 0;
        nint dib = 0;
        nint oldObj = 0;

        try
        {
            screenDc = NativeMethods.GetDC(0);
            if (screenDc == 0)
            {
                return null;
            }

            memDc = NativeMethods.CreateCompatibleDC(screenDc);
            if (memDc == 0)
            {
                return null;
            }

            var bmi = new NativeMethods.BITMAPINFO
            {
                bmiHeader = new NativeMethods.BITMAPINFOHEADER
                {
                    biSize = (uint)Marshal.SizeOf<NativeMethods.BITMAPINFOHEADER>(),
                    biWidth = width,
                    biHeight = -height, // Top-down DIB
                    biPlanes = 1,
                    biBitCount = 32,
                    biCompression = NativeMethods.BI_RGB
                }
            };

            dib = NativeMethods.CreateDIBSection(memDc, ref bmi, NativeMethods.DIB_RGB_COLORS, out nint bits, 0, 0);
            if (dib == 0 || bits == 0)
            {
                return null;
            }

            oldObj = NativeMethods.SelectObject(memDc, dib);
            if (!NativeMethods.BitBlt(memDc, 0, 0, width, height, screenDc, strip.Left, strip.Top, NativeMethods.SRCCOPY))
            {
                return null;
            }

            Marshal.Copy(bits, _pixelBuffer, 0, requiredBytes);
            return DominantColorExtractor.ExtractFromBgraStrip(
                _pixelBuffer.AsSpan(0, requiredBytes),
                width,
                height,
                strip.Left,
                occludingRects,
                strip.Top,
                strip.Bottom);
        }
        finally
        {
            if (oldObj != 0 && memDc != 0)
            {
                NativeMethods.SelectObject(memDc, oldObj);
            }
            if (dib != 0)
            {
                NativeMethods.DeleteObject(dib);
            }
            if (memDc != 0)
            {
                NativeMethods.DeleteDC(memDc);
            }
            if (screenDc != 0)
            {
                NativeMethods.ReleaseDC(0, screenDc);
            }
        }
    }
}
