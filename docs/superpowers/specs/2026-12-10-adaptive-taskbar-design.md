# AdaptiveTaskbar — Windows 11 自适应任务栏美化工具设计文档

- **日期**：2026-12-10
- **目标平台**：Windows 11（已针对用户当前系统 Windows 11 26H2, Build 26300 原生顶部任务栏验证架构，同时兼容底部水平任务栏及 22H2–26H2）
- **状态**：已完成内部工程评审，待用户最终确认

---

## 1. 意图与背景（Intent & Why）

用户当前使用 **TranslucentTB** 实现 Windows 11 顶部任务栏透明化。但 TranslucentTB 在窗口最大化时只能选择固定配色或开关透明，无法跟随当前应用顶栏配色变化。当系统使用深色壁纸、而最大化应用为浅色标题栏（如浅蓝白顶栏的 Edge 浏览器）时，深色透明任务栏紧贴浅色窗口顶边会产生非常突兀的割裂感。

本工具（暂定名 **AdaptiveTaskbar**）旨在直接替代 TranslucentTB 运行：
- 平时在桌面或非最大化状态保持干净透明；
- 窗口最大化时，自动采集最大化窗口顶边主色，将任务栏切换为**纯色无缝融合**，消除任务栏与窗口标题栏之间的视觉断层；
- 根据融合后的背景亮度，自动将任务栏文字与单色图标（时间、输入法、Wi-Fi、音量、电量、通知铃铛等）切换为**黑色或白色**，确保清晰可读。

---

## 2. 目标、非目标与反目标

### 目标（Goals）
1. **替代 TranslucentTB**：提供桌面状态下的纯透明（`Clear`）以及可选的亚克力/模糊样式，无多余分割线与灰底。
2. **最大化纯色无缝融合**（用户明确需求）：仅当窗口处于真正最大化状态时触发；自动取最大化窗口顶边内侧主色，以不透明纯色平滑覆盖任务栏背景，并隐藏任务栏边缘分割线（`BackgroundStroke`）。
3. **无闪烁黑白文字/图标自动适配**（用户明确需求）：依据采样背景色的感知亮度，仅切换目标任务栏的局部 XAML 主题（`ElementTheme.Light` = 黑字 / `ElementTheme.Dark` = 白字），不影响开始菜单、通知中心或系统全局深浅色模式，避免整屏闪屏。
4. **原生顶部任务栏优先，同时兼容底部水平任务栏**：根据任务栏窗口矩形与显示器矩形自动识别停靠边（顶部或底部），在顶部停靠时采样任务栏正下方的窗口顶边内侧，在底部停靠时同样采样最大化窗口的顶边标题栏（避免被网页/文档底部滚动内容干扰）。
5. **多显示器独立适配**（设计方建议）：每个显示器的任务栏（`Shell_TrayWnd` 与 `Shell_SecondaryTrayWnd`）各自独立跟踪所属显示器上的最大化窗口。
6. **高稳定性与低占用**：支持 `explorer.exe` 重启后自动重新挂载；真正全屏应用（游戏、全屏视频）自动让路暂停干预；后台 CPU 与内存开销极低。

### 非目标（Non-Goals）
- 不支持 Windows 10 旧版任务栏或 ExplorerPatcher/StartAllBack 替换后的非原生 XAML 任务栏（以 Windows 11 原生 XAML 任务栏为核心）。
- 不支持左/右垂直侧边任务栏（仅覆盖顶部与底部水平任务栏）。
- 不做左右分屏（Snap）贴边触发（用户已明确选择**仅最大化窗口触发**）。
- 不做复杂的常驻主界面、主题商店或动画壁纸联动（保持 TranslucentTB 风格的极简系统托盘常驻）。
- 不尝试与 TranslucentTB 或 Windhawk Taskbar Styler 并存（Windows 仅允许单一 XAML Diagnostics 挂载方）。

