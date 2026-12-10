using System.Diagnostics;
using System.Text;
using AdaptiveTaskbar.App.Native;
using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.App.UI;

internal sealed class ExclusionManagerForm : Form
{
    private sealed record RunningAppItem(string ProcessName, string DisplayLabel)
    {
        public override string ToString() => DisplayLabel;
    }

    private readonly AppConfig _config;
    private readonly Action _onChanged;
    private readonly bool _dark;

    private readonly ListBox _runningList;
    private readonly ListBox _excludedList;
    private readonly TextBox _manualInput;
    private readonly Label _statusLabel;

    private static readonly HashSet<string> SystemShellProcesses = new(StringComparer.OrdinalIgnoreCase)
    {
        "explorer",
        "StartMenuExperienceHost",
        "SearchHost",
        "ShellExperienceHost",
        "Widgets",
        "TextInputHost",
        "ApplicationFrameHost",
        "AdaptiveTaskbar.App"
    };

    public ExclusionManagerForm(AppConfig config, Action onChanged, Icon appIcon)
    {
        _config = config;
        _onChanged = onChanged;
        _dark = FluentThemeHelper.IsDarkMode();

        Color bg = _dark ? Color.FromArgb(32, 32, 36) : Color.FromArgb(245, 247, 250);
        Color cardBg = _dark ? Color.FromArgb(43, 43, 48) : Color.White;
        Color fg = _dark ? Color.FromArgb(240, 240, 245) : Color.FromArgb(28, 30, 36);
        Color mutedFg = _dark ? Color.FromArgb(165, 168, 178) : Color.FromArgb(95, 102, 114);
        Color accent = _dark ? Color.FromArgb(0, 120, 212) : Color.FromArgb(0, 103, 192);
        Color subtleBtn = _dark ? Color.FromArgb(56, 56, 62) : Color.FromArgb(232, 236, 242);

        Text = "AdaptiveTaskbar — 应用排除管理";
        Icon = appIcon;
        FormBorderStyle = FormBorderStyle.FixedDialog;
        MaximizeBox = false;
        MinimizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(680, 460);
        BackColor = bg;
        ForeColor = fg;
        Font = new Font("Microsoft YaHei UI", 9.5f);

        var header = new Label
        {
            Text = "将应用加入排除列表后，该应用最大化时任务栏将保持桌面透明样式，不参与自适应变色。",
            Location = new Point(20, 16),
            Size = new Size(640, 24),
            ForeColor = mutedFg
        };

        var runningLabel = new Label
        {
            Text = "正在运行的应用（双击直接排除）",
            Location = new Point(20, 48),
            Size = new Size(280, 22),
            Font = new Font("Microsoft YaHei UI", 9.5f, FontStyle.Bold),
            ForeColor = fg
        };

        var excludedLabel = new Label
        {
            Text = "已排除的应用（双击取消排除）",
            Location = new Point(380, 48),
            Size = new Size(280, 22),
            Font = new Font("Microsoft YaHei UI", 9.5f, FontStyle.Bold),
            ForeColor = fg
        };

        _runningList = new ListBox
        {
            Location = new Point(20, 74),
            Size = new Size(280, 270),
            BackColor = cardBg,
            ForeColor = fg,
            BorderStyle = BorderStyle.FixedSingle,
            IntegralHeight = false
        };
        _runningList.DoubleClick += (_, _) => AddSelectedRunning();

        _excludedList = new ListBox
        {
            Location = new Point(380, 74),
            Size = new Size(280, 270),
            BackColor = cardBg,
            ForeColor = fg,
            BorderStyle = BorderStyle.FixedSingle,
            IntegralHeight = false
        };
        _excludedList.DoubleClick += (_, _) => RemoveSelectedExcluded();

        var addBtn = CreateFlatButton("排除 →", new Point(308, 160), new Size(64, 34), accent, Color.White);
        addBtn.Click += (_, _) => AddSelectedRunning();

        var removeBtn = CreateFlatButton("← 移除", new Point(308, 206), new Size(64, 34), subtleBtn, fg);
        removeBtn.Click += (_, _) => RemoveSelectedExcluded();

        var manualLabel = new Label
        {
            Text = "手动添加进程名：",
            Location = new Point(20, 362),
            Size = new Size(116, 26),
            TextAlign = ContentAlignment.MiddleLeft,
            ForeColor = mutedFg
        };

        _manualInput = new TextBox
        {
            Location = new Point(138, 361),
            Size = new Size(220, 28),
            BackColor = cardBg,
            ForeColor = fg,
            BorderStyle = BorderStyle.FixedSingle,
            PlaceholderText = "例如 vlc 或 code（不含 .exe）"
        };
        _manualInput.KeyDown += (_, e) =>
        {
            if (e.KeyCode == Keys.Enter)
            {
                e.SuppressKeyPress = true;
                AddManualProcess();
            }
        };

        var manualAddBtn = CreateFlatButton("添加", new Point(366, 360), new Size(66, 29), accent, Color.White);
        manualAddBtn.Click += (_, _) => AddManualProcess();

        var refreshBtn = CreateFlatButton("刷新列表", new Point(496, 360), new Size(80, 29), subtleBtn, fg);
        refreshBtn.Click += (_, _) => RefreshRunningApps();

        var closeBtn = CreateFlatButton("完成", new Point(586, 360), new Size(74, 29), subtleBtn, fg);
        closeBtn.Click += (_, _) => Close();

        _statusLabel = new Label
        {
            Text = "更改会自动保存并立即生效。",
            Location = new Point(20, 412),
            Size = new Size(640, 24),
            ForeColor = mutedFg
        };

        Controls.AddRange([
            header, runningLabel, excludedLabel,
            _runningList, _excludedList, addBtn, removeBtn,
            manualLabel, _manualInput, manualAddBtn, refreshBtn, closeBtn, _statusLabel
        ]);

        HandleCreated += (_, _) => FluentThemeHelper.ApplyRoundedCornersAndTheme(Handle, _dark);

        RefreshExcludedList();
        RefreshRunningApps();
    }

