<p align="center">
  <img src="assets/logo.png" alt="AdaptiveTaskbar Logo" width="112" />
</p>

<h1 align="center">AdaptiveTaskbar</h1>

<p align="center">
  A lightweight Windows 11 adaptive taskbar utility — transparent on the desktop, seamless edge-color fusion with automatic black/white text for maximized windows.
</p>

<p align="center">
  <strong>English</strong> · <a href="README.zh-CN.md">简体中文</a>
</p>

---

## Features

- **Transparent Desktop Taskbar**: Keeps the taskbar cleanly transparent when viewing the desktop, snapped (non-maximized) windows, or `Win + Tab` Task View, with automatic wallpaper-aware black/white taskbar text and live-wallpaper flicker suppression.
- **Seamless Maximized Window Fusion**: Triggers only on truly maximized windows, automatically detecting whether the taskbar is docked at the top or bottom of the monitor and sampling the adjacent window edge (resistant to active tabs, browser borders, and floating popups) with smooth color transitions.
- **Flicker-Free Per-Taskbar Text & IME Icon Switching**: Uses Windows 11 XAML Diagnostics local `RequestedTheme` switching so taskbar text and monochrome tray icons switch cleanly between light and dark without altering the global Windows theme or Start menu, backed by WCAG relative luminance hysteresis. Also automatically classifies and inverts monochrome third-party IME/tray bitmap icons (such as WeType's `中`/`英`) while leaving colorful tray icons untouched.
- **Adaptive Taskbar Divider (Optional)**: Toggleable 1px separator line in the tray menu that automatically adapts its shade for both light and dark taskbars.
- **Clean Notification Indicators**: Removes the heavy dark-red tile background when an app flashes for unread messages (`RequestingAttention`), keeping only the crisp red indicator bar underneath the icon.
- **Visual App Exclusion Manager**: Built-in Windows 11 Fluent card-and-toggle panel in the system tray to exclude any app from color fusion with one click — no manual JSON editing required.
- **Multi-Monitor & Auto-Recovery**: Tracks each monitor independently, freezes sampling when system flyouts (Start menu, Quick Settings, Notification Center) open, pauses for true fullscreen apps, reattaches automatically on Windows boot or `explorer.exe` restarts, and restores the native taskbar cleanly on exit.

## Requirements

- **Windows 11** (x64, built and tested on Windows 11 26H2; supports both top and bottom horizontal taskbars)
- **[.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0)**
- **Exit TranslucentTB first**: Windows 11 allows only one XAML Diagnostics consumer attached to `explorer.exe` at a time.

## Quick Start

1. Download `AdaptiveTaskbar.App.exe` and `TaskbarTap.dll` (or the release zip) from the **[Releases](https://github.com/liuyu3049-web/AdaptiveTaskbar/releases)** page and place both files in the same folder.
2. Make sure **TranslucentTB** (or any other XAML taskbar mod) is closed.
3. Run `AdaptiveTaskbar.App.exe`.
4. Right-click the AdaptiveTaskbar icon in the system tray to:
   - Toggle adaptive fusion (`启用自适应融合`)
   - Toggle the adaptive 1px taskbar divider (`显示任务栏分割线`)
   - Choose desktop text color mode (`自动适配壁纸` / `白色文字` / `黑色文字` / `跟随系统主题`)
   - Open the visual App Exclusion Manager (`应用排除列表`)
   - Enable run at startup (`开机自启`) or reattach (`重新挂载任务栏`)

Configuration is saved to `%AppData%\AdaptiveTaskbar\config.json` (or `config.json` next to the `.exe` for portable mode).

## Building from Source

Prerequisites: [.NET 8 SDK](https://dotnet.microsoft.com/download/dotnet/8.0) and [LLVM-MinGW UCRT (x64)](https://github.com/mstorsjo/llvm-mingw/releases).

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

Build outputs are placed in `dist\`:
- `dist\AdaptiveTaskbar.App.exe`
- `dist\TaskbarTap.dll`

## Architecture

- **`src/AdaptiveTaskbar.Core`**: Platform-independent .NET 8 logic (dominant edge color extractor, WCAG luminance hysteresis decider, per-monitor Z-order state evaluator, color transition controller, 24-byte binary IPC protocol, JSON config store).
- **`src/AdaptiveTaskbar.App`**: WinForms tray app & orchestrator (WinEvent hooks, GDI strip sampler, secured per-session Named Pipe server, XAML Diagnostics injector with content-hash shadow copy, Fluent tray menu & Exclusion Manager UI).
- **`src/TaskbarTap`**: Zero-external-dependency C++20 x64 COM/WinRT TAP DLL injected into `explorer.exe` via `InitializeXamlDiagnosticsEx` to style `Taskbar.TaskbarFrame`, `BackgroundFill`, `BackgroundStroke`, `ScreenEdgeStroke`, `SystemTrayFrame`, and `RequestingAttention` surfaces on the UI thread.
