using System.Diagnostics;
using AdaptiveTaskbar.App.Services;
using AdaptiveTaskbar.App.UI;
using AdaptiveTaskbar.Core.Models;

namespace AdaptiveTaskbar.App;

internal static class Program
{
    private const string SingleInstanceMutexName = @"Local\AdaptiveTaskbar_SingleInstance";

    [STAThread]
    private static void Main()
    {
        using var mutex = new Mutex(initiallyOwned: true, SingleInstanceMutexName, out bool createdNew);
        if (!createdNew)
        {
            return;
        }

        ApplicationConfiguration.Initialize();

        string configPath = ResolveConfigPath();
        var config = AppConfigStore.Load(configPath);
        AppConfigStore.Save(configPath, config);

        string tapDllPath = Path.Combine(AppContext.BaseDirectory, "TaskbarTap.dll");

        using var pipeServer = new TapPipeServer();
        var snapshotProvider = new Win32WindowSnapshotProvider();
        var sampler = new GdiStripColorSampler();
        var injector = new TapInjector();
        using var orchestrator = new TaskbarOrchestrator(config, tapDllPath, snapshotProvider, sampler, injector, pipeServer);
        using var tray = new TrayIconController(configPath, config, orchestrator);

        AppDomain.CurrentDomain.ProcessExit += (_, _) =>
        {
            try { orchestrator.RestoreAll(); } catch { /* ignore */ }
        };

        bool translucentTbRunning = Process.GetProcessesByName("TranslucentTB").Length > 0;
        var injectResult = orchestrator.Start();

        if (translucentTbRunning && !injectResult.Success)
        {
            tray.ShowBalloon(
                "检测到 TranslucentTB 正在运行",
                "Windows 11 同一时间仅允许一个任务栏 XAML 美化工具挂载。请先退出 TranslucentTB，再右键托盘点击“重新挂载任务栏”。",
                ToolTipIcon.Warning);
        }
        else if (!injectResult.Success)
        {
            tray.ShowBalloon("任务栏挂载提示", injectResult.Message, ToolTipIcon.Warning);
        }

        Application.Run();
    }

    private static string ResolveConfigPath()
    {
        string portablePath = Path.Combine(AppContext.BaseDirectory, "config.json");
        if (File.Exists(portablePath))
        {
            return portablePath;
        }

        string appDataDir = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
            "AdaptiveTaskbar");
        return Path.Combine(appDataDir, "config.json");
    }
}
