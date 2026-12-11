using System.Diagnostics;
using System.Drawing.Drawing2D;
using System.Text;
using AdaptiveTaskbar.App.Native;
using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.App.UI;

internal sealed class ExclusionManagerForm : Form
{
    private sealed class AppRowItem
    {
        public required string ProcessName { get; init; }
        public required string DisplayName { get; set; }
        public bool IsExcluded { get; set; }
        public bool IsRunning { get; set; }
        public Bitmap? IconBitmap { get; set; }
    }

    private sealed class FluentRoundedButton : Control
    {
        private readonly Color _normalBg;
        private readonly Color _hoverBg;
        private readonly Color _pressBg;
        private readonly Color _borderColor;
        private readonly Color _foreColor;
        private readonly bool _drawBorder;
        private bool _hovered;
        private bool _pressed;

        public FluentRoundedButton(
            string text,
            Color normalBg,
            Color hoverBg,
            Color pressBg,
            Color foreColor,
            Color borderColor,
            bool drawBorder)
        {
            Text = text;
            _normalBg = normalBg;
            _hoverBg = hoverBg;
            _pressBg = pressBg;
            _foreColor = foreColor;
            _borderColor = borderColor;
            _drawBorder = drawBorder;
            Cursor = Cursors.Hand;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            BackColor = Color.Transparent;
        }

        private int ScalePx(int px) => (int)Math.Round(px * (DeviceDpi / 96f));

        protected override void OnMouseEnter(EventArgs e) { base.OnMouseEnter(e); _hovered = true; Invalidate(); }
        protected override void OnMouseLeave(EventArgs e) { base.OnMouseLeave(e); _hovered = false; _pressed = false; Invalidate(); }
        protected override void OnMouseDown(MouseEventArgs e) { base.OnMouseDown(e); if (e.Button == MouseButtons.Left) { _pressed = true; Invalidate(); } }
        protected override void OnMouseUp(MouseEventArgs e) { base.OnMouseUp(e); _pressed = false; Invalidate(); }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;

            var rect = new Rectangle(0, 0, Width - 1, Height - 1);
            int radius = ScalePx(6);
            Color bg = _pressed ? _pressBg : (_hovered ? _hoverBg : _normalBg);

            using var path = FluentThemeHelper.CreateRoundedRectPath(rect, radius);
            using var brush = new SolidBrush(bg);
            g.FillPath(brush, path);

            if (_drawBorder)
            {
                using var pen = new Pen(_borderColor, 1f);
                g.DrawPath(pen, path);
            }

            TextRenderer.DrawText(
                g,
                Text,
                Font,
                rect,
                _foreColor,
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
        }
    }

    private sealed class FluentRoundedTextBox : Control
    {
        private readonly TextBox _inner;
        private readonly Color _surfaceBg;
        private readonly Color _borderColor;
        private readonly Color _focusBorderColor;
        private bool _focused;

        public event EventHandler? InputTextChanged;
        public event EventHandler? EnterPressed;

        public string InputText
        {
            get => _inner.Text;
            set => _inner.Text = value;
        }

        public FluentRoundedTextBox(string placeholder, Color surfaceBg, Color foreColor, Color borderColor, Color focusBorderColor)
        {
            _surfaceBg = surfaceBg;
            _borderColor = borderColor;
            _focusBorderColor = focusBorderColor;
            Cursor = Cursors.IBeam;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
            BackColor = Color.Transparent;

            _inner = new TextBox
            {
                BorderStyle = BorderStyle.None,
                BackColor = surfaceBg,
                ForeColor = foreColor,
                PlaceholderText = placeholder
            };
            _inner.TextChanged += (s, e) => InputTextChanged?.Invoke(this, e);
            _inner.GotFocus += (_, _) => { _focused = true; Invalidate(); };
            _inner.LostFocus += (_, _) => { _focused = false; Invalidate(); };
            _inner.KeyDown += (_, e) =>
            {
                if (e.KeyCode == Keys.Enter)
                {
                    e.SuppressKeyPress = true;
                    EnterPressed?.Invoke(this, EventArgs.Empty);
                }
            };

            Controls.Add(_inner);
            Click += (_, _) => _inner.Focus();
        }