    private static Button CreateFlatButton(string text, Point location, Size size, Color backColor, Color foreColor)
    {
        var btn = new Button
        {
            Text = text,
            Location = location,
            Size = size,
            FlatStyle = FlatStyle.Flat,
            BackColor = backColor,
            ForeColor = foreColor,
            Cursor = Cursors.Hand
        };
        btn.FlatAppearance.BorderSize = 0;
        return btn;
    }

    private void RefreshExcludedList()
    {
        _excludedList.BeginUpdate();
        _excludedList.Items.Clear();
        foreach (string proc in _config.ExcludedProcesses.OrderBy(p => p, StringComparer.OrdinalIgnoreCase))
        {
            _excludedList.Items.Add(proc);
        }
        _excludedList.EndUpdate();
    }

    private void RefreshRunningApps()
    {
        var found = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var titleBuf = new StringBuilder(256);
        var classBuf = new StringBuilder(128);

        NativeMethods.EnumWindows((nint hwnd, nint _) =>
        {
            if (!NativeMethods.IsWindowVisible(hwnd))
            {
                return true;
            }

            long exStyle = NativeMethods.GetWindowLongPtr(hwnd, NativeMethods.GWL_EXSTYLE);
            if ((exStyle & NativeMethods.WS_EX_TOOLWINDOW) != 0)
            {
                return true;
            }

            titleBuf.Clear();
            NativeMethods.GetWindowText(hwnd, titleBuf, titleBuf.Capacity);
            string title = titleBuf.ToString().Trim();
            if (string.IsNullOrEmpty(title))
            {
                return true;
            }

            classBuf.Clear();
            NativeMethods.GetClassName(hwnd, classBuf, classBuf.Capacity);
            string cls = classBuf.ToString();

            NativeMethods.GetWindowThreadProcessId(hwnd, out uint pid);
            if (string.Equals(cls, "ApplicationFrameWindow", StringComparison.OrdinalIgnoreCase))
            {
                uint hostedPid = FindHostedCoreWindowPid(hwnd, pid);
                if (hostedPid != 0)
                {
                    pid = hostedPid;
                }
            }

            string procName = ResolveProcessName(pid);
            if (string.IsNullOrWhiteSpace(procName) || SystemShellProcesses.Contains(procName))
            {
                return true;
            }

            if (!found.ContainsKey(procName))
            {
                string shortTitle = title.Length > 24 ? title[..24] + "…" : title;
                found[procName] = $"{procName}  ({shortTitle})";
            }

            return true;
        }, 0);

        _runningList.BeginUpdate();
        _runningList.Items.Clear();
        foreach (var kv in found.OrderBy(k => k.Key, StringComparer.OrdinalIgnoreCase))
        {
            if (!_config.ExcludedProcesses.Any(p => string.Equals(p, kv.Key, StringComparison.OrdinalIgnoreCase)))
            {
                _runningList.Items.Add(new RunningAppItem(kv.Key, kv.Value));
            }
        }
        _runningList.EndUpdate();
    }

    private void AddSelectedRunning()
    {
        if (_runningList.SelectedItem is not RunningAppItem item)
        {
            return;
        }
        AddProcess(item.ProcessName);
    }

    private void AddManualProcess()
    {
        string raw = _manualInput.Text.Trim();
        if (raw.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
        {
            raw = raw[..^4].Trim();
        }
        if (string.IsNullOrWhiteSpace(raw))
        {
            return;
        }
        _manualInput.Clear();
        AddProcess(raw);
    }

    private void AddProcess(string procName)
    {
        if (_config.ExcludedProcesses.Any(p => string.Equals(p, procName, StringComparison.OrdinalIgnoreCase)))
        {
            _statusLabel.Text = $"{procName} 已在排除列表中。";
            return;
        }

        _config.ExcludedProcesses.Add(procName);
        _onChanged();
        RefreshExcludedList();
        RefreshRunningApps();
        _statusLabel.Text = $"已排除 {procName}，设置已立即生效。";
    }

    private void RemoveSelectedExcluded()
    {
        if (_excludedList.SelectedItem is not string proc)
        {
            return;
        }

        int idx = _config.ExcludedProcesses.FindIndex(p => string.Equals(p, proc, StringComparison.OrdinalIgnoreCase));
        if (idx >= 0)
        {
            _config.ExcludedProcesses.RemoveAt(idx);
            _onChanged();
            RefreshExcludedList();
            RefreshRunningApps();
            _statusLabel.Text = $"已移除 {proc}，恢复自适应融合。";
        }
    }

    private static uint FindHostedCoreWindowPid(nint frameHwnd, uint framePid)
    {
        uint found = 0;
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
                    found = cpid;
                    return false;
                }
            }
            return true;
        }, 0);
        return found;
    }

    private static string ResolveProcessName(uint pid)
    {
        if (pid == 0) return string.Empty;
        nint hProc = NativeMethods.OpenProcess(NativeMethods.PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
        if (hProc == 0) return string.Empty;
        try
        {
            var sb = new StringBuilder(512);
            uint size = (uint)sb.Capacity;
            return NativeMethods.QueryFullProcessImageName(hProc, 0, sb, ref size)
                ? Path.GetFileNameWithoutExtension(sb.ToString())
                : string.Empty;
        }
        finally
        {
            NativeMethods.CloseHandle(hProc);
        }
    }
}
