using System.Diagnostics;
using System.Drawing.Drawing2D;
using AdaptiveTaskbar.App.Native;
using AdaptiveTaskbar.App.Services;
using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.App.UI;

internal sealed class TrayIconController : IDisposable
{
    private readonly string _configPath;
    private readonly AppConfig _config;
    private readonly TaskbarOrchestrator _orchestrator;
    private readonly NotifyIcon _notifyIcon;
    private readonly Icon _appIcon;
    private readonly ContextMenuStrip _menu;

    private readonly ToolStripMenuItem _enabledItem;
    private readonly Dictionary<TaskbarAppearanceMode, ToolStripMenuItem> _desktopStyleItems = new();
    private readonly ToolStripMenuItem _excludeRecentItem;
    private readonly ToolStripMenuItem _startupItem;

    public TrayIconController(string configPath, AppConfig config, TaskbarOrchestrator orchestrator)
    {
        _configPath = configPath;
        _config = config;
        _orchestrator = orchestrator;
        _appIcon = CreateTrayIcon();
        _menu = new ContextMenuStrip();

        _enabledItem = new ToolStripMenuItem("启用自适应融合")
        {
            CheckOnClick = true,
            Checked = _config.Enabled
        };
        _enabledItem.Click += (_, _) =>
        {
            _config.Enabled = _enabledItem.Checked;
            SaveAndApply();
        };

        var desktopStyleMenu = new ToolStripMenuItem("桌面样式");
        AddDesktopStyleOption(desktopStyleMenu, "完全透明 (Clear)", TaskbarAppearanceMode.Clear);
        AddDesktopStyleOption(desktopStyleMenu, "亚克力 (Acrylic)", TaskbarAppearanceMode.Acrylic);
        AddDesktopStyleOption(desktopStyleMenu, "模糊 (Blur)", TaskbarAppearanceMode.Blur);
        AddDesktopStyleOption(desktopStyleMenu, "系统默认 (Default)", TaskbarAppearanceMode.Default);

        var excludeMenu = new ToolStripMenuItem("应用排除列表");
        _excludeRecentItem = new ToolStripMenuItem("排除最近最大化应用");
        _excludeRecentItem.Click += (_, _) => ExcludeLastMaximizedApp();

        var openConfigItem = new ToolStripMenuItem("管理排除列表（打开配置文件）");
        openConfigItem.Click += (_, _) => OpenConfigFile();

        excludeMenu.DropDownItems.Add(_excludeRecentItem);
        excludeMenu.DropDownItems.Add(openConfigItem);

        _startupItem = new ToolStripMenuItem("开机自启")
        {
            CheckOnClick = true,
            Checked = StartupManager.IsEnabled()
        };
        _startupItem.Click += (_, _) =>
        {
            try
            {
                StartupManager.SetEnabled(_startupItem.Checked);
            }
            catch (Exception ex)
            {
                ShowBalloon("开机自启设置失败", ex.Message, ToolTipIcon.Warning);
                _startupItem.Checked = StartupManager.IsEnabled();
            }
        };

        var reattachItem = new ToolStripMenuItem("重新挂载任务栏");
        reattachItem.Click += (_, _) =>
        {
            var res = _orchestrator.ReattachAndRefresh();
            ShowBalloon("任务栏挂载", res.Message, res.Success ? ToolTipIcon.Info : ToolTipIcon.Warning);
        };

        var exitItem = new ToolStripMenuItem("退出");
        exitItem.Click += (_, _) => Application.Exit();

        _menu.Items.Add(_enabledItem);
        _menu.Items.Add(desktopStyleMenu);
        _menu.Items.Add(excludeMenu);
        _menu.Items.Add(new ToolStripSeparator());
        _menu.Items.Add(_startupItem);
        _menu.Items.Add(reattachItem);
        _menu.Items.Add(new ToolStripSeparator());
        _menu.Items.Add(exitItem);

        _menu.Opening += (_, _) => RefreshDynamicMenuState();

        _notifyIcon = new NotifyIcon
        {
            Icon = _appIcon,
            Text = "AdaptiveTaskbar — 自适应任务栏",
            ContextMenuStrip = _menu,
            Visible = true
        };

        _orchestrator.StatusMessage += msg => ShowBalloon("AdaptiveTaskbar", msg, ToolTipIcon.Info);
    }

