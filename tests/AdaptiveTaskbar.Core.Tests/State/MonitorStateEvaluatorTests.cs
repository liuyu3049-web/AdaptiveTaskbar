using AdaptiveTaskbar.Core.Models;
using AdaptiveTaskbar.Core.State;
using Xunit;

namespace AdaptiveTaskbar.Core.Tests.State;

public sealed class MonitorStateEvaluatorTests
{
    private static readonly IntRect Monitor = new(0, 0, 1920, 1080);
    private static readonly IntRect TopTaskbar = new(0, 0, 1920, 48);
    private static readonly HashSet<string> EmptyExcluded = new(StringComparer.OrdinalIgnoreCase);

    private static MonitorSnapshot MakeSnapshot(params WindowInfo[] windows) =>
        new((nint)100, Monitor, TopTaskbar, TaskbarEdge.Top, windows);

    private static WindowInfo MakeWindow(
        nint hwnd,
        string processName = "msedge",
        string className = "Chrome_WidgetWin_1",
        IntRect? bounds = null,
        bool isMaximized = false,
        bool isVisible = true,
        bool isMinimized = false,
        bool isCloaked = false,
        bool isToolWindow = false,
        bool isTopMost = false) =>
        new(hwnd, processName, className, bounds ?? new IntRect(0, 48, 1920, 1080),
            isMaximized, isVisible, isMinimized, isCloaked, isToolWindow, isTopMost);

