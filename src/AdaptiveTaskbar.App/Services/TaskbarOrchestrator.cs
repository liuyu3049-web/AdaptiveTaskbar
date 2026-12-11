using AdaptiveTaskbar.App.Native;
using AdaptiveTaskbar.Core.Ipc;
using AdaptiveTaskbar.Core.Models;
using AdaptiveTaskbar.Core.Sampling;
using AdaptiveTaskbar.Core.State;

namespace AdaptiveTaskbar.App.Services;

internal sealed class TaskbarOrchestrator : IDisposable
{
    private sealed class MonitorRuntimeState
    {
        public MonitorEvaluationKind Kind { get; set; } = MonitorEvaluationKind.Desktop;
        public TaskbarThemeMode CurrentTheme { get; set; } = TaskbarThemeMode.Default;
        public TaskbarThemeMode LastDesktopWallpaperTheme { get; set; } = TaskbarThemeMode.Dark;
        public TaskbarThemeMode PendingDesktopTheme { get; set; } = TaskbarThemeMode.Dark;
        public int PendingDesktopThemeHits { get; set; }
        public long LastDesktopSampleTick { get; set; }
        public long LastDesktopThemeFlipTick { get; set; }
        public RgbColor? LastSampledColor { get; set; }
        public ColorTransitionController Transition { get; set; }
        public TapCommandFrame? LastSentFrame { get; set; }

        public MonitorRuntimeState(int transitionMs, double minChangeDistance)
        {
            Transition = new ColorTransitionController(transitionMs, minChangeDistance);
        }
    }

    private sealed class TaskbarCreatedMessageWindow : NativeWindow
    {
        private readonly uint _taskbarCreatedMsg;
        private readonly Action _onTaskbarCreated;

        public TaskbarCreatedMessageWindow(Action onTaskbarCreated)
        {
            _onTaskbarCreated = onTaskbarCreated;
            _taskbarCreatedMsg = NativeMethods.RegisterWindowMessage("TaskbarCreated");
            CreateHandle(new CreateParams { Caption = "AdaptiveTaskbar_MsgHost" });
        }

        protected override void WndProc(ref Message m)
        {
            if (_taskbarCreatedMsg != 0 && (uint)m.Msg == _taskbarCreatedMsg)
            {
                _onTaskbarCreated();
            }
            base.WndProc(ref m);
        }
    }

    private readonly Win32WindowSnapshotProvider _snapshotProvider;
    private readonly GdiStripColorSampler _sampler;
    private readonly TapInjector _injector;
    private readonly TapPipeServer _pipeServer;
    private readonly string _tapDllPath;
    private readonly SynchronizationContext _uiContext;
    private readonly Dictionary<nint, MonitorRuntimeState> _monitorStates = new();

    private readonly List<nint> _winEventHooks = [];
    private readonly NativeMethods.WinEventDelegate _winEventCallback;
    private readonly TaskbarCreatedMessageWindow _messageWindow;

    private readonly System.Windows.Forms.Timer _coalesceTimer;
    private readonly System.Windows.Forms.Timer _pollTimer;
    private readonly System.Windows.Forms.Timer _animationTimer;
    private readonly System.Windows.Forms.Timer _recoveryTimer;
    private readonly System.Windows.Forms.Timer _attachWatchdogTimer;
    private readonly System.Windows.Forms.Timer _postConnectRefreshTimer;
    private int _attachRetryCount;
    private const int MaxAttachRetries = 25;

    private AppConfig _config;
    private HashSet<string> _excludedSet;
    private bool _disposed;

    public string? LastMaximizedProcessName { get; private set; }
    public event Action<string>? StatusMessage;