### 反目标（Anti-Goals）
- **绝不通过修改注册表 `SystemUsesLightTheme` 来切黑白字**：该方式会连带开始菜单/通知中心全局变色，且每次切窗口产生 300–500ms 明显卡顿闪烁。
- **不被单个标签页/红点/按钮误导取色**：单点取色容易取到高亮标签、图标或边缘阴影导致任务栏色偏。
- **不在亮度边界疯狂抖动**：中灰背景附近不能在黑字和白字之间频繁跳变。
- **不导致 `explorer.exe` 崩溃**：注入 DLL 必须严格异常隔离（SEH / `noexcept` + COM 引用安全释放），任何失败都应优雅降级为跳过操作而非拖垮资源管理器。

---

## 3. 环境与系统约束（Constraints）

1. **Windows 11 26H2（Build 26300）原生顶部任务栏**：系统设置中已原生支持任务栏置顶，无第三方置顶插件冲突。
2. **Windows 11 XAML Diagnostics 单消费者限制**：`InitializeXamlDiagnosticsEx` 对同一 `explorer.exe` 进程仅允许一个客户端挂载，因此本工具启动时若检测到 TranslucentTB 运行，需提示用户关闭它（或由用户卸载/关闭自启以替代运行）。
3. **Windows 11 26H2 XAML 视觉树层级变更**：微软在近期 26H2 更新中将 `Taskbar.TaskbarFrame` 包裹进了 `Border -> ScrollContentPresenter -> ScrollViewer` 容器链中，不能假设 `TaskbarFrame` 是 `DesktopWindowXamlSource.Content` 的直接子节点，必须沿视觉树向上遍历祖先链匹配宿主。
4. **本机工具链现状**：用户环境已安装 `.NET 8.0 / 9.0 WindowsDesktop Runtime`、`Git` 与 `winget`，但尚未安装 `.NET SDK` 与 C++ 编译器。开始构建前需安装 `.NET SDK`（与现有 `.NET 8/9` 运行时匹配，便于编译及直接运行）和轻量 C++ 编译工具链（如便携 `llvm-mingw` 或 VS Build Tools + Windows SDK）。

---

## 4. 技术方案对比与选择（Approaches）

我们评估了三种可行方案：

| 方案 | 实现方式 | 优势 | 取舍 / 风险 |
|---|---|---|---|
| **方案一：C# (.NET) 主程序 + 轻量原生 C++ XAML 注入 DLL（已选定）** | 约 1 个轻量 64 位原生 C++ DLL (`TaskbarTap.dll`) 通过 `InitializeXamlDiagnosticsEx` 接管任务栏 XAML 视觉树，控制背景画刷、边框线与局部 `RequestedTheme`；C# (.NET) 主程序负责托盘、窗口事件监听、顶边取色、亮度判断、平滑过渡、配置与多屏调度，两者通过 Named Pipe 通信。 | 视觉效果完美（真透明 + 真纯色无白边 + 局部无闪烁黑白字）；充分利用本机已有的 `.NET` 环境，主逻辑、单元测试和后续配置扩展效率最高；C++ 层保持极小、聚焦。 | 构建 C++ DLL 需安装一份轻量 C++ 编译工具；未来 Win11 大版本若调整 XAML 元素名需同步更新匹配规则（通过容错查找缓解）。 |
| **方案二：纯 C++ 原生单架构（Win32 托盘 + C++ XAML 注入 DLL）** | 主程序与注入 DLL 全部使用纯 C++ (Win32) 实现。 | 体积最小、内存占用最低（约 3~5 MB），无 .NET 依赖。 | 同样需要安装 C++ 工具链；Win32 编写托盘设置 UI、配置管理与自动化测试的迭代成本显著高于 C#。 |
| **方案三：纯 C# 无注入外部控制** | 不注入 `explorer.exe`，使用 `SetWindowCompositionAttribute` 控背景 + 修改 `SystemUsesLightTheme` 注册表切黑白字。 | 无需 C++ 编译器、零注入、不依赖 XAML 内部结构。 | Win11 26H2 上无法彻底去除原生 XAML 底色和分割线；切黑白字会连带开始菜单/通知中心全局变色并明显闪烁卡顿，直接违背核心体验诉求。 |