    [Fact]
    public void EmptyDesktop_ReturnsDesktop()
    {
        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(), EmptyExcluded);
        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
        Assert.False(result.FreezeSampling);
        Assert.False(result.IsExcluded);
    }

    [Fact]
    public void MaximizedWindow_ReturnsMaximizedAdaptiveWithTarget()
    {
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);
        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.MaximizedAdaptive, result.Kind);
        Assert.Equal((nint)1, result.TargetWindowHwnd);
        Assert.Equal("msedge", result.TargetProcessName);
        Assert.False(result.FreezeSampling);
        Assert.Empty(result.OccludingRects);
    }

    [Fact]
    public void SnappedHalfScreenWindows_ReturnDesktop()
    {
        var left = MakeWindow((nint)1, "code", bounds: new IntRect(0, 48, 960, 1080), isMaximized: false);
        var right = MakeWindow((nint)2, "msedge", bounds: new IntRect(960, 48, 1920, 1080), isMaximized: false);
        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(left, right), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
    }

    [Fact]
    public void FullscreenWindow_ReturnsFullscreenPausedAndShortCircuits()
    {
        var game = MakeWindow((nint)1, "game", bounds: Monitor, isMaximized: false);
        var edge = MakeWindow((nint)2, "msedge", isMaximized: true);
        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(game, edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.FullscreenPaused, result.Kind);
    }

    [Fact]
    public void FloatingDialogOrTopmostPiP_AboveMaximized_KeepsMaximizedAndReportsOcclusion()
    {
        var pip = MakeWindow((nint)10, "msedge", bounds: new IntRect(1400, 50, 1880, 320), isMaximized: false, isTopMost: true);
        var dialog = MakeWindow((nint)11, "notepad", bounds: new IntRect(600, 200, 1200, 600), isMaximized: false);
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(pip, dialog, edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.MaximizedAdaptive, result.Kind);
        Assert.Equal((nint)1, result.TargetWindowHwnd);
        Assert.Equal(2, result.OccludingRects.Count);
        Assert.Contains(pip.Bounds, result.OccludingRects);
        Assert.Contains(dialog.Bounds, result.OccludingRects);
    }

    [Fact]
    public void ExcludedMaximizedWindow_ShortCircuits_DoesNotBleedThrough()
    {
        var excluded = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "vlc" };
        var vlc = MakeWindow((nint)2, "vlc", isMaximized: true);
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(vlc, edge), excluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
        Assert.True(result.IsExcluded);
        Assert.Equal((nint)2, result.TargetWindowHwnd);
        Assert.Equal("vlc", result.TargetProcessName);
    }

    [Fact]
    public void ShellFlyoutOverMaximized_FreezesSamplingAndKeepsMaximized()
    {
        var startMenu = MakeWindow((nint)99, "StartMenuExperienceHost", "Windows.UI.Core.CoreWindow",
            bounds: new IntRect(0, 48, 640, 720), isMaximized: false);
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(startMenu, edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.MaximizedAdaptive, result.Kind);
        Assert.Equal((nint)1, result.TargetWindowHwnd);
        Assert.True(result.FreezeSampling);
    }

    [Fact]
    public void TaskViewActive_ReturnsDesktop()
    {
        var taskView = MakeWindow((nint)88, "explorer", "MultitaskingViewFrame", bounds: Monitor, isMaximized: false);
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(taskView, edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
    }

    [Fact]
    public void ToolWindowShellFlyoutOverMaximized_StillFreezesSampling()
    {
        var quickSettings = MakeWindow((nint)97, "ShellExperienceHost", "Windows.UI.Core.CoreWindow",
            bounds: new IntRect(1500, 48, 1920, 600), isMaximized: false, isToolWindow: true);
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(quickSettings, edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.MaximizedAdaptive, result.Kind);
        Assert.Equal((nint)1, result.TargetWindowHwnd);
        Assert.True(result.FreezeSampling);
    }

    [Fact]
    public void FullscreenXamlExplorerHostIsland_ReturnsDesktop()
    {
        var win11TaskView = MakeWindow((nint)87, "explorer", "XamlExplorerHostIslandWindow",
            bounds: Monitor, isMaximized: false, isToolWindow: true);
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(win11TaskView, edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
    }

    [Fact]
    public void Win11TaskView_WorkAreaXamlExplorerHostIsland_ReturnsDesktop()
    {
        // On Win11 26H2 with top taskbar (0..48), Task View occupies work area (0, 48, 1920, 1080)
        // and may report IsMaximized=true; it must NEVER be treated as a maximized app to sample!
        var win11TaskView = MakeWindow((nint)86, "explorer", "XamlExplorerHostIslandWindow",
            bounds: new IntRect(0, 48, 1920, 1080), isMaximized: true, isToolWindow: false);
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(win11TaskView, edge), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
    }

    [Fact]
    public void DesktopWithFloatingWindows_ReportsOccludingRectsForWallpaperSampling()
    {
        var floating = MakeWindow((nint)12, "notepad", bounds: new IntRect(100, 50, 800, 600), isMaximized: false);
        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(floating), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
        Assert.Contains(floating.Bounds, result.OccludingRects);
    }

    [Fact]
    public void LiveWallpaperWindowBehindProgman_DoesNotTriggerMaximized()
    {
        // Live wallpaper engines (e.g. Wallpaper Engine / Lively) sit BELOW Progman in Z-order
        var desktopProgman = MakeWindow((nint)50, "explorer", "Progman", bounds: Monitor, isMaximized: false);
        var liveWallpaper = MakeWindow((nint)51, "wallpaper64", "SDL_app", bounds: new IntRect(0, 48, 1920, 1080), isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(desktopProgman, liveWallpaper), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
    }

    [Fact]
    public void TaskViewActiveFlagOnSnapshot_OverridesMaximizedWindowToDesktop()
    {
        var edge = MakeWindow((nint)1, "msedge", isMaximized: true);
        var snapshot = new MonitorSnapshot((nint)100, Monitor, TopTaskbar, TaskbarEdge.Top, [edge], IsTaskViewActive: true);

        var result = MonitorStateEvaluator.Evaluate(snapshot, EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.Desktop, result.Kind);
        Assert.True(result.FreezeSampling);
    }

    [Fact]
    public void InvisibleMinimizedCloakedToolWindows_AreIgnored()
    {
        var hidden = MakeWindow((nint)1, "a", isMaximized: true, isVisible: false);
        var minimized = MakeWindow((nint)2, "b", isMaximized: true, isMinimized: true);
        var cloaked = MakeWindow((nint)3, "c", isMaximized: true, isCloaked: true);
        var tool = MakeWindow((nint)4, "d", isMaximized: true, isToolWindow: true);
        var desktop = MakeWindow((nint)5, "explorer", "Progman", bounds: Monitor, isMaximized: false);
        var edge = MakeWindow((nint)6, "msedge", isMaximized: true);

        var result = MonitorStateEvaluator.Evaluate(MakeSnapshot(hidden, minimized, cloaked, tool, edge, desktop), EmptyExcluded);

        Assert.Equal(MonitorEvaluationKind.MaximizedAdaptive, result.Kind);
        Assert.Equal((nint)6, result.TargetWindowHwnd);
    }
}