    public TaskbarOrchestrator(
        AppConfig config,
        string tapDllPath,
        Win32WindowSnapshotProvider snapshotProvider,
        GdiStripColorSampler sampler,
        TapInjector injector,
        TapPipeServer pipeServer)
    {
        _config = config;
        _excludedSet = new HashSet<string>(config.ExcludedProcesses, StringComparer.OrdinalIgnoreCase);
        _tapDllPath = tapDllPath;
        _snapshotProvider = snapshotProvider;
        _sampler = sampler;
        _injector = injector;
        _pipeServer = pipeServer;
        _uiContext = SynchronizationContext.Current ?? new WindowsFormsSynchronizationContext();

        _winEventCallback = OnWinEvent;
        _messageWindow = new TaskbarCreatedMessageWindow(ScheduleExplorerRecovery);

        _coalesceTimer = new System.Windows.Forms.Timer { Interval = 16 };
        _coalesceTimer.Tick += (_, _) =>
        {
            _coalesceTimer.Stop();
            EvaluateAndApply(forcePush: false);
        };

        _pollTimer = new System.Windows.Forms.Timer { Interval = Math.Max(100, config.PollIntervalMs) };
        _pollTimer.Tick += (_, _) => EvaluateAndApply(forcePush: false);

        _animationTimer = new System.Windows.Forms.Timer { Interval = 16 };
        _animationTimer.Tick += (_, _) => OnAnimationTick();

        _recoveryTimer = new System.Windows.Forms.Timer { Interval = 800 };
        _recoveryTimer.Tick += (_, _) =>
        {
            _recoveryTimer.Stop();
            ReattachAndRefresh();
        };

        _attachWatchdogTimer = new System.Windows.Forms.Timer { Interval = 1500 };
        _attachWatchdogTimer.Tick += (_, _) => OnAttachWatchdogTick();

        _postConnectRefreshTimer = new System.Windows.Forms.Timer { Interval = 1000 };
        _postConnectRefreshTimer.Tick += (_, _) =>
        {
            _postConnectRefreshTimer.Stop();
            EvaluateAndApply(forcePush: true);
        };

        _pipeServer.ClientConnected += () =>
        {
            _uiContext.Post(_ =>
            {
                if (!_disposed)
                {
                    _attachWatchdogTimer.Stop();
                    _attachRetryCount = 0;
                    EvaluateAndApply(forcePush: true);
                    _postConnectRefreshTimer.Stop();
                    _postConnectRefreshTimer.Start();
                }
            }, null);
        };
    }

    public TapInjectionResult Start()
    {
        _pipeServer.Start();
        InstallHooks();
        _attachRetryCount = 0;
        var result = _injector.InjectIntoExplorer(_tapDllPath);
        LogStartup($"Start inject: success={result.Success} hr=0x{result.HResult:X8} msg={result.Message}");
        EvaluateAndApply(forcePush: true);
        if (!_pipeServer.HasConnectedClient)
        {
            _attachWatchdogTimer.Start();
        }
        return result;
    }

    public TapInjectionResult ReattachAndRefresh()
    {
        _monitorStates.Clear();
        _attachRetryCount = 0;
        var result = _injector.InjectIntoExplorer(_tapDllPath);
        LogStartup($"Reattach inject: success={result.Success} hr=0x{result.HResult:X8} msg={result.Message}");
        StatusMessage?.Invoke(result.Message);
        EvaluateAndApply(forcePush: true);
        if (!_pipeServer.HasConnectedClient)
        {
            _attachWatchdogTimer.Start();
        }
        return result;
    }

    private void OnAttachWatchdogTick()
    {
        if (_disposed || _pipeServer.HasConnectedClient)
        {
            _attachWatchdogTimer.Stop();
            return;
        }

        var ttbs = System.Diagnostics.Process.GetProcessesByName("TranslucentTB");
        bool ttbRunning = ttbs.Length > 0;
        foreach (var p in ttbs)
        {
            p.Dispose();
        }
        if (ttbRunning)
        {
            _attachWatchdogTimer.Stop();
            return;
        }

        _attachRetryCount++;
        var result = _injector.InjectIntoExplorer(_tapDllPath);
        LogStartup($"Watchdog retry #{_attachRetryCount}: success={result.Success} hr=0x{result.HResult:X8} connected={_pipeServer.HasConnectedClient}");
        if (result.Success)
        {
            EvaluateAndApply(forcePush: true);
        }

        if (_attachRetryCount >= MaxAttachRetries)
        {
            _attachWatchdogTimer.Stop();
            if (!_pipeServer.HasConnectedClient)
            {
                StatusMessage?.Invoke(result.Message);
            }
        }
    }

