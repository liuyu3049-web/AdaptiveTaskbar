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
    private readonly Dictionary<DesktopTextMode, ToolStripMenuItem> _desktopTextItems = new();
    private readonly Dictionary<BottomTaskbarSamplingMode, ToolStripMenuItem> _bottomFusionItems = new();
    private readonly ToolStripMenuItem _excludeRecentItem;
    private readonly ToolStripMenuItem _startupItem;
    private ExclusionManagerForm? _exclusionForm;

    public TrayIconController(string configPath, AppConfig config, TaskbarOrchestrator orchestrator)
    {
        _configPath = configPath;
        _config = config;
        _orchestrator = orchestrator;
        _appIcon = CreateFluentTrayIcon();

        _menu = CreateStyledMenu();

        _enabledItem = CreateMenuItem("启用自适应融合");
        _enabledItem.CheckOnClick = true;
        _enabledItem.Checked = _config.Enabled;
        _enabledItem.Click += (_, _) =>
        {
            _config.Enabled = _enabledItem.Checked;
            SaveAndApply();
        };

        var desktopStyleMenu = CreateMenuItem("桌面样式");
        StyleSubMenu(desktopStyleMenu);
        AddDesktopStyleOption(desktopStyleMenu, "完全透明 (Clear)", TaskbarAppearanceMode.Clear);
        AddDesktopStyleOption(desktopStyleMenu, "亚克力磨砂 (Acrylic)", TaskbarAppearanceMode.Acrylic);
        AddDesktopStyleOption(desktopStyleMenu, "轻透模糊 (Blur)", TaskbarAppearanceMode.Blur);
        AddDesktopStyleOption(desktopStyleMenu, "系统默认 (Default)", TaskbarAppearanceMode.Default);

        var desktopTextMenu = CreateMenuItem("桌面文字颜色");
        StyleSubMenu(desktopTextMenu);
        AddDesktopTextOption(desktopTextMenu, "自动适配壁纸（推荐）", DesktopTextMode.Auto);
        AddDesktopTextOption(desktopTextMenu, "白色文字", DesktopTextMode.White);
        AddDesktopTextOption(desktopTextMenu, "黑色文字", DesktopTextMode.Black);
        AddDesktopTextOption(desktopTextMenu, "跟随系统主题", DesktopTextMode.System);

        var bottomFusionMenu = CreateMenuItem("底端任务栏融合");
        StyleSubMenu(bottomFusionMenu);
        AddBottomFusionOption(bottomFusionMenu, "底端融合（窗口底边）", BottomTaskbarSamplingMode.BottomEdge);
        AddBottomFusionOption(bottomFusionMenu, "顶端融合（窗口顶边）", BottomTaskbarSamplingMode.TopEdge);

        var excludeMenu = CreateMenuItem("应用排除列表");
        StyleSubMenu(excludeMenu);
        _excludeRecentItem = CreateMenuItem("排除最近最大化应用");
        _excludeRecentItem.Click += (_, _) => ExcludeLastMaximizedApp();

        var manageExclusionsItem = CreateMenuItem("管理排除列表…");
        manageExclusionsItem.Click += (_, _) => OpenExclusionManager();

        excludeMenu.DropDownItems.Add(_excludeRecentItem);
        excludeMenu.DropDownItems.Add(manageExclusionsItem);

        _startupItem = CreateMenuItem("开机自启");
        _startupItem.CheckOnClick = true;
        _startupItem.Checked = StartupManager.IsEnabled();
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

        var reattachItem = CreateMenuItem("重新挂载任务栏");
        reattachItem.Click += (_, _) =>
        {
            var res = _orchestrator.ReattachAndRefresh();
            ShowBalloon("任务栏挂载", res.Message, res.Success ? ToolTipIcon.Info : ToolTipIcon.Warning);
        };

        var exitItem = CreateMenuItem("退出");
        exitItem.Click += (_, _) => Application.Exit();

        _menu.Items.Add(_enabledItem);
        _menu.Items.Add(desktopStyleMenu);
        _menu.Items.Add(desktopTextMenu);
        _menu.Items.Add(bottomFusionMenu);
        _menu.Items.Add(excludeMenu);
        _menu.Items.Add(new ToolStripSeparator());
        _menu.Items.Add(_startupItem);
        _menu.Items.Add(reattachItem);
        _menu.Items.Add(new ToolStripSeparator());
        _menu.Items.Add(exitItem);

        _menu.Opening += (_, _) =>
        {
            RefreshMenuTheme();
            RefreshDynamicMenuState();
        };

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

    private static ContextMenuStrip CreateStyledMenu()
    {
        bool dark = FluentThemeHelper.IsDarkMode();
        var menu = new ContextMenuStrip
        {
            ShowImageMargin = false,
            ShowCheckMargin = true,
            Font = new Font("Microsoft YaHei UI", 9.5f),
            Padding = new Padding(0, 6, 0, 6),
            Renderer = new ModernMenuRenderer(dark)
        };
        menu.Opened += (_, _) => FluentThemeHelper.ApplyRoundedCornersAndTheme(menu.Handle, FluentThemeHelper.IsDarkMode());
        return menu;
    }

    private static ToolStripMenuItem CreateMenuItem(string text)
    {
        return new ToolStripMenuItem(text)
        {
            AutoSize = false,
            Size = new Size(216, 32),
            Padding = new Padding(4, 2, 4, 2)
        };
    }

    private static void StyleSubMenu(ToolStripMenuItem parent)
    {
        if (parent.DropDown is ToolStripDropDownMenu dd)
        {
            dd.ShowImageMargin = false;
            dd.ShowCheckMargin = true;
            dd.Padding = new Padding(0, 6, 0, 6);
            dd.Opened += (_, _) =>
            {
                bool dark = FluentThemeHelper.IsDarkMode();
                dd.Renderer = new ModernMenuRenderer(dark);
                FluentThemeHelper.ApplyRoundedCornersAndTheme(dd.Handle, dark);
            };
        }
    }

    private void RefreshMenuTheme()
    {
        bool dark = FluentThemeHelper.IsDarkMode();
        _menu.Renderer = new ModernMenuRenderer(dark);
    }

    private void AddDesktopStyleOption(ToolStripMenuItem parent, string label, TaskbarAppearanceMode mode)
    {
        var item = CreateMenuItem(label);
        item.Checked = _config.DesktopStyle == mode;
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

    private void AddDesktopTextOption(ToolStripMenuItem parent, string label, DesktopTextMode mode)
    {
        var item = CreateMenuItem(label);
        item.Checked = _config.DesktopTextMode == mode;
        item.Click += (_, _) =>
        {
            _config.DesktopTextMode = mode;
            foreach (var kv in _desktopTextItems)
            {
                kv.Value.Checked = kv.Key == mode;
            }
            SaveAndApply();
        };
        _desktopTextItems[mode] = item;
        parent.DropDownItems.Add(item);
    }

    private void AddBottomFusionOption(ToolStripMenuItem parent, string label, BottomTaskbarSamplingMode mode)
    {
        var item = CreateMenuItem(label);
        item.Checked = _config.BottomTaskbarSamplingMode == mode;
        item.Click += (_, _) =>
        {
            _config.BottomTaskbarSamplingMode = mode;
            foreach (var kv in _bottomFusionItems)
            {
                kv.Value.Checked = kv.Key == mode;
            }
            SaveAndApply();
        };
        _bottomFusionItems[mode] = item;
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

    private void OpenExclusionManager()
    {
        if (_exclusionForm is not null && !_exclusionForm.IsDisposed)
        {
            _exclusionForm.Activate();
            return;
        }

        _exclusionForm = new ExclusionManagerForm(_config, SaveAndApply, _appIcon);
        _exclusionForm.FormClosed += (_, _) => _exclusionForm = null;
        _exclusionForm.Show();
    }

    private void SaveAndApply()
    {
        AppConfigStore.Save(_configPath, _config);
        _orchestrator.UpdateConfig(_config);
    }

    private static Icon CreateFluentTrayIcon()
    {
        // Render at 64x64 then downsample cleanly into 32x32 for crisp anti-aliased Win11 Fluent styling
        using var hiRes = new Bitmap(64, 64);
        using (var g = Graphics.FromImage(hiRes))
        {
            g.SmoothingMode = SmoothingMode.HighQuality;
            g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.Clear(Color.Transparent);

            // Outer translucent rounded glass tile
            var outerRect = new Rectangle(4, 6, 56, 52);
            using var outerPath = FluentThemeHelper.CreateRoundedRectPath(outerRect, 12);
            using var bgGrad = new LinearGradientBrush(
                outerRect,
                Color.FromArgb(235, 34, 42, 58),
                Color.FromArgb(245, 20, 26, 38),
                LinearGradientMode.Vertical);
            g.FillPath(bgGrad, outerPath);

            // Luminous adaptive top bar pill (cyan -> sky blue Fluent gradient)
            var topBarRect = new Rectangle(10, 12, 44, 14);
            using var topBarPath = FluentThemeHelper.CreateRoundedRectPath(topBarRect, 6);
            using var barGrad = new LinearGradientBrush(
                topBarRect,
                Color.FromArgb(255, 76, 201, 255),
                Color.FromArgb(255, 118, 168, 255),
                LinearGradientMode.Horizontal);
            g.FillPath(barGrad, topBarPath);

            // Subtle adaptive indicator dots inside top bar
            using var dotBrush = new SolidBrush(Color.FromArgb(230, 255, 255, 255));
            g.FillEllipse(dotBrush, 16, 16, 6, 6);
            g.FillEllipse(dotBrush, 25, 16, 6, 6);

            // Subtle inner window card below the top bar
            var cardRect = new Rectangle(10, 31, 44, 21);
            using var cardPath = FluentThemeHelper.CreateRoundedRectPath(cardRect, 6);
            using var cardBrush = new SolidBrush(Color.FromArgb(55, 255, 255, 255));
            g.FillPath(cardBrush, cardPath);

            // Crisp soft rim highlight
            using var rimPen = new Pen(Color.FromArgb(140, 175, 215, 255), 2.5f);
            g.DrawPath(rimPen, outerPath);
        }

        using var bmp32 = new Bitmap(32, 32);
        using (var g32 = Graphics.FromImage(bmp32))
        {
            g32.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g32.SmoothingMode = SmoothingMode.HighQuality;
            g32.DrawImage(hiRes, 0, 0, 32, 32);
        }

        nint hIcon = bmp32.GetHicon();
        try
        {
            using var temp = Icon.FromHandle(hIcon);
            return (Icon)temp.Clone();
        }
        finally
        {
            NativeMethods.DestroyIcon(hIcon);
        }
    }

    public void Dispose()
    {
        _exclusionForm?.Dispose();
        _notifyIcon.Visible = false;
        _notifyIcon.Dispose();
        _menu.Dispose();
        _appIcon.Dispose();
    }
}