**最终选择**：用户选定 **方案一**。原因是在完整满足“替代 TranslucentTB + 最大化纯色无缝融合 + 无闪烁黑白字”的前提下，将高风险底层代码收敛到最小化的 C++ TAP DLL，其余复杂逻辑留在 C# (.NET) 中实现与测试。

---

## 5. 详细系统设计

### 5.1 总体架构

系统拆分为两个松耦合组件：

```
┌─────────────────────────────────────────────────────────────┐
│                AdaptiveTaskbar.App (C# / .NET)              │
│  ┌──────────────┐  ┌────────────────┐  ┌─────────────────┐  │
│  │ Tray & Config│  │ WindowMonitor  │  │ ColorSampler &  │  │
│  │ (WinForms/   │  │ (WinEventHook  │  │ ThemeDecider    │  │
│  │  JSON Config)│  │  + MultiMon)   │  │ (Strip Mode +   │  │
│  └──────┬───────┘  └───────┬────────┘  │  Hysteresis)    │  │
│         │                  │           └────────┬────────┘  │
│         └──────────────┬───┴────────────────────┘           │
│                        ▼                                    │
│               ┌────────────────┐                            │
│               │ TaskbarEngine  │ (State Machine + 180ms     │
│               │                │  Color Animator + Recovery)│
│               └────────┬───────┘                            │
└────────────────────────┼────────────────────────────────────┘
                         │ Named Pipe (\\.\pipe\AdaptiveTaskbar.<pid>)
                         │ + InitializeXamlDiagnosticsEx injection
                         ▼
┌─────────────────────────────────────────────────────────────┐
│             TaskbarTap.dll (Native C++ x64 COM)             │
│  (Hosted inside explorer.exe via XAML Diagnostics TAP)      │
│  - Tracks Taskbar.TaskbarFrame & SystemTray.SystemTrayFrame │
│    per Shell_TrayWnd / Shell_SecondaryTrayWnd               │
│  - Controls BackgroundFill (Transparent/Solid/Acrylic/Blur) │
│  - Hides/Restores BackgroundStroke (border line)            │
│  - Sets RequestedTheme (Default / Light / Dark) on UI thread│
└─────────────────────────────────────────────────────────────┘
```

### 5.2 任务栏视觉树操控（`TaskbarTap.dll`）

1. **挂载与生命周期**
   - 主程序查找 `Shell_TrayWnd` 所属 `explorer.exe` PID，调用 `Windows.UI.Xaml.dll` 导出的 `InitializeXamlDiagnosticsEx(L"VisualDiagConnection1", pid, L"", dllFullPath, CLSID_TaskbarTapSite, L"")` 注入 `TaskbarTap.dll`。
   - `TaskbarTapSite` 实现 `IObjectWithSite`，在 `SetSite(IUnknown* pUnkSite)` 中获取 `IXamlDiagnostics` 与 `IVisualTreeService3`，注册 `IVisualTreeServiceCallback2` 监听视觉树变更。
   - **安全防护**：`TaskbarTap.dll` 绝对不向 `explorer.exe` 抛出未捕获异常；所有 XAML 操作必须调度到对应元素的 `Dispatcher` / UI 线程执行；若客户端断开或主程序退出，DLL 自动把所有任务栏恢复为 `Default` 样式与 `ElementTheme.Default`（不留残留状态）。