    private static void LogStartup(string line)
    {
        try
        {
            string dir = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "AdaptiveTaskbar");
            Directory.CreateDirectory(dir);
            string logPath = Path.Combine(dir, "startup.log");

            if (File.Exists(logPath) && new FileInfo(logPath).Length > 64 * 1024)
            {
                string[] lines = File.ReadAllLines(logPath);
                int keep = Math.Min(lines.Length, 150);
                File.WriteAllLines(logPath, lines[^keep..]);
            }

            File.AppendAllText(
                logPath,
                $"[{DateTime.Now:yyyy-MM-dd HH:mm:ss.fff}] {line}{Environment.NewLine}");
        }
        catch
        {
            // ignore logging failures
        }
    }

    public void UpdateConfig(AppConfig config)
    {
        _config = config;
        _excludedSet = new HashSet<string>(config.ExcludedProcesses, StringComparer.OrdinalIgnoreCase);
        _pollTimer.Interval = Math.Max(100, config.PollIntervalMs);

        foreach (var state in _monitorStates.Values)
        {
            state.Transition = new ColorTransitionController(config.TransitionDurationMs, EffectiveMinDistance(config));
            state.LastSentFrame = null;
        }

        EvaluateAndApply(forcePush: true);
    }

    public void RestoreAll()
    {
        _pipeServer.SendAndDrainBrief(new TapCommandFrame(
            TapCommandType.RestoreAll,
            TaskbarAppearanceMode.Default,
            TaskbarThemeMode.Default,
            HideBorder: false,
            ColorArgb: 0,
            TargetHwnd: 0));
    }

    private void InstallHooks()
    {
        uint flags = NativeMethods.WINEVENT_OUTOFCONTEXT | NativeMethods.WINEVENT_SKIPOWNPROCESS;
        AddHook(NativeMethods.EVENT_SYSTEM_FOREGROUND, NativeMethods.EVENT_SYSTEM_FOREGROUND, flags);
        AddHook(NativeMethods.EVENT_SYSTEM_MOVESIZEEND, NativeMethods.EVENT_SYSTEM_MOVESIZEEND, flags);
        AddHook(NativeMethods.EVENT_SYSTEM_MINIMIZESTART, NativeMethods.EVENT_SYSTEM_MINIMIZEEND, flags);
        AddHook(NativeMethods.EVENT_OBJECT_DESTROY, NativeMethods.EVENT_OBJECT_HIDE, flags);
        AddHook(NativeMethods.EVENT_OBJECT_LOCATIONCHANGE, NativeMethods.EVENT_OBJECT_LOCATIONCHANGE, flags);
        AddHook(NativeMethods.EVENT_OBJECT_CLOAKED, NativeMethods.EVENT_OBJECT_UNCLOAKED, flags);
    }

    private void AddHook(uint minEvent, uint maxEvent, uint flags)
    {
        nint hook = NativeMethods.SetWinEventHook(minEvent, maxEvent, 0, _winEventCallback, 0, 0, flags);
        if (hook != 0)
        {
            _winEventHooks.Add(hook);
        }
    }

    private void OnWinEvent(nint hWinEventHook, uint eventType, nint hwnd, int idObject, int idChild, uint dwEventThread, uint dwmsEventTime)
    {
        if (_disposed || hwnd == 0 || idObject != NativeMethods.OBJID_WINDOW)
        {
            return;
        }

        if (!_coalesceTimer.Enabled)
        {
            _coalesceTimer.Start();
        }
    }

    private void ScheduleExplorerRecovery()
    {
        if (_disposed)
        {
            return;
        }
        _recoveryTimer.Stop();
        _recoveryTimer.Start();
    }

    private void EvaluateAndApply(bool forcePush)
    {
        if (_disposed)
        {
            return;
        }

        var snapshots = _snapshotProvider.CaptureAllMonitors();
        long nowMs = Environment.TickCount64;
        bool anyActiveAdaptive = false;
        bool anyAnimating = false;

        var activeHwnds = new HashSet<nint>(snapshots.Count);
        foreach (var snapshot in snapshots)
        {
            activeHwnds.Add(snapshot.TaskbarHwnd);
            if (!_monitorStates.TryGetValue(snapshot.TaskbarHwnd, out var state))
            {
                state = new MonitorRuntimeState(_config.TransitionDurationMs, EffectiveMinDistance(_config));
                _monitorStates[snapshot.TaskbarHwnd] = state;
            }

            if (!_config.Enabled)
            {
                var disabledEval = new MonitorEvaluationResult(MonitorEvaluationKind.Desktop, 0, null, FreezeSampling: false, OccludingRects: [], IsExcluded: false);
                ApplyDesktopStyle(snapshot, disabledEval, state, forcePush, enteringDesktop: false);
                continue;
            }

            var eval = MonitorStateEvaluator.Evaluate(snapshot, _excludedSet);
            if (!string.IsNullOrEmpty(eval.TargetProcessName) &&
                (eval.Kind == MonitorEvaluationKind.MaximizedAdaptive || eval.IsExcluded))
            {
                LastMaximizedProcessName = eval.TargetProcessName;
            }

            if (eval.Kind == MonitorEvaluationKind.FullscreenPaused)
            {
                state.Kind = MonitorEvaluationKind.FullscreenPaused;
                state.Transition.Reset();
                continue;
            }

            if (eval.Kind == MonitorEvaluationKind.Desktop)
            {
                bool enteringDesktop = state.Kind != MonitorEvaluationKind.Desktop;
                state.Kind = MonitorEvaluationKind.Desktop;
                state.CurrentTheme = TaskbarThemeMode.Default;
                state.LastSampledColor = null;
                state.Transition.Reset();
                ApplyDesktopStyle(snapshot, eval, state, forcePush, enteringDesktop);
                continue;
            }

            // MaximizedAdaptive
            bool enteringMaximized = state.Kind != MonitorEvaluationKind.MaximizedAdaptive;
            state.Kind = MonitorEvaluationKind.MaximizedAdaptive;

            if (!eval.FreezeSampling)
            {
                anyActiveAdaptive = true;
                var strip = DominantColorExtractor.ComputeSamplingStrip(
                    snapshot.MonitorBounds,
                    snapshot.TaskbarBounds,
                    snapshot.Edge);
                var sampled = _sampler.SampleStrip(strip, eval.OccludingRects);
                if (sampled.HasValue)
                {
                    var color = sampled.Value;
                    state.LastSampledColor = color;
                    state.CurrentTheme = LuminanceThemeDecider.DecideTheme(
                        color,
                        enteringMaximized ? TaskbarThemeMode.Default : state.CurrentTheme,
                        _config.LuminanceHighThreshold,
                        _config.LuminanceLowThreshold,
                        _config.LuminanceInitialThreshold);

                    state.Transition.SetTarget(color, nowMs, immediate: enteringMaximized);
                }
            }

            if (state.LastSampledColor.HasValue)
            {
                var currentColor = state.Transition.Tick(nowMs);
                if (state.Transition.IsAnimating)
                {
                    anyAnimating = true;
                }

                var frame = new TapCommandFrame(
                    TapCommandType.SetTaskbarStyle,
                    TaskbarAppearanceMode.Solid,
                    state.CurrentTheme,
                    HideBorder: !_config.ShowTaskbarDivider,
                    ColorArgb: currentColor.ToArgb(0xFF),
                    TargetHwnd: unchecked((ulong)snapshot.TaskbarHwnd));

                SendIfChanged(state, frame, forcePush);
            }
        }

        if (_monitorStates.Count > activeHwnds.Count)
        {
            foreach (nint staleHwnd in _monitorStates.Keys.Where(h => !activeHwnds.Contains(h)).ToList())
            {
                _monitorStates.Remove(staleHwnd);
            }
        }

        _pollTimer.Enabled = anyActiveAdaptive;
        _animationTimer.Enabled = anyAnimating;
    }

    private void ApplyDesktopStyle(
        MonitorSnapshot snapshot,
        MonitorEvaluationResult eval,
        MonitorRuntimeState state,
        bool forcePush,
        bool enteringDesktop)
    {
        long nowMs = Environment.TickCount64;
        if (_config.DesktopTextMode == DesktopTextMode.Auto && !eval.FreezeSampling)
        {
            bool shouldSample = forcePush || enteringDesktop || (nowMs - state.LastDesktopSampleTick >= 1500);
            if (shouldSample)
            {
                state.LastDesktopSampleTick = nowMs;
                var strip = DominantColorExtractor.ComputeSamplingStrip(
                    snapshot.MonitorBounds,
                    snapshot.TaskbarBounds,
                    snapshot.Edge);
                var sampled = _sampler.SampleStrip(strip, eval.OccludingRects);
                if (sampled.HasValue)
                {
                    // Wider deadband + confirmation + cooldown prevents live-wallpaper flicker
                    var candidate = LuminanceThemeDecider.DecideTheme(
                        sampled.Value,
                        state.LastDesktopWallpaperTheme,
                        highThreshold: 0.50,
                        lowThreshold: 0.30,
                        initialThreshold: 0.40);

                    if (candidate == state.LastDesktopWallpaperTheme)
                    {
                        state.PendingDesktopTheme = candidate;
                        state.PendingDesktopThemeHits = 0;
                    }
                    else if (forcePush || state.LastDesktopThemeFlipTick == 0)
                    {
                        state.LastDesktopWallpaperTheme = candidate;
                        state.PendingDesktopTheme = candidate;
                        state.PendingDesktopThemeHits = 0;
                        state.LastDesktopThemeFlipTick = nowMs;
                    }
                    else if (nowMs - state.LastDesktopThemeFlipTick >= 2500)
                    {
                        if (state.PendingDesktopTheme == candidate)
                        {
                            state.PendingDesktopThemeHits++;
                        }
                        else
                        {
                            state.PendingDesktopTheme = candidate;
                            state.PendingDesktopThemeHits = 1;
                        }

                        if (state.PendingDesktopThemeHits >= 2)
                        {
                            state.LastDesktopWallpaperTheme = candidate;
                            state.PendingDesktopThemeHits = 0;
                            state.LastDesktopThemeFlipTick = nowMs;
                        }
                    }
                }
            }
        }

        TaskbarThemeMode desktopTheme = _config.DesktopTextMode switch
        {
            DesktopTextMode.Auto => state.LastDesktopWallpaperTheme,
            DesktopTextMode.White => TaskbarThemeMode.Dark,
            DesktopTextMode.Black => TaskbarThemeMode.Light,
            _ => TaskbarThemeMode.Default
        };

        var frame = new TapCommandFrame(
            TapCommandType.SetTaskbarStyle,
            TaskbarAppearanceMode.Clear,
            desktopTheme,
            HideBorder: !_config.ShowTaskbarDivider,
            ColorArgb: 0x00000000u,
            TargetHwnd: unchecked((ulong)snapshot.TaskbarHwnd));

        SendIfChanged(state, frame, forcePush);
    }

    private void OnAnimationTick()
    {
        if (_disposed)
        {
            return;
        }

        long nowMs = Environment.TickCount64;
        bool stillAnimating = false;

        foreach (var (hwnd, state) in _monitorStates)
        {
            if (state.Kind != MonitorEvaluationKind.MaximizedAdaptive || !state.Transition.IsAnimating)
            {
                continue;
            }

            var color = state.Transition.Tick(nowMs);
            if (state.Transition.IsAnimating)
            {
                stillAnimating = true;
            }

            var frame = new TapCommandFrame(
                TapCommandType.SetTaskbarStyle,
                TaskbarAppearanceMode.Solid,
                state.CurrentTheme,
                HideBorder: !_config.ShowTaskbarDivider,
                ColorArgb: color.ToArgb(0xFF),
                TargetHwnd: unchecked((ulong)hwnd));

            SendIfChanged(state, frame, forcePush: false);
        }

        if (!stillAnimating)
        {
            _animationTimer.Stop();
        }
    }

    private static double EffectiveMinDistance(AppConfig config)
        => Math.Clamp(config.ColorChangeMinDistance, 0.5, 2.0);

    private void SendIfChanged(MonitorRuntimeState state, TapCommandFrame frame, bool forcePush)
    {
        if (!forcePush && state.LastSentFrame.HasValue && state.LastSentFrame.Value == frame)
        {
            return;
        }

        state.LastSentFrame = frame;
        _pipeServer.Send(frame);
    }

    public void Dispose()
    {
        if (_disposed)
        {
            return;
        }
        _disposed = true;

        _coalesceTimer.Dispose();
        _pollTimer.Dispose();
        _animationTimer.Dispose();
        _recoveryTimer.Dispose();
        _attachWatchdogTimer.Dispose();
        _postConnectRefreshTimer.Dispose();

        foreach (nint hook in _winEventHooks)
        {
            NativeMethods.UnhookWinEvent(hook);
        }
        _winEventHooks.Clear();

        _messageWindow.DestroyHandle();
        RestoreAll();
    }
}
