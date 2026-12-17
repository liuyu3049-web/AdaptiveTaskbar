<p align="center">
  <img src="assets/logo.png" alt="AdaptiveTaskbar Logo" width="112" />
</p>

<h1 align="center">AdaptiveTaskbar</h1>

<p align="center">
  轻量级 Windows 11 自适应任务栏美化工具 —— 桌面保持纯透明，窗口最大化时自动无缝融合边缘纯色并智能切换黑白文字。
</p>

<p align="center">
  <a href="README.md">English</a> · <strong>简体中文</strong>
</p>

---

## 核心功能

- **桌面纯透明**：无最大化窗口（含左右分屏未最大化、按 `Win + Tab` 打开多任务视图）时任务栏保持干净纯透明；支持自动根据壁纸明暗适配黑白文字，并内置动态壁纸防抖。
- **最大化纯色无缝融合**：仅在窗口真正最大化时触发，根据任务栏实际停靠位置自动判断融合方向（顶部任务栏自动顶端融合，底部任务栏自动贴边底端融合，抗活动标签、浏览器内描边与浮窗遮挡干扰），以不透明纯色平滑过渡覆盖任务栏。
- **无闪烁黑白文字与输入法图标自动切换**：通过 Windows 11 XAML Diagnostics 局部 `RequestedTheme` 仅切换任务栏文字与单色托盘图标（不改变开始菜单和系统全局深浅色），内置 WCAG 相对亮度滞回防抖；同时自动识别并对第三方输入法等纯黑/纯白单色位图托盘图标（如微信输入法「中/英」）进行反色适配，彩色托盘图标保持原样。
- **自适应任务栏分割线（可选）**：托盘菜单一键开关 1px 任务栏分割线，并随深浅任务栏自动适配柔和浅白/深灰细线。
- **清爽消息提醒样式**：自动去除应用未读消息提醒（`RequestingAttention`）时的暗红方块底色与红框，仅保留图标下方清晰的红色提醒短条。
- **可视化应用排除管理**：托盘内置现代 Windows 11 Fluent 卡片开关面板，一键排除任意应用，无需手动编辑 JSON。
- **多屏独立适配 & 稳定恢复**：各显示器独立跟踪最大化窗口；开始菜单/快捷设置等系统浮层打开时自动冻结采样；真正全屏应用自动让路；开机启动与 `explorer.exe` 重启后自动重新挂载；退出时自动恢复任务栏默认外观。

## 运行环境

- **Windows 11**（x64，支持原生顶部与底部水平任务栏）
- **[.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0)**
- **请先退出 TranslucentTB**：Windows 11 同一时间仅允许一个程序通过 XAML Diagnostics 挂载任务栏。

## 快速开始

1. 前往 **[Releases](https://github.com/liuyu3049-web/AdaptiveTaskbar/releases)** 页面下载 `AdaptiveTaskbar.App.exe` 与 `TaskbarTap.dll`（或压缩包），将两个文件放在同一目录。
2. 确保已退出 **TranslucentTB** 或其他同类任务栏 XAML 美化工具。
3. 双击运行 `AdaptiveTaskbar.App.exe`。
4. 右键系统托盘图标可进行设置：
   - 开关自适应融合
   - 开关自适应任务栏分割线
   - 切换桌面文字颜色（自动适配壁纸 / 白色文字 / 黑色文字 / 跟随系统主题）
   - 打开可视化应用排除管理面板
   - 设置开机自启或重新挂载任务栏

配置文件默认位于 `%AppData%\AdaptiveTaskbar\config.json`（若程序同目录存在 `config.json` 则优先使用便携模式）。

## 从源码构建

需要安装 [.NET 8 SDK](https://dotnet.microsoft.com/download/dotnet/8.0) 与 [LLVM-MinGW UCRT (x64)](https://github.com/mstorsjo/llvm-mingw/releases)：

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

构建产物输出至 `dist\` 目录（仅包含以下两个文件）：
- `dist\AdaptiveTaskbar.App.exe`
- `dist\TaskbarTap.dll`
