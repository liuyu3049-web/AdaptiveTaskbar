using System.Runtime.InteropServices;
using System.Text;
using AdaptiveTaskbar.App.Native;
using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.App.Services;

internal sealed class Win32WindowSnapshotProvider
{
    private readonly Dictionary<uint, string> _pidNameCache = new();
    private long _lastCacheClearTick;

    public IReadOnlyList<MonitorSnapshot> CaptureAllMonitors()
    {
        long now = Environment.TickCount64;
        if (now - _lastCacheClearTick > 10_000)
        {
            _pidNameCache.Clear();
            _lastCacheClearTick = now;
        }

        var monitors = new Dictionary<nint, (IntRect Bounds, nint TaskbarHwnd, IntRect TaskbarBounds, TaskbarEdge Edge, List<WindowInfo> Windows)>();

        NativeMethods.EnumDisplayMonitors(0, 0, (nint hMon, nint _, ref NativeMethods.RECT _, nint _) =>
        {
            var info = new NativeMethods.MONITORINFO { cbSize = Marshal.SizeOf<NativeMethods.MONITORINFO>() };
            if (NativeMethods.GetMonitorInfo(hMon, ref info))
            {
                var monRect = ToIntRect(info.rcMonitor);
                monitors[hMon] = (monRect, 0, default, TaskbarEdge.Bottom, []);
            }
            return true;
        }, 0);

        AttachTaskbarWindow(NativeMethods.FindWindow("Shell_TrayWnd", null), monitors);
        nint secondary = 0;
        while ((secondary = NativeMethods.FindWindowEx(0, secondary, "Shell_SecondaryTrayWnd", null)) != 0)
        {
            AttachTaskbarWindow(secondary, monitors);
        }

        var classBuf = new StringBuilder(256);
        NativeMethods.EnumWindows((nint hwnd, nint _) =>
        {
            if (!NativeMethods.IsWindowVisible(hwnd))
            {
                return true;
            }

            nint hMon = NativeMethods.MonitorFromWindow(hwnd, NativeMethods.MONITOR_DEFAULTTONEAREST);
            if (!monitors.TryGetValue(hMon, out var entry))
            {
                return true;
            }

            classBuf.Clear();
            NativeMethods.GetClassName(hwnd, classBuf, classBuf.Capacity);
            string className = classBuf.ToString();

            bool isMinimized = NativeMethods.IsIconic(hwnd);
            bool isMaximized = !isMinimized && NativeMethods.IsZoomed(hwnd);

            long exStyle = NativeMethods.GetWindowLongPtr(hwnd, NativeMethods.GWL_EXSTYLE);
            bool isToolWindow = (exStyle & NativeMethods.WS_EX_TOOLWINDOW) != 0;
            bool isTopMost = (exStyle & NativeMethods.WS_EX_TOPMOST) != 0;

            bool isCloaked = false;
            if (NativeMethods.DwmGetWindowAttribute(hwnd, NativeMethods.DWMWA_CLOAKED, out int cloaked, sizeof(int)) == 0)
            {
                isCloaked = cloaked != 0;
            }

            IntRect bounds;
            if (NativeMethods.DwmGetWindowAttribute(hwnd, NativeMethods.DWMWA_EXTENDED_FRAME_BOUNDS, out NativeMethods.RECT extRect, Marshal.SizeOf<NativeMethods.RECT>()) == 0)
            {
                bounds = ToIntRect(extRect);
            }
            else if (NativeMethods.GetWindowRect(hwnd, out NativeMethods.RECT winRect))
            {
                bounds = ToIntRect(winRect);
            }
            else
            {
                bounds = default;
            }

            NativeMethods.GetWindowThreadProcessId(hwnd, out uint pid);
            if (string.Equals(className, "ApplicationFrameWindow", StringComparison.OrdinalIgnoreCase))
            {
                uint hostedPid = ResolveHostedUwpPid(hwnd, pid);
                if (hostedPid != 0)
                {
                    pid = hostedPid;
                }
            }
            string processName = ResolveProcessName(pid);

            entry.Windows.Add(new WindowInfo(
                hwnd,
                processName,
                className,
                bounds,
                isMaximized,
                IsVisible: true,
                isMinimized,
                isCloaked,
                isToolWindow,
                isTopMost));

            return true;
        }, 0);

        bool isTaskViewActive = DetectTaskViewActive();

        var snapshots = new List<MonitorSnapshot>(monitors.Count);
        foreach (var entry in monitors.Values)
        {
            if (entry.TaskbarHwnd != 0)
            {
                snapshots.Add(new MonitorSnapshot(
                    entry.TaskbarHwnd,
                    entry.Bounds,
                    entry.TaskbarBounds,
                    entry.Edge,
                    entry.Windows,
                    isTaskViewActive));
            }
        }
        return snapshots;
    }

