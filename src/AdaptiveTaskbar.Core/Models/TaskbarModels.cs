namespace AdaptiveTaskbar.Core.Models;

public readonly record struct IntRect(int Left, int Top, int Right, int Bottom)
{
    public int Width => Math.Max(0, Right - Left);
    public int Height => Math.Max(0, Bottom - Top);

    public bool ContainsRect(IntRect other)
    {
        return Left <= other.Left
            && Top <= other.Top
            && Right >= other.Right
            && Bottom >= other.Bottom;
    }
}

public enum TaskbarEdge
{
    Top,
    Bottom
}

public enum TaskbarAppearanceMode : byte
{
    Default = 0,
    Clear = 1,
    Solid = 2,
    Acrylic = 3,
    Blur = 4
}

public enum TaskbarThemeMode : byte
{
    Default = 0,
    Light = 1,
    Dark = 2
}

public enum DesktopTextMode
{
    Auto,
    White,
    Black,
    System
}

public enum BottomTaskbarSamplingMode
{
    BottomEdge,
    TopEdge
}

public enum MonitorEvaluationKind
{
    Desktop,
    MaximizedAdaptive,
    FullscreenPaused
}

public sealed record WindowInfo(
    nint Hwnd,
    string ProcessName,
    string ClassName,
    IntRect Bounds,
    bool IsMaximized,
    bool IsVisible,
    bool IsMinimized,
    bool IsCloaked,
    bool IsToolWindow,
    bool IsTopMost);

public sealed record MonitorSnapshot(
    nint TaskbarHwnd,
    IntRect MonitorBounds,
    IntRect TaskbarBounds,
    TaskbarEdge Edge,
    IReadOnlyList<WindowInfo> WindowsTopToBottom,
    bool IsTaskViewActive = false);

public sealed record MonitorEvaluationResult(
    MonitorEvaluationKind Kind,
    nint TargetWindowHwnd,
    string? TargetProcessName,
    bool FreezeSampling,
    IReadOnlyList<IntRect> OccludingRects,
    bool IsExcluded);
