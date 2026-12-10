using System.Drawing.Drawing2D;
using AdaptiveTaskbar.App.Native;
using Microsoft.Win32;

namespace AdaptiveTaskbar.App.UI;

internal static class FluentThemeHelper
{
    public static bool IsDarkMode()
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize", false);
            if (key?.GetValue("AppsUseLightTheme") is int val)
            {
                return val == 0;
            }
        }
        catch
        {
            // ignore
        }
        return false;
    }

    public static void ApplyRoundedCornersAndTheme(nint hwnd, bool darkMode)
    {
        if (hwnd == 0) return;
        int dark = darkMode ? 1 : 0;
        NativeMethods.DwmSetWindowAttribute(hwnd, NativeMethods.DWMWA_USE_IMMERSIVE_DARK_MODE, ref dark, sizeof(int));
        int corner = NativeMethods.DWMWCP_ROUND;
        NativeMethods.DwmSetWindowAttribute(hwnd, NativeMethods.DWMWA_WINDOW_CORNER_PREFERENCE, ref corner, sizeof(int));
    }

    public static GraphicsPath CreateRoundedRectPath(Rectangle bounds, int radius)
    {
        int d = radius * 2;
        var path = new GraphicsPath();
        if (radius <= 0 || bounds.Width <= d || bounds.Height <= d)
        {
            path.AddRectangle(bounds);
            return path;
        }

        path.AddArc(bounds.X, bounds.Y, d, d, 180, 90);
        path.AddArc(bounds.Right - d, bounds.Y, d, d, 270, 90);
        path.AddArc(bounds.Right - d, bounds.Bottom - d, d, d, 0, 90);
        path.AddArc(bounds.X, bounds.Bottom - d, d, d, 90, 90);
        path.CloseFigure();
        return path;
    }
}

internal sealed class ModernMenuRenderer : ToolStripProfessionalRenderer
{
    private readonly bool _dark;

    private Color SurfaceColor => _dark ? Color.FromArgb(44, 44, 48) : Color.FromArgb(249, 249, 251);
    private Color BorderColor => _dark ? Color.FromArgb(66, 66, 72) : Color.FromArgb(222, 224, 230);
    private Color HoverColor => _dark ? Color.FromArgb(62, 62, 68) : Color.FromArgb(234, 238, 244);
    private Color TextColor => _dark ? Color.FromArgb(242, 242, 246) : Color.FromArgb(28, 30, 34);
    private Color DisabledTextColor => _dark ? Color.FromArgb(130, 130, 138) : Color.FromArgb(156, 160, 168);
    private Color SeparatorColor => _dark ? Color.FromArgb(64, 64, 70) : Color.FromArgb(230, 232, 238);
    private Color AccentColor => _dark ? Color.FromArgb(96, 205, 255) : Color.FromArgb(0, 103, 192);

    public ModernMenuRenderer(bool dark)
    {
        _dark = dark;
        RoundedEdges = false;
    }

    protected override void OnRenderToolStripBackground(ToolStripRenderEventArgs e)
    {
        using var brush = new SolidBrush(SurfaceColor);
        e.Graphics.FillRectangle(brush, e.AffectedBounds);
    }

    protected override void OnRenderImageMargin(ToolStripRenderEventArgs e)
    {
        // Suppress the legacy Windows XP/Vista vertical image gutter
    }

    protected override void OnRenderToolStripBorder(ToolStripRenderEventArgs e)
    {
        using var pen = new Pen(BorderColor, 1f);
        var r = new Rectangle(0, 0, e.AffectedBounds.Width - 1, e.AffectedBounds.Height - 1);
        e.Graphics.DrawRectangle(pen, r);
    }

    protected override void OnRenderMenuItemBackground(ToolStripItemRenderEventArgs e)
    {
        if (!e.Item.Enabled || !e.Item.Selected)
        {
            return;
        }

        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        var rect = new Rectangle(5, 2, e.Item.Width - 10, e.Item.Height - 4);
        using var path = FluentThemeHelper.CreateRoundedRectPath(rect, 5);
        using var brush = new SolidBrush(HoverColor);
        e.Graphics.FillPath(brush, path);
    }

    protected override void OnRenderItemText(ToolStripItemTextRenderEventArgs e)
    {
        e.TextColor = e.Item.Enabled ? TextColor : DisabledTextColor;
        var rect = e.TextRectangle;
        rect.X = 32;
        rect.Width = Math.Max(0, e.Item.Width - 52);
        e.TextRectangle = rect;
        base.OnRenderItemText(e);
    }

    protected override void OnRenderItemCheck(ToolStripItemImageRenderEventArgs e)
    {
        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        int cy = e.Item.Height / 2;
        using var pen = new Pen(AccentColor, 2f)
        {
            StartCap = LineCap.Round,
            EndCap = LineCap.Round,
            LineJoin = LineJoin.Round
        };
        PointF[] pts =
        [
            new PointF(12f, cy + 0.5f),
            new PointF(15.5f, cy + 4f),
            new PointF(22.5f, cy - 3.5f)
        ];
        e.Graphics.DrawLines(pen, pts);
    }

    protected override void OnRenderArrow(ToolStripArrowRenderEventArgs e)
    {
        if (e.Item is null) return;
        e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;
        int x = e.Item.Width - 18;
        int cy = e.Item.Height / 2;
        using var pen = new Pen(e.Item.Enabled ? TextColor : DisabledTextColor, 1.5f)
        {
            StartCap = LineCap.Round,
            EndCap = LineCap.Round,
            LineJoin = LineJoin.Round
        };
        PointF[] pts =
        [
            new PointF(x, cy - 4f),
            new PointF(x + 4f, cy),
            new PointF(x, cy + 4f)
        ];
        e.Graphics.DrawLines(pen, pts);
    }

    protected override void OnRenderSeparator(ToolStripSeparatorRenderEventArgs e)
    {
        int y = e.Item.Height / 2;
        using var pen = new Pen(SeparatorColor, 1f);
        e.Graphics.DrawLine(pen, 12, y, e.Item.Width - 12, y);
    }
}
