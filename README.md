# AdaptiveTaskbar

Windows 11 自适应任务栏美化工具（替代 TranslucentTB 运行，原生适配 Windows 11 26H2 顶部任务栏并兼容底部水平任务栏）。

## 核心功能

- **桌面纯透明**：无最大化窗口（及左右分屏未最大化、Win+Tab 多任务视图）时任务栏保持干净纯透明，支持自动根据壁纸明暗适配黑白文字。
- **最大化纯色无缝融合**：仅在窗口真正最大化时触发，根据任务栏停靠位置自动判断融合方向（任务栏在顶部时自动顶端融合，任务栏在底部时自动贴边底端融合，抗活动标签与浮窗遮挡干扰），以不透明纯色平滑过渡覆盖任务栏并隐藏顶/底分割线。
- **清爽消息提醒样式**：自动去除应用未读消息时的暗红方块底色，仅保留图标下方清晰的红色提醒短条。
- **无闪烁黑白文字自动切换**：通过 Windows 11 XAML 局部 `RequestedTheme` 仅切换任务栏文字与单色托盘图标（不改变开始菜单和系统全局深浅色），内置 WCAG 相对亮度滞回防抖。
- **可视化应用排除 & 稳定恢复**：右键托盘打开现代 Fluent 风格排除管理面板，一键开关排除应用；开始菜单/快捷设置等系统浮层打开时自动冻结颜色；真正全屏应用自动让路；开机启动与 `explorer.exe` 重启后自动重新挂载；退出时自动恢复任务栏默认外观。

## 使用说明

1. **先退出 TranslucentTB**（Windows 11 同一时间仅允许一个程序通过 XAML Diagnostics 挂载任务栏）。
2. 运行 `dist\AdaptiveTaskbar.App.exe`。
3. 右键系统托盘图标可开关自适应融合、开关自适应任务栏分割线、切换桌面文字颜色、管理应用排除列表、设置开机自启或重新挂载。
4. 配置文件默认位于 `%AppData%\AdaptiveTaskbar\config.json`（若程序同目录存在 `config.json` 则优先使用便携模式）。

## 从源码构建

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

产物输出至 `dist\` 目录（包含 `AdaptiveTaskbar.App.exe` 与 `TaskbarTap.dll`）。