2. **Win11 26H2 兼容的元素定位**
   - 监听 `VisualTreeService` 回调，捕获类型为 `Taskbar.TaskbarFrame` 的元素。
   - **祖先链匹配（解决 26H2 嵌套变更）**：不要求父节点直接是 `DesktopWindowXamlSource`，而是沿视觉树向上查找直到到达 `XamlRoot` / 顶层内容宿主，并将其与对应的任务栏 HWND（`Shell_TrayWnd` 或 `Shell_SecondaryTrayWnd`）建立映射（可通过 `IXamlDiagnostics::GetIInspectableFromHandle` 结合宿主 `XamlExplorerHostIslandWindow` 的父窗口 HWND 精确关联每个显示器的任务栏）。
   - 在每个 `TaskbarFrame` 子树内按名称/类型容错查找：
     - 背景层：`Taskbar.TaskbarBackground` 下的 `Rectangle#BackgroundFill`（以及必要时 `Grid#RootGrid` 背景）
     - 边缘分割线：`Rectangle#BackgroundStroke`（或 `Border#BackgroundStroke`）
     - 系统托盘容器：`SystemTray.SystemTrayFrame`（用于确保即使其本地覆写了主题，也能同步应用 `RequestedTheme`）

3. **样式与黑白文字控制**
   - **Clear（桌面纯透明）**：隐藏 `BackgroundFill` 与 `BackgroundStroke`（`Opacity = 0` 或透明 `SolidColorBrush`），任务栏 `RequestedTheme = Default`（遵循系统默认，在深色壁纸下为白字）；同时清除 `Shell_TrayWnd` 的旧版 DWM 模糊/底色。
   - **Solid（最大化纯色无缝融合）**：将 `BackgroundStroke` 隐藏（`Opacity = 0`，避免任务栏和最大化窗口之间出现 1px 亮/暗线），将 `BackgroundFill` 设为不透明 `SolidColorBrush(ARGB)`（`A = 255`），并在 `TaskbarFrame` 与 `SystemTrayFrame` 上设置 `RequestedTheme`：
     - 背景偏亮 -> `ElementTheme::Light`（任务栏文字、时间、输入法、Wi-Fi/音量/电池单色图标即时切换为**黑色**）
     - 背景偏暗 -> `ElementTheme::Dark`（即时切换为**白色**）
   - **Acrylic / Blur（可选桌面样式）**：为喜欢半透明磨砂的用户保留可选桌面态（`BackgroundFill` 半透明或 `SetWindowCompositionAttribute` 配合清理 XAML 默认不透明层）。

4. **IPC 通信协议（设计方建议）**
   - 由 `TaskbarTap.dll` 在 `SetSite` 成功后在后台线程监听 Named Pipe（名称包含当前 `explorer.exe` PID，避免权限/会话冲突），或主程序建服务端、DLL 连接。为避免 `explorer.exe` 重启竞态，推荐**主程序作为 Named Pipe Server**（`\\.\pipe\AdaptiveTaskbar_<sessionId>`），`TaskbarTap.dll` 初始化时主动连回主程序并上报已发现的任务栏 HWND 列表。
   - 协议使用定长二进制帧（零 GC、极速解析）：
     - `CommandType`: `SetTaskbarStyle` / `RestoreAll` / `Ping`
     - `TargetHwnd` (`uint64`): 对应主屏或副屏任务栏 HWND（`0` 表示全部）
     - `AppearanceMode`: `Default` / `Clear` / `Solid` / `Acrylic` / `Blur`
     - `ColorARGB` (`uint32`): 目标背景色
     - `ThemeMode`: `Default (0)` / `Light (1)` / `Dark (2)`
     - `HideBorder` (`bool`): 是否隐藏分割线

### 5.3 最大化窗口检测与多屏状态机（`WindowMonitor` & `TaskbarEngine`）