        private int ScalePx(int px) => (int)Math.Round(px * (DeviceDpi / 96f));

        protected override void OnFontChanged(EventArgs e)
        {
            base.OnFontChanged(e);
            _inner.Font = Font;
            LayoutInner();
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            LayoutInner();
        }

        private void LayoutInner()
        {
            int padX = ScalePx(10);
            int textH = _inner.PreferredHeight;
            int y = Math.Max(ScalePx(3), (Height - textH) / 2);
            _inner.SetBounds(padX, y, Math.Max(20, Width - padX * 2), textH);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;

            var rect = new Rectangle(0, 0, Width - 1, Height - 1);
            int radius = ScalePx(6);

            using var path = FluentThemeHelper.CreateRoundedRectPath(rect, radius);
            using var brush = new SolidBrush(_surfaceBg);
            g.FillPath(brush, path);

            using var pen = new Pen(_focused ? _focusBorderColor : _borderColor, _focused ? 1.5f : 1f);
            g.DrawPath(pen, path);
        }
    }

    private sealed class FluentAppCardList : Control
    {
        private readonly VScrollBar _scrollBar;
        private readonly bool _dark;
        private List<AppRowItem> _items = [];
        private int _hoverIndex = -1;

        public event Action<AppRowItem>? ItemToggled;

        private const int CardHeight = 56;
        private const int CardGap = 8;

        public FluentAppCardList(bool dark)
        {
            _dark = dark;
            DoubleBuffered = true;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);

            _scrollBar = new VScrollBar
            {
                Dock = DockStyle.Right,
                Visible = false
            };
            _scrollBar.Scroll += (_, _) => Invalidate();
            Controls.Add(_scrollBar);
        }

        public void SetItems(List<AppRowItem> items)
        {
            _items = items;
            _hoverIndex = -1;
            UpdateScrollBar();
            Invalidate();
        }

        private int RowStride => ScalePx(CardHeight + CardGap);
        private int ScaledCardHeight => ScalePx(CardHeight);
        private int ScalePx(int px) => (int)Math.Round(px * (DeviceDpi / 96f));

        private void UpdateScrollBar()
        {
            int totalHeight = _items.Count * RowStride;
            int viewport = Math.Max(1, ClientSize.Height);
            if (totalHeight > viewport)
            {
                _scrollBar.Visible = true;
                _scrollBar.Minimum = 0;
                _scrollBar.Maximum = totalHeight;
                _scrollBar.LargeChange = viewport;
                _scrollBar.SmallChange = RowStride;
                int maxVal = Math.Max(0, totalHeight - viewport);
                if (_scrollBar.Value > maxVal) _scrollBar.Value = maxVal;
            }
            else
            {
                _scrollBar.Visible = false;
                _scrollBar.Value = 0;
            }
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            UpdateScrollBar();
        }

        protected override void OnMouseWheel(MouseEventArgs e)
        {
            base.OnMouseWheel(e);
            if (!_scrollBar.Visible) return;
            int maxVal = Math.Max(0, _scrollBar.Maximum - _scrollBar.LargeChange);
            int next = _scrollBar.Value - Math.Sign(e.Delta) * RowStride;
            _scrollBar.Value = Math.Clamp(next, 0, maxVal);
            Invalidate();
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            base.OnMouseMove(e);
            int idx = HitTest(e.Location);
            if (idx != _hoverIndex)
            {
                _hoverIndex = idx;
                Cursor = idx >= 0 ? Cursors.Hand : Cursors.Default;
                Invalidate();
            }
        }

        protected override void OnMouseLeave(EventArgs e)
        {
            base.OnMouseLeave(e);
            if (_hoverIndex != -1)
            {
                _hoverIndex = -1;
                Cursor = Cursors.Default;
                Invalidate();
            }
        }

        protected override void OnMouseClick(MouseEventArgs e)
        {
            base.OnMouseClick(e);
            if (e.Button != MouseButtons.Left) return;
            int idx = HitTest(e.Location);
            if (idx >= 0 && idx < _items.Count)
            {
                ItemToggled?.Invoke(_items[idx]);
            }
        }