    private bool DetectTaskViewActive()
    {
        nint fg = NativeMethods.GetForegroundWindow();
        if (fg == 0 || !NativeMethods.IsWindowVisible(fg))
        {
            return false;
        }

        var classBuf = new StringBuilder(128);
        NativeMethods.GetClassName(fg, classBuf, classBuf.Capacity);
        string cls = classBuf.ToString();

        if (string.Equals(cls, "MultitaskingViewFrame", StringComparison.OrdinalIgnoreCase))
        {
            return true;
        }

        NativeMethods.GetWindowThreadProcessId(fg, out uint pid);
        string proc = ResolveProcessName(pid);
        if (!string.Equals(proc, "explorer", StringComparison.OrdinalIgnoreCase))
        {
            return false;
        }

        if (string.Equals(cls, "XamlExplorerHostIslandWindow", StringComparison.OrdinalIgnoreCase))
        {
            if (NativeMethods.GetWindowRect(fg, out NativeMethods.RECT r))
            {
                int w = r.Right - r.Left;
                int h = r.Bottom - r.Top;
                if (w >= 300 && h >= 200)
                {
                    return true;
                }
            }
        }

        if (string.Equals(cls, "Windows.UI.Core.CoreWindow", StringComparison.OrdinalIgnoreCase))
        {
            var titleBuf = new StringBuilder(128);
            NativeMethods.GetWindowText(fg, titleBuf, titleBuf.Capacity);
            string title = titleBuf.ToString();
            if (title.Contains("Task View", StringComparison.OrdinalIgnoreCase) ||
                title.Contains("任务视图", StringComparison.OrdinalIgnoreCase))
            {
                return true;
            }
        }

        return false;
    }

    private static void AttachTaskbarWindow(
        nint taskbarHwnd,
        Dictionary<nint, (IntRect Bounds, nint TaskbarHwnd, IntRect TaskbarBounds, TaskbarEdge Edge, List<WindowInfo> Windows)> monitors)
    {
        if (taskbarHwnd == 0)
        {
            return;
        }

        nint hMon = NativeMethods.MonitorFromWindow(taskbarHwnd, NativeMethods.MONITOR_DEFAULTTONEAREST);
        if (!monitors.TryGetValue(hMon, out var entry))
        {
            return;
        }

        if (!NativeMethods.GetWindowRect(taskbarHwnd, out NativeMethods.RECT tbRect))
        {
            return;
        }

        var rect = ToIntRect(tbRect);
        TaskbarEdge edge = rect.Top <= entry.Bounds.Top + 10 ? TaskbarEdge.Top : TaskbarEdge.Bottom;
        monitors[hMon] = (entry.Bounds, taskbarHwnd, rect, edge, entry.Windows);
    }

    private static uint ResolveHostedUwpPid(nint frameHwnd, uint framePid)
    {
        uint foundPid = 0;
        var childClass = new StringBuilder(128);
        NativeMethods.EnumChildWindows(frameHwnd, (nint child, nint _) =>
        {
            childClass.Clear();
            NativeMethods.GetClassName(child, childClass, childClass.Capacity);
            if (string.Equals(childClass.ToString(), "Windows.UI.Core.CoreWindow", StringComparison.OrdinalIgnoreCase))
            {
                NativeMethods.GetWindowThreadProcessId(child, out uint cpid);
                if (cpid != 0 && cpid != framePid)
                {
                    foundPid = cpid;
                    return false;
                }
            }
            return true;
        }, 0);
        return foundPid;
    }

    private string ResolveProcessName(uint pid)
    {
        if (pid == 0)
        {
            return string.Empty;
        }

        if (_pidNameCache.TryGetValue(pid, out string? cached))
        {
            return cached;
        }

        string name = string.Empty;
        nint hProc = NativeMethods.OpenProcess(NativeMethods.PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
        if (hProc != 0)
        {
            try
            {
                var sb = new StringBuilder(512);
                uint size = (uint)sb.Capacity;
                if (NativeMethods.QueryFullProcessImageName(hProc, 0, sb, ref size))
                {
                    name = Path.GetFileNameWithoutExtension(sb.ToString());
                }
            }
            finally
            {
                NativeMethods.CloseHandle(hProc);
            }
        }

        _pidNameCache[pid] = name;
        return name;
    }

    private static IntRect ToIntRect(NativeMethods.RECT r) => new(r.Left, r.Top, r.Right, r.Bottom);
}