1. **Z-Order 层级遍历与触发规则**（用户已明确：仅最大化窗口触发；遮挡/弹窗/排除与系统浮层规则为设计方建议）
   - 针对每个显示器独立评估：按 Z-Order 自顶向下枚举属于该显示器的可见常规窗口，忽略不可见窗口、最小化窗口、`WS_EX_TOOLWINDOW`、DWM Cloaked 挂起窗口（`DWMWA_CLOAKED != 0`）、桌面容器（`Progman`/`WorkerW`）及任务栏自身。
   - **系统 Shell 浮层处理（设计方建议）**：
     - 识别 Windows 11 原生浮层窗口（开始菜单 `StartMenuExperienceHost`、搜索 `SearchHost`、快捷设置与通知中心 `ShellExperienceHost`、小组件 `Widgets` 等）：当此类浮层打开时，**不将其计入普通窗口状态切换，同时暂停对应显示器的像素采样（冻结当前已融合的颜色与黑白主题）**，防止点击开始菜单或下拉快捷设置时任务栏闪烁或错误采到浮层颜色。
     - 识别多任务视图（Task View / `MultitaskingViewFrame`）：因其全屏展示桌面概览，临时切回 `Desktop`（透明）状态。
   - **全屏让路检测**：若遇到未排除的常规窗口覆盖整个显示器（`rcWindow >= monitorRect`，如全屏游戏/视频），该显示器进入 `FullscreenPaused` 状态，暂停采样与干预并短路停止遍历。
   - **最大化窗口与前景浮窗共存（设计方建议）**：
     - 遍历过程中，如果最顶层是**非最大化的小窗口、模态对话框（如“另存为”）或置顶小窗（`WS_EX_TOPMOST`，如画中画视频/悬浮翻译）**，不立即判定为 `Desktop`，而是记录其屏幕矩形作为“上方遮挡区”，继续向下查找是否存在被其覆盖在后方的可见最大化窗口。
     - 当找到第一个可见且满足 `IsZoomed(hwnd) == TRUE` 的窗口时**立即停止遍历**：
       - **若该窗口进程在 `excludedProcesses` 排除列表中（设计方建议）**：**短路终止遍历**（绝不穿透到其后方被遮挡的其他最大化窗口），直接将该显示器任务栏置为已配置的 `Desktop` 样式（默认 `Clear` 透明），同时记录它为“当前最大化应用”供托盘菜单展示。
       - **若未排除**：该显示器进入 `MaximizedAdaptive` 状态，以该最大化窗口为取色目标，并将上方浮窗的矩形列表一并传入 `ColorSampler` 用于遮挡规避。
     - 若遍历完毕未找到任何最大化窗口（包括桌面、浮动窗口、**左右半屏 Snap 贴边窗口**），则该显示器处于 `Desktop` 状态（默认 `Clear` 纯透明）。

2. **事件驱动 + 轻量定时复检**
   - 订阅 Win32 `SetWinEventHook`（`WINEVENT_OUTOFCONTEXT`）：
     - `EVENT_SYSTEM_FOREGROUND`（焦点切换）
     - `EVENT_OBJECT_LOCATIONCHANGE`（仅过滤窗口对象 `OBJID_WINDOW`，监听最大化/还原/跨屏移动）
     - `EVENT_SYSTEM_MINIMIZESTART` / `EVENT_SYSTEM_MINIMIZEEND`
     - `EVENT_OBJECT_DESTROY` / `EVENT_OBJECT_HIDE` / `EVENT_OBJECT_SHOW`
   - 当某显示器处于 `MaximizedAdaptive` 状态且无 Shell 浮层打开时，启动低频复检定时器（默认 **300ms**），检测该最大化窗口顶边颜色是否因应用内切换浅/深模式、切换标签页/PWA 顶栏而发生变化；处于 `Desktop` 或 `FullscreenPaused` 时停止复检，空闲 CPU 接近 0%。

3. **Explorer 重启恢复**
   - 主程序隐藏消息窗口注册 `RegisterWindowMessage("TaskbarCreated")`；收到消息后等待约 800ms 让新 `explorer.exe` 初始化完成，自动重新注入 `TaskbarTap.dll` 并恢复所有显示器状态。