        private int HitTest(Point p)
        {
            int rightLimit = _scrollBar.Visible ? ClientSize.Width - _scrollBar.Width : ClientSize.Width;
            if (p.X < 0 || p.X > rightLimit) return -1;
            int y = p.Y + _scrollBar.Value;
            int idx = y / RowStride;
            if (idx < 0 || idx >= _items.Count) return -1;
            int localY = y - idx * RowStride;
            return localY <= ScaledCardHeight ? idx : -1;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;

            Color canvasBg = _dark ? Color.FromArgb(32, 32, 36) : Color.FromArgb(243, 244, 248);
            Color cardBg = _dark ? Color.FromArgb(44, 44, 50) : Color.White;
            Color cardHover = _dark ? Color.FromArgb(52, 52, 60) : Color.FromArgb(249, 250, 253);
            Color cardBorder = _dark ? Color.FromArgb(62, 62, 70) : Color.FromArgb(228, 231, 238);
            Color titleFg = _dark ? Color.FromArgb(244, 244, 248) : Color.FromArgb(24, 27, 34);
            Color subFg = _dark ? Color.FromArgb(156, 160, 172) : Color.FromArgb(108, 115, 128);
            Color accent = _dark ? Color.FromArgb(96, 205, 255) : Color.FromArgb(0, 103, 192);
            Color toggleOffTrack = _dark ? Color.FromArgb(62, 62, 70) : Color.FromArgb(230, 233, 240);
            Color toggleOffBorder = _dark ? Color.FromArgb(130, 134, 146) : Color.FromArgb(148, 154, 166);
            Color badgeBg = _dark ? Color.FromArgb(58, 60, 72) : Color.FromArgb(234, 240, 250);

            g.Clear(canvasBg);

            int width = (_scrollBar.Visible ? ClientSize.Width - _scrollBar.Width - ScalePx(8) : ClientSize.Width) - ScalePx(2);

            if (_items.Count == 0)
            {
                using var emptyFont = new Font("Microsoft YaHei UI", 9.5f);
                TextRenderer.DrawText(
                    g,
                    "没有匹配的应用，可在上方输入进程名直接添加。",
                    emptyFont,
                    new Rectangle(0, ScalePx(40), Math.Max(100, width), ScalePx(36)),
                    subFg,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
                return;
            }

            using var titleFont = new Font("Microsoft YaHei UI", 9.5f, FontStyle.Bold);
            using var subFont = new Font("Microsoft YaHei UI", 8.2f);
            using var stateFont = new Font("Microsoft YaHei UI", 8.2f);

            int stride = RowStride;
            int cardH = ScaledCardHeight;
            int scrollY = _scrollBar.Value;

            for (int i = 0; i < _items.Count; i++)
            {
                int top = i * stride - scrollY;
                if (top + cardH < 0) continue;
                if (top > ClientSize.Height) break;

                var item = _items[i];
                var cardRect = new Rectangle(ScalePx(1), top, Math.Max(ScalePx(120), width), cardH);

                using var cardPath = FluentThemeHelper.CreateRoundedRectPath(cardRect, ScalePx(8));
                using (var fill = new SolidBrush(i == _hoverIndex ? cardHover : cardBg))
                {
                    g.FillPath(fill, cardPath);
                }
                using (var pen = new Pen(cardBorder, 1f))
                {
                    g.DrawPath(pen, cardPath);
                }

                int iconSize = ScalePx(26);
                var iconRect = new Rectangle(cardRect.Left + ScalePx(14), cardRect.Top + (cardH - iconSize) / 2, iconSize, iconSize);
                if (item.IconBitmap is not null)
                {
                    g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    g.DrawImage(item.IconBitmap, iconRect);
                }
                else
                {
                    using var badgePath = FluentThemeHelper.CreateRoundedRectPath(iconRect, ScalePx(6));
                    using var bBrush = new SolidBrush(badgeBg);
                    g.FillPath(bBrush, badgePath);
                    string letter = string.IsNullOrEmpty(item.DisplayName) ? "?" : item.DisplayName[..1].ToUpperInvariant();
                    TextRenderer.DrawText(g, letter, titleFont, iconRect, accent, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
                }

                int toggleW = ScalePx(40);
                int toggleH = ScalePx(20);
                var toggleRect = new Rectangle(cardRect.Right - ScalePx(16) - toggleW, cardRect.Top + (cardH - toggleH) / 2, toggleW, toggleH);

                int statusW = ScalePx(48);
                var statusRect = new Rectangle(toggleRect.Left - statusW - ScalePx(6), cardRect.Top, statusW, cardH);
                TextRenderer.DrawText(
                    g,
                    item.IsExcluded ? "已排除" : "融合中",
                    stateFont,
                    statusRect,
                    item.IsExcluded ? accent : subFg,
                    TextFormatFlags.Right | TextFormatFlags.VerticalCenter);

                using (var pillPath = FluentThemeHelper.CreateRoundedRectPath(toggleRect, toggleH / 2))
                {
                    if (item.IsExcluded)
                    {
                        using var onBrush = new SolidBrush(accent);
                        g.FillPath(onBrush, pillPath);
                    }
                    else
                    {
                        using var offBrush = new SolidBrush(toggleOffTrack);
                        using var offPen = new Pen(toggleOffBorder, 1f);
                        g.FillPath(offBrush, pillPath);
                        g.DrawPath(offPen, pillPath);
                    }
                }

                int knobSize = toggleH - ScalePx(6);
                int knobX = item.IsExcluded ? toggleRect.Right - knobSize - ScalePx(3) : toggleRect.Left + ScalePx(3);
                var knobRect = new Rectangle(knobX, toggleRect.Top + ScalePx(3), knobSize, knobSize);
                using (var knobBrush = new SolidBrush(item.IsExcluded ? (_dark ? Color.FromArgb(20, 22, 26) : Color.White) : (_dark ? Color.FromArgb(210, 214, 222) : Color.FromArgb(95, 102, 114))))
                {
                    g.FillEllipse(knobBrush, knobRect);
                }

                int textLeft = iconRect.Right + ScalePx(12);
                int textWidth = Math.Max(ScalePx(60), statusRect.Left - textLeft - ScalePx(8));
                var nameRect = new Rectangle(textLeft, cardRect.Top + ScalePx(9), textWidth, ScalePx(20));
                var procRect = new Rectangle(textLeft, cardRect.Top + ScalePx(30), textWidth, ScalePx(18));

                TextRenderer.DrawText(
                    g,
                    item.DisplayName,
                    titleFont,
                    nameRect,
                    titleFg,
                    TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);

                string subText = item.IsRunning ? $"{item.ProcessName}.exe" : $"{item.ProcessName}.exe · 未运行";
                TextRenderer.DrawText(
                    g,
                    subText,
                    subFont,
                    procRect,
                    subFg,
                    TextFormatFlags.Left | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
            }
        }
    }

    private readonly AppConfig _config;
    private readonly Action _onChanged;
    private readonly bool _dark;
    private readonly FluentRoundedTextBox _searchInput;
    private readonly FluentAppCardList _cardList;
    private readonly Label _footerLabel;
    private readonly Font _bodyFont;
    private readonly Font _titleFont;
    private readonly List<AppRowItem> _allItems = [];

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

        Color bg = _dark ? Color.FromArgb(32, 32, 36) : Color.FromArgb(243, 244, 248);
        Color inputBg = _dark ? Color.FromArgb(44, 44, 50) : Color.White;
        Color border = _dark ? Color.FromArgb(68, 68, 76) : Color.FromArgb(218, 222, 232);
        Color fg = _dark ? Color.FromArgb(244, 244, 248) : Color.FromArgb(24, 27, 34);
        Color mutedFg = _dark ? Color.FromArgb(158, 162, 174) : Color.FromArgb(100, 108, 120);

        Color accent = _dark ? Color.FromArgb(0, 120, 212) : Color.FromArgb(0, 103, 192);
        Color accentHover = _dark ? Color.FromArgb(20, 136, 224) : Color.FromArgb(16, 114, 204);
        Color accentPress = _dark ? Color.FromArgb(0, 98, 178) : Color.FromArgb(0, 88, 166);

        Color subtleBg = _dark ? Color.FromArgb(52, 52, 60) : Color.White;
        Color subtleHover = _dark ? Color.FromArgb(64, 64, 72) : Color.FromArgb(236, 239, 246);
        Color subtlePress = _dark ? Color.FromArgb(46, 46, 54) : Color.FromArgb(224, 228, 238);

        AutoScaleMode = AutoScaleMode.Dpi;
        AutoScaleDimensions = new SizeF(96F, 96F);
        Text = "应用排除管理";
        Icon = appIcon;
        FormBorderStyle = FormBorderStyle.Sizable;
        MinimumSize = new Size(480, 440);
        ClientSize = new Size(540, 560);
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        BackColor = bg;
        ForeColor = fg;
        _bodyFont = new Font("Microsoft YaHei UI", 9.5f);
        _titleFont = new Font("Microsoft YaHei UI", 13f, FontStyle.Bold);
        Font = _bodyFont;

        var root = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            ColumnCount = 1,
            RowCount = 4,
            Padding = new Padding(20, 16, 20, 16),
            BackColor = bg
        };
        root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 46));
        root.RowStyles.Add(new RowStyle(SizeType.Percent, 100f));
        root.RowStyles.Add(new RowStyle(SizeType.Absolute, 42));

        // 1. Header
        var headerPanel = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            AutoSize = true,
            ColumnCount = 1,
            RowCount = 2,
            Margin = new Padding(0, 0, 0, 12)
        };
        var titleLbl = new Label
        {
            Text = "应用排除管理",
            Font = _titleFont,
            ForeColor = fg,
            AutoSize = true,
            Margin = new Padding(0, 0, 0, 4)
        };
        var subLbl = new Label
        {
            Text = "开启开关后，该应用最大化时任务栏保持透明，不参与自适应变色。",
            ForeColor = mutedFg,
            AutoSize = true,
            MaximumSize = new Size(500, 0),
            Margin = new Padding(0)
        };
        headerPanel.Controls.Add(titleLbl, 0, 0);
        headerPanel.Controls.Add(subLbl, 0, 1);

        // 2. Uniform-height rounded search/add/refresh bar (all 34px tall, 6px corner radius)
        const int ControlHeight = 34;
        var bar = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            ColumnCount = 3,
            RowCount = 1,
            Margin = new Padding(0, 0, 0, 12)
        };
        bar.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));
        bar.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 74));
        bar.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 74));
        bar.RowStyles.Add(new RowStyle(SizeType.Absolute, ControlHeight));

        _searchInput = new FluentRoundedTextBox(
            "搜索应用，或输入进程名（如 vlc）添加…",
            inputBg,
            fg,
            border,
            accent)
        {
            Dock = DockStyle.Fill,
            Height = ControlHeight,
            Margin = new Padding(0, 0, 8, 0)
        };
        _searchInput.InputTextChanged += (_, _) => ApplyFilter();
        _searchInput.EnterPressed += (_, _) => AddManualFromSearchBox();

        var addBtn = new FluentRoundedButton("添加", accent, accentHover, accentPress, Color.White, accent, drawBorder: false)
        {
            Dock = DockStyle.Fill,
            Height = ControlHeight,
            Margin = new Padding(0, 0, 8, 0)
        };
        addBtn.Click += (_, _) => AddManualFromSearchBox();

        var refreshBtn = new FluentRoundedButton("刷新", subtleBg, subtleHover, subtlePress, fg, border, drawBorder: true)
        {
            Dock = DockStyle.Fill,
            Height = ControlHeight,
            Margin = new Padding(0)
        };
        refreshBtn.Click += (_, _) => LoadApps();

        bar.Controls.Add(_searchInput, 0, 0);
        bar.Controls.Add(addBtn, 1, 0);
        bar.Controls.Add(refreshBtn, 2, 0);

        // 3. Modern card list
        _cardList = new FluentAppCardList(_dark)
        {
            Dock = DockStyle.Fill,
            Margin = new Padding(0, 0, 0, 10)
        };
        _cardList.ItemToggled += OnItemToggled;

        // 4. Footer with matching rounded button
        var footer = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            ColumnCount = 2,
            RowCount = 1,
            Margin = new Padding(0, 4, 0, 0)
        };
        footer.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100f));
        footer.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 84));
        footer.RowStyles.Add(new RowStyle(SizeType.Absolute, ControlHeight));

        _footerLabel = new Label
        {
            Text = "点击任意开关立即保存并生效",
            ForeColor = mutedFg,
            Dock = DockStyle.Fill,
            TextAlign = ContentAlignment.MiddleLeft,
            Margin = new Padding(0, 0, 8, 0)
        };

        var closeBtn = new FluentRoundedButton("完成", subtleBg, subtleHover, subtlePress, fg, border, drawBorder: true)
        {
            Dock = DockStyle.Fill,
            Height = ControlHeight,
            Margin = new Padding(0)
        };
        closeBtn.Click += (_, _) => Close();

        footer.Controls.Add(_footerLabel, 0, 0);
        footer.Controls.Add(closeBtn, 1, 0);

        root.Controls.Add(headerPanel, 0, 0);
        root.Controls.Add(bar, 0, 1);
        root.Controls.Add(_cardList, 0, 2);
        root.Controls.Add(footer, 0, 3);
        Controls.Add(root);

        HandleCreated += (_, _) => FluentThemeHelper.ApplyRoundedCornersAndTheme(Handle, _dark);
        LoadApps();
    }

    private void LoadApps()
    {
        DisposeItemIcons();
        _allItems.Clear();

        var excludedSet = new HashSet<string>(_config.ExcludedProcesses, StringComparer.OrdinalIgnoreCase);
        var byProcess = new Dictionary<string, AppRowItem>(StringComparer.OrdinalIgnoreCase);

        var classBuf = new StringBuilder(128);
        NativeMethods.EnumWindows((nint hwnd, nint _) =>
        {
            if (!NativeMethods.IsWindowVisible(hwnd)) return true;

            long exStyle = NativeMethods.GetWindowLongPtr(hwnd, NativeMethods.GWL_EXSTYLE);
            if ((exStyle & NativeMethods.WS_EX_TOOLWINDOW) != 0) return true;

            classBuf.Clear();
            NativeMethods.GetClassName(hwnd, classBuf, classBuf.Capacity);
            string cls = classBuf.ToString();

            NativeMethods.GetWindowThreadProcessId(hwnd, out uint pid);
            if (string.Equals(cls, "ApplicationFrameWindow", StringComparison.OrdinalIgnoreCase))
            {
                uint hostedPid = FindHostedCoreWindowPid(hwnd, pid);
                if (hostedPid != 0) pid = hostedPid;
            }

            string exePath = ResolveProcessPath(pid);
            if (string.IsNullOrWhiteSpace(exePath)) return true;

            string procName = Path.GetFileNameWithoutExtension(exePath);
            if (string.IsNullOrWhiteSpace(procName) || SystemShellProcesses.Contains(procName)) return true;
            if (byProcess.ContainsKey(procName)) return true;

            string displayName = ResolveFriendlyAppName(exePath, procName);
            Bitmap? iconBmp = TryExtractAppIconBitmap(exePath);

            byProcess[procName] = new AppRowItem
            {
                ProcessName = procName,
                DisplayName = displayName,
                IsExcluded = excludedSet.Contains(procName),
                IsRunning = true,
                IconBitmap = iconBmp
            };

            return true;
        }, 0);

        foreach (string excludedProc in _config.ExcludedProcesses)
        {
            if (!byProcess.ContainsKey(excludedProc))
            {
                byProcess[excludedProc] = new AppRowItem
                {
                    ProcessName = excludedProc,
                    DisplayName = excludedProc,
                    IsExcluded = true,
                    IsRunning = false,
                    IconBitmap = null
                };
            }
        }

        _allItems.AddRange(byProcess.Values
            .OrderByDescending(i => i.IsExcluded)
            .ThenBy(i => i.DisplayName, StringComparer.OrdinalIgnoreCase));

        ApplyFilter();
    }

    private void ApplyFilter()
    {
        string query = _searchInput.InputText.Trim();
        var filtered = string.IsNullOrEmpty(query)
            ? _allItems.ToList()
            : _allItems.Where(i =>
                i.DisplayName.Contains(query, StringComparison.OrdinalIgnoreCase) ||
                i.ProcessName.Contains(query, StringComparison.OrdinalIgnoreCase)).ToList();

        _cardList.SetItems(filtered);
    }

    private void OnItemToggled(AppRowItem item)
    {
        item.IsExcluded = !item.IsExcluded;
        int idx = _config.ExcludedProcesses.FindIndex(p => string.Equals(p, item.ProcessName, StringComparison.OrdinalIgnoreCase));
        if (item.IsExcluded && idx < 0)
        {
            _config.ExcludedProcesses.Add(item.ProcessName);
            _footerLabel.Text = $"已排除 {item.DisplayName}，立即生效";
        }
        else if (!item.IsExcluded && idx >= 0)
        {
            _config.ExcludedProcesses.RemoveAt(idx);
            _footerLabel.Text = $"已恢复 {item.DisplayName} 自适应融合";
        }

        _onChanged();
        _cardList.Invalidate();
    }

    private void AddManualFromSearchBox()
    {
        string raw = _searchInput.InputText.Trim();
        if (raw.EndsWith(".exe", StringComparison.OrdinalIgnoreCase))
        {
            raw = raw[..^4].Trim();
        }
        if (string.IsNullOrWhiteSpace(raw)) return;

        var existing = _allItems.FirstOrDefault(i => string.Equals(i.ProcessName, raw, StringComparison.OrdinalIgnoreCase));
        if (existing is not null)
        {
            if (!existing.IsExcluded) OnItemToggled(existing);
            _searchInput.InputText = string.Empty;
            return;
        }

        _config.ExcludedProcesses.Add(raw);
        _onChanged();
        _searchInput.InputText = string.Empty;
        LoadApps();
        _footerLabel.Text = $"已添加排除 {raw}";
    }

    private static string ResolveFriendlyAppName(string exePath, string fallbackProcName)
    {
        try
        {
            var info = FileVersionInfo.GetVersionInfo(exePath);
            string? desc = info.FileDescription?.Trim();
            if (!string.IsNullOrWhiteSpace(desc) &&
                !desc.Equals("Application", StringComparison.OrdinalIgnoreCase))
            {
                return desc.Length > 20 ? desc[..20].TrimEnd() + "…" : desc;
            }
            string? product = info.ProductName?.Trim();
            if (!string.IsNullOrWhiteSpace(product))
            {
                return product.Length > 20 ? product[..20].TrimEnd() + "…" : product;
            }
        }
        catch
        {
            // ignore
        }
        return fallbackProcName;
    }

    private static Bitmap? TryExtractAppIconBitmap(string exePath)
    {
        try
        {
            using var icon = Icon.ExtractAssociatedIcon(exePath);
            return icon?.ToBitmap();
        }
        catch
        {
            return null;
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

    private static string ResolveProcessPath(uint pid)
    {
        if (pid == 0) return string.Empty;
        nint hProc = NativeMethods.OpenProcess(NativeMethods.PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
        if (hProc == 0) return string.Empty;
        try
        {
            var sb = new StringBuilder(512);
            uint size = (uint)sb.Capacity;
            return NativeMethods.QueryFullProcessImageName(hProc, 0, sb, ref size) ? sb.ToString() : string.Empty;
        }
        finally
        {
            NativeMethods.CloseHandle(hProc);
        }
    }

    private void DisposeItemIcons()
    {
        foreach (var item in _allItems)
        {
            item.IconBitmap?.Dispose();
            item.IconBitmap = null;
        }
    }

    protected override void Dispose(bool disposing)
    {
        if (disposing)
        {
            DisposeItemIcons();
            _titleFont.Dispose();
            _bodyFont.Dispose();
        }
        base.Dispose(disposing);
    }
}
