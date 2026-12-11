using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.Core.State;

public static class MonitorStateEvaluator
{
    private static readonly HashSet<string> ShellFlyoutProcesses = new(StringComparer.OrdinalIgnoreCase)
    {
        "StartMenuExperienceHost",
        "SearchHost",
        "ShellExperienceHost",
        "Widgets"
    };

    private static readonly HashSet<string> IgnoredShellClasses = new(StringComparer.OrdinalIgnoreCase)
    {
        "Progman",
        "WorkerW",
        "Shell_TrayWnd",
        "Shell_SecondaryTrayWnd",
        "Windows.UI.Core.CoreWindow"
    };

    private static readonly HashSet<string> TaskViewClasses = new(StringComparer.OrdinalIgnoreCase)
    {
        "MultitaskingViewFrame"
    };

    public static MonitorEvaluationResult Evaluate(
        MonitorSnapshot snapshot,
        IReadOnlySet<string> excludedProcesses)
    {
        if (snapshot.IsTaskViewActive)
        {
            return new MonitorEvaluationResult(
                MonitorEvaluationKind.Desktop,
                0,
                null,
                FreezeSampling: true,
                OccludingRects: [],
                IsExcluded: false);
        }

        bool flyoutOpen = false;
        var occlusions = new List<IntRect>();

        for (int i = 0; i < snapshot.WindowsTopToBottom.Count; i++)
        {
            var win = snapshot.WindowsTopToBottom[i];

            if (!win.IsVisible || win.IsMinimized || win.IsCloaked)
            {
                continue;
            }

            // Reached the desktop shell layer (Progman): anything below this in Z-order
            // is a desktop/live-wallpaper host window, never a user application window.
            if (string.Equals(win.ClassName, "Progman", StringComparison.OrdinalIgnoreCase))
            {
                break;
            }

            if (IsTaskViewWindow(win, snapshot))
            {
                return new MonitorEvaluationResult(
                    MonitorEvaluationKind.Desktop,
                    0,
                    null,
                    FreezeSampling: true,
                    OccludingRects: [],
                    IsExcluded: false);
            }

            if (ShellFlyoutProcesses.Contains(win.ProcessName))
            {
                flyoutOpen = true;
                continue;
            }

            if (win.IsToolWindow || IgnoredShellClasses.Contains(win.ClassName))
            {
                continue;
            }

            if (win.Bounds.ContainsRect(snapshot.MonitorBounds))
            {
                return new MonitorEvaluationResult(
                    MonitorEvaluationKind.FullscreenPaused,
                    win.Hwnd,
                    win.ProcessName,
                    FreezeSampling: true,
                    OccludingRects: [],
                    IsExcluded: false);
            }

            if (win.IsMaximized)
            {
                bool isExcluded = !string.IsNullOrEmpty(win.ProcessName)
                    && excludedProcesses.Contains(win.ProcessName);

                if (isExcluded)
                {
                    return new MonitorEvaluationResult(
                        MonitorEvaluationKind.Desktop,
                        win.Hwnd,
                        win.ProcessName,
                        FreezeSampling: false,
                        OccludingRects: [],
                        IsExcluded: true);
                }

                return new MonitorEvaluationResult(
                    MonitorEvaluationKind.MaximizedAdaptive,
                    win.Hwnd,
                    win.ProcessName,
                    FreezeSampling: flyoutOpen,
                    OccludingRects: occlusions,
                    IsExcluded: false);
            }

            if (win.Bounds.Width > 0 && win.Bounds.Height > 0)
            {
                occlusions.Add(win.Bounds);
            }
        }

        return new MonitorEvaluationResult(
            MonitorEvaluationKind.Desktop,
            0,
            null,
            FreezeSampling: flyoutOpen,
            OccludingRects: occlusions,
            IsExcluded: false);
    }

    private static bool IsTaskViewWindow(WindowInfo win, MonitorSnapshot snapshot)
    {
        if (TaskViewClasses.Contains(win.ClassName))
        {
            return true;
        }

        if (string.Equals(win.ClassName, "XamlExplorerHostIslandWindow", StringComparison.OrdinalIgnoreCase) &&
            string.Equals(win.ProcessName, "explorer", StringComparison.OrdinalIgnoreCase))
        {
            if (win.IsMaximized || win.Bounds.ContainsRect(snapshot.MonitorBounds))
            {
                return true;
            }

            int expectedWorkWidth = Math.Max(1, snapshot.MonitorBounds.Width - 40);
            int expectedWorkHeight = Math.Max(1, snapshot.MonitorBounds.Height - snapshot.TaskbarBounds.Height - 40);
            if (win.Bounds.Width >= expectedWorkWidth && win.Bounds.Height >= expectedWorkHeight)
            {
                return true;
            }
        }

        return false;
    }
}