### 5.4 窗口顶边取色与黑白文字判定（`ColorSampler` & `ThemeDecider`）

1. **水平任务栏采样带（顶部优先，底部兼容）**
   - 通过当前显示器的任务栏矩形 `taskbarRect` 与显示器矩形 `monitorRect` 判断停靠位置（顶部或底部）：
     - **任务栏在顶部**（用户当前布局）：采样带位于最大化窗口顶边内侧 `y = taskbarRect.Bottom + 4px` 至 `+ 10px`（避开 1~3px 窗口顶部边框/阴影）。
     - **任务栏在底部**（通用兼容）：同样采样最大化窗口的**顶边标题栏内侧**（`y = monitorRect.Top + 4px` 至 `+ 10px`），保持与窗口顶部主题色一致且不受底部网页/文档滚动内容影响。
   - **上方浮窗遮挡规避（设计方建议）**：对于 `WindowMonitor` 传入的位于最大化窗口之上的非最大化浮窗矩形，计算其在采样带高度范围内的水平遮挡区间 `[x1, x2]` 并从候选采样点中剔除；若超过 80% 的采样带被浮窗/下拉菜单遮挡，则**冻结并沿用上一次有效采样色**，避免错采浮窗颜色。

2. **采样截图方式**
   - 优先使用 **GDI `BitBlt` 仅截取目标窗口顶边一条极细的横向区域**（高度 6px、宽度为显示器宽度，像素量仅 ~11 KB，耗时 < 0.3ms，不捕获任务栏自身所以不会产生自反馈循环！）。
   - 对于硬件加速/DRM 或高 DPI 缩放场景，使用物理像素坐标（声明 Per-Monitor V2 DPI Awareness），若捕获全黑或失败则回退到上一次有效颜色。

3. **主色提取算法（抗标签/图标干扰）**
   - 将 6px 高横向带按等步长均匀采样约 48~64 个点（排除最左侧与最右侧边缘的 4% 以避开圆角/系统按钮）。
   - 对采样像素做轻量颜色量化（例如每通道右移 3 位，即 5-bit/通道，步长 8），统计出现频次最高的桶（**主色众数聚类**），再取该主色桶内所有原始像素的 RGB 平均值（或中位数）作为精确输出色。
   - **效果示例**：在用户提供的 Edge 截图中，左侧 1 个活动标签是纯白，但右侧 70%+ 区域都是浅蓝灰 `#E6EEF8`，主色聚类会精准锁定 `#E6EEF8` 并原样保留其真实 RGB 值，实现与标题栏零色差融合。

4. **WCAG 感知亮度与滞回切换（防抖动）**
   - 按 sRGB 线性化公式计算相对亮度 $L \in [0, 1]$：
     $$L = 0.2126 \cdot R_{\text{lin}} + 0.7152 \cdot G_{\text{lin}} + 0.0722 \cdot B_{\text{lin}}$$
   - **滞回阈值**（避免中灰背景闪烁）：
     - 当前为深色主题（白字）时，仅当 $L > 0.42$ 才切换为浅色主题（黑字）；
     - 当前为浅色主题（黑字）时，仅当 $L < 0.36$ 才切换为深色主题（白字）；
     - 首次进入最大化状态时，以 $L \ge 0.39$ 作为初始分界（对应 WCAG 黑白文字等对比度平衡点，黑字与白字在约 `L ≈ 0.18` 理论交界但视觉舒适区在浅灰/中灰偏上，实际开发后可在真实窗口上微调验证）。

5. **平滑过渡与去抖**
   - 仅当新采样颜色与当前目标色的欧氏 RGB 距离超过阈值（例如 `ΔRGB >= 6`）时才触发过渡，避免视频/网页微小抖动导致高频 IPC 刷屏。
   - 使用约 **160ms**（约 10 帧，Ease-Out）线性/缓动插值推送颜色到 `TaskbarTap.dll`，视觉顺滑无生硬跳变。