    public void ShowBalloon(string title, string text, ToolTipIcon icon)
    {
        _notifyIcon.ShowBalloonTip(3500, title, text, icon);
    }

    private void AddDesktopStyleOption(ToolStripMenuItem parent, string label, TaskbarAppearanceMode mode)
    {
        var item = new ToolStripMenuItem(label)
        {
            Checked = _config.DesktopStyle == mode
        };
        item.Click += (_, _) =>
        {
            _config.DesktopStyle = mode;
            foreach (var kv in _desktopStyleItems)
            {
                kv.Value.Checked = kv.Key == mode;
            }
            SaveAndApply();
        };
        _desktopStyleItems[mode] = item;
        parent.DropDownItems.Add(item);
    }

    private void RefreshDynamicMenuState()
    {
        string? proc = _orchestrator.LastMaximizedProcessName;
        if (string.IsNullOrWhiteSpace(proc))
        {
            _excludeRecentItem.Text = "排除最近最大化应用（暂无）";
            _excludeRecentItem.Enabled = false;
        }
        else
        {
            bool alreadyExcluded = _config.ExcludedProcesses.Any(p => string.Equals(p, proc, StringComparison.OrdinalIgnoreCase));
            _excludeRecentItem.Text = alreadyExcluded ? $"取消排除 {proc}" : $"排除 {proc}";
            _excludeRecentItem.Enabled = true;
        }
    }

    private void ExcludeLastMaximizedApp()
    {
        string? proc = _orchestrator.LastMaximizedProcessName;
        if (string.IsNullOrWhiteSpace(proc))
        {
            return;
        }

        int existingIdx = _config.ExcludedProcesses.FindIndex(p => string.Equals(p, proc, StringComparison.OrdinalIgnoreCase));
        if (existingIdx >= 0)
        {
            _config.ExcludedProcesses.RemoveAt(existingIdx);
            ShowBalloon("排除列表已更新", $"已恢复对 {proc} 的自适应融合。", ToolTipIcon.Info);
        }
        else
        {
            _config.ExcludedProcesses.Add(proc);
            ShowBalloon("排除列表已更新", $"已排除 {proc}（最大化时保持桌面样式）。", ToolTipIcon.Info);
        }

        SaveAndApply();
    }

    private void OpenConfigFile()
    {
        AppConfigStore.Save(_configPath, _config);
        try
        {
            Process.Start(new ProcessStartInfo
            {
                FileName = _configPath,
                UseShellExecute = true
            });
        }
        catch (Exception ex)
        {
            ShowBalloon("无法打开配置文件", ex.Message, ToolTipIcon.Warning);
        }
    }

    private void SaveAndApply()
    {
        AppConfigStore.Save(_configPath, _config);
        _orchestrator.UpdateConfig(_config);
    }

    private static Icon CreateTrayIcon()
    {
        using var bmp = new Bitmap(32, 32);
        using var g = Graphics.FromImage(bmp);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.Clear(Color.Transparent);

        // Top half: light blue-white adaptive bar; Bottom half: deep navy desktop
        using var topBrush = new SolidBrush(Color.FromArgb(255, 226, 238, 252));
        using var bottomBrush = new SolidBrush(Color.FromArgb(255, 24, 42, 74));
        using var borderPen = new Pen(Color.FromArgb(230, 110, 175, 255), 2f);

        g.FillRectangle(topBrush, 3, 4, 26, 10);
        g.FillRectangle(bottomBrush, 3, 14, 26, 14);
        g.DrawRectangle(borderPen, 3, 4, 26, 24);

        nint hIcon = bmp.GetHicon();
        return Icon.FromHandle(hIcon);
    }

    public void Dispose()
    {
        _notifyIcon.Visible = false;
        _notifyIcon.Dispose();
        _menu.Dispose();
        _appIcon.Dispose();
    }
}
