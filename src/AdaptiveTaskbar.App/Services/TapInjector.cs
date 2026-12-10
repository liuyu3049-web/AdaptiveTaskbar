using System.Runtime.InteropServices;
using AdaptiveTaskbar.App.Native;

namespace AdaptiveTaskbar.App.Services;

internal sealed record TapInjectionResult(bool Success, int HResult, string Message);

internal sealed class TapInjector
{
    public static readonly Guid ClsidTaskbarTapSite = new("A8D4F192-7C3E-4B85-9E12-6F0B4C8D2A11");

    public TapInjectionResult InjectIntoExplorer(string tapDllPath)
    {
        if (!File.Exists(tapDllPath))
        {
            return new TapInjectionResult(false, unchecked((int)0x80070002), $"找不到注入模块: {tapDllPath}");
        }

        nint taskbarHwnd = NativeMethods.FindWindow("Shell_TrayWnd", null);
        if (taskbarHwnd == 0)
        {
            return new TapInjectionResult(false, unchecked((int)0x80070490), "未找到 Windows 任务栏窗口 (Shell_TrayWnd)。");
        }

        NativeMethods.GetWindowThreadProcessId(taskbarHwnd, out uint explorerPid);
        if (explorerPid == 0)
        {
            return new TapInjectionResult(false, unchecked((int)0x80004005), "无法获取 explorer.exe 进程 ID。");
        }

        nint xamlMod = NativeMethods.LoadLibrary("Windows.UI.Xaml.dll");
        if (xamlMod == 0)
        {
            int err = Marshal.GetLastWin32Error();
            return new TapInjectionResult(false, err, $"无法加载 Windows.UI.Xaml.dll (Win32={err})。");
        }

        nint proc = NativeMethods.GetProcAddress(xamlMod, "InitializeXamlDiagnosticsEx");
        if (proc == 0)
        {
            return new TapInjectionResult(false, unchecked((int)0x8007007F), "Windows.UI.Xaml.dll 中未找到 InitializeXamlDiagnosticsEx。");
        }

        var initFn = Marshal.GetDelegateForFunctionPointer<NativeMethods.InitializeXamlDiagnosticsExDelegate>(proc);
        string fullPath = Path.GetFullPath(tapDllPath);

        int hr = initFn(
            "VisualDiagConnection1",
            explorerPid,
            string.Empty,
            fullPath,
            ClsidTaskbarTapSite,
            string.Empty);

        if (hr >= 0)
        {
            return new TapInjectionResult(true, hr, "已成功挂载到 Windows 11 任务栏。");
        }

        string hint = hr switch
        {
            unchecked((int)0x80070490) or unchecked((int)0x800401E3) =>
                "挂载被拒绝：可能 TranslucentTB 或其他任务栏美化工具正在占用 XAML 诊断通道，请先关闭它后点击“重新挂载任务栏”。",
            _ => $"挂载失败 (HRESULT=0x{hr:X8})。"
        };

        return new TapInjectionResult(false, hr, hint);
    }
}