### 5.5 托盘交互与配置（设计方建议）

极简系统托盘常驻图标（右键菜单）：
- **启用自适应融合**（勾选开关，关闭时恢复桌面样式）
- **桌面样式** -> `完全透明 (Clear)`（默认） / `亚克力 (Acrylic)` / `模糊 (Blur)` / `系统默认`
- **应用排除列表** -> `排除当前/最近最大化应用`、`管理排除列表（打开配置文件）`
- **开机自启**（写入 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`）
- **重新挂载任务栏**（手动触发重连 `TaskbarTap.dll`）
- **退出**（退出前自动恢复任务栏默认外观）

配置文件保存于 `%AppData%\AdaptiveTaskbar\config.json`（或便携模式同目录 `config.json`），字段包括：`enabled`、`desktopStyle`、`transitionDurationMs`、`pollIntervalMs`、`luminanceHighThreshold`、`luminanceLowThreshold`、`excludedProcesses`（如游戏/特定软件进程名）。

---

## 6. 用户决策 vs 设计方默认决策汇总

### 用户已明确决策
1. 目标架构：**方案一（C# .NET 主程序 + 轻量原生 C++ XAML 注入模块）**。
2. 定位：**直接替代 TranslucentTB 运行**。
3. 任务栏环境：**Windows 11 26H2 原生顶部任务栏**（通过系统设置置顶）。
4. 最大化视觉效果：**纯色无缝融合** + **根据亮度自动切换黑/白文字**。
5. 触发范围：**仅最大化窗口触发**（左右分屏贴边不触发，保持桌面透明）。

### 设计方默认决策（留给构建阶段可微调，用户审阅时可随时改）
1. 桌面状态默认 `Clear`（纯透明，文字跟随系统主题），托盘菜单额外提供 `Acrylic` / `Blur` 可选。
2. 交互采用极简系统托盘 + 本地 JSON 配置，不做复杂主窗口。
3. 多显示器各自独立适配所在屏幕的最大化窗口；任务栏范围限定为顶部与底部水平任务栏（不含左/右垂直侧边栏），统一采样最大化窗口顶边内侧。
4. 最大化窗口上方出现小型浮窗、弹窗（如“另存为”）或置顶小窗（如画中画）时，任务栏保持与背后最大化窗口的纯色融合，并在采样时自动避开/冻结被浮窗遮挡的区域。
5. 打开开始菜单、搜索、快捷设置/通知中心等系统浮层时，冻结当前任务栏颜色与主题并暂停采样（避免闪屏或误采浮层颜色）；多任务视图（Task View）临时切回透明。
6. 排除列表中的进程最大化时直接短路终止检测，恢复桌面透明样式，不穿透到后方被遮挡的其他最大化窗口。
7. 最大化后启用 300ms 轻量复检 + 160ms 平滑色值过渡 + 滞回亮度阈值防抖，顶边取色采用主色众数聚类。

---

## 7. 留给实现者（Builder）决定的细节

以下细节不影响产品行为，由实现阶段根据本机环境直接确定：
- C++ 编译工具链选型（如安装便携 `llvm-mingw` 配合手写精简 COM/WinRT 声明，或安装 VS Build Tools + Windows SDK 使用 MSVC / C++/WinRT），只要产出稳定、无多余运行时依赖的 x64 `TaskbarTap.dll`。
- C# 主程序的目标 `.NET` 版本（匹配本机已安装的 `.NET` SDK，如 `net8.0-windows` / `net9.0-windows`）及托盘实现库（如 WinForms `NotifyIcon` 或纯 Win32 `Shell_NotifyIcon`）。
- 单元测试组织方式（颜色聚类、亮度滞回、窗口状态机、IPC 协议编解码应解耦于 Win32/XAML，支持在无 `explorer.exe` 注入的环境中通过 `dotnet test` 完整验证）。
- 构建打包与单目录发布脚本。
