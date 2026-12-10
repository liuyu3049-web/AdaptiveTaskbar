# AdaptiveTaskbar Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build **AdaptiveTaskbar**, a Windows 11 (26H2 Build 26300 native top-taskbar first, bottom-taskbar compatible) replacement for TranslucentTB that keeps the desktop taskbar transparent, blends the taskbar into a seamless solid color matching the top edge of any maximized window, and switches taskbar text/icons between black and white without flickering the OS theme.

**Architecture:** A two-layer split: (1) a minimal native x64 C++20 COM DLL (`TaskbarTap.dll`) injected into `explorer.exe` via `InitializeXamlDiagnosticsEx` that walks the 26H2 XAML visual tree ancestors to map each `Taskbar.TaskbarFrame` to its taskbar HWND, controls `BackgroundFill`/`BackgroundStroke` and per-taskbar `RequestedTheme`, and auto-restores on disconnect; and (2) a C# `.NET 8` Windows desktop tray application (`AdaptiveTaskbar.App`) backed by a pure, Win32-free `AdaptiveTaskbar.Core` library handling Z-order multi-monitor evaluation, top-strip dominant color extraction, WCAG luminance hysteresis, 160ms ease-out transitions, and 24-byte binary Named Pipe IPC.

**Tech Stack:** C# / .NET 8 (`net8.0-windows`, WinForms `NotifyIcon`, xUnit), Native C++20 x64 (MSVC + Windows SDK `xamlom.h`, `windows.ui.xaml.h`, `windows.ui.xaml.hosting.desktopwindowxamlsource.h`, WRL), Win32 APIs (`SetWinEventHook`, `BitBlt`, `DwmGetWindowAttribute`, `SetWindowCompositionAttribute`), Named Pipes.

**Spec:** [docs/superpowers/specs/2026-12-10-adaptive-taskbar-design.md](../specs/2026-12-10-adaptive-taskbar-design.md)

## Global Constraints

- Target OS: Windows 11 22H2–26H2 (primary verification on 26H2 Build 26300 with native top taskbar; horizontal top/bottom taskbars only, no vertical left/right).
- Native XAML injection MUST walk the full ancestor chain from `Taskbar.TaskbarFrame` to `DesktopWindowXamlSource.Content` (immune to Win11 26H2 `Border -> ScrollContentPresenter -> ScrollViewer` wrappers) and MUST never throw uncaught exceptions inside `explorer.exe`.
- Black/white text switching MUST use per-taskbar XAML `RequestedTheme` (`ElementTheme::Light` / `Dark` / `Default`) on `TaskbarFrame` and `SystemTrayFrame`; NEVER modify `HKCU\...\SystemUsesLightTheme`.
- Adaptive color triggers ONLY on maximized windows (`IsZoomed == TRUE`), NEVER on snapped split-screen windows.
- Per-Monitor V2 DPI awareness MUST be enabled in `app.manifest` so screen rects and `BitBlt` strip coordinates use physical pixels.
- Local toolchain prerequisite: install `.NET 8 SDK` and MSVC Build Tools + Windows SDK via `winget` in Task 1 (only `.NET 8/9` runtimes are preinstalled).

## Review Focus

1. **>80% top-strip occlusion by floating/modal/topmost windows**: `DominantColorExtractor` must return `null` (freeze last valid color) instead of sampling the popup or dividing by zero -> pinned in Task 2 (`DominantColorExtractorTests.ReturnsNull_WhenMoreThan80PercentOccluded`).
2. **Mid-gray titlebar luminance oscillation (`L = 0.37..0.41`)**: `LuminanceThemeDecider` must hold its previous Light/Dark decision inside the `[0.36, 0.42]` hysteresis band -> pinned in Task 2 (`LuminanceThemeDeciderTests.HoldsCurrentTheme_InsideHysteresisBand`).
3. **Excluded maximized window covering another maximized window**: `MonitorStateEvaluator` must short-circuit to `Desktop` (`ExcludedProcess`) and never bleed through to the maximized window behind it -> pinned in Task 3 (`MonitorStateEvaluatorTests.ExcludedMaximizedWindow_ShortCircuits_DoesNotBleedThrough`).
4. **Shell flyout (Start/Search/Quick Settings/Widgets) over a maximized window**: `MonitorStateEvaluator` must preserve the underlying maximized state with `FreezeSampling = true` so clicking Start neither flashes transparent nor samples the flyout -> pinned in Task 3 (`MonitorStateEvaluatorTests.ShellFlyoutOverMaximized_FreezesSamplingAndKeepsMaximized`).
5. **Corrupt/truncated IPC frame or C#/C++ struct mismatch**: `TapProtocol` must validate magic bytes (`0x54415031`), protocol version (`1`), and exact 24-byte length, rejecting invalid frames cleanly, and `protocol.h` must `static_assert(sizeof(TapCommandFrame) == 24)` -> pinned in Task 4 (`TapProtocolTests`) and Task 5 (`protocol.h` compile check).

---

## File Map

| Path | Responsibility |
|---|---|
| `AdaptiveTaskbar.sln` | Solution linking Core, App, and Core.Tests |
| `src/AdaptiveTaskbar.Core/Models/RgbColor.cs` | `RgbColor`, `ArgbColor`, Euclidean distance, linear interpolation |
| `src/AdaptiveTaskbar.Core/Models/TaskbarModels.cs` | Enums (`TaskbarEdge`, `TaskbarAppearanceMode`, `TaskbarThemeMode`, `MonitorEvaluationKind`), `IntRect`, `WindowInfo`, `MonitorSnapshot`, `MonitorEvaluationResult` |
| `src/AdaptiveTaskbar.Core/Models/AppConfig.cs` | Persistent JSON config (`AppConfig`, `AppConfigStore`) with defaults from spec |
| `src/AdaptiveTaskbar.Core/Sampling/DominantColorExtractor.cs` | 4% margin exclusion, occluded X-interval masking, >80% freeze check, 5-bit quantized mode cluster average |
| `src/AdaptiveTaskbar.Core/Sampling/LuminanceThemeDecider.cs` | WCAG sRGB linearization + relative luminance + hysteresis (`0.42` / `0.36` / `0.39`) |
| `src/AdaptiveTaskbar.Core/State/MonitorStateEvaluator.cs` | Per-monitor Z-order evaluation (Shell flyouts, Task View, FullscreenPaused, floating occlusion, excluded short-circuit, `IsZoomed` only) |
| `src/AdaptiveTaskbar.Core/State/ColorTransitionController.cs` | `ΔRGB >= 6` debounce + `160ms` ease-out color interpolation |
| `src/AdaptiveTaskbar.Core/Ipc/TapProtocol.cs` | 24-byte fixed binary frame serializer/deserializer (`Magic`, `Version`, `CommandType`, `Appearance`, `Theme`, `Flags`, `ColorArgb`, `TargetHwnd`) |
| `src/TaskbarTap/protocol.h` | Matching 24-byte C++ packed struct + `static_assert` |
| `src/TaskbarTap/dllmain.cpp` | COM class factory (`CLSID_TaskbarTapSite`), `DllGetClassObject`, `DllCanUnloadNow` |
| `src/TaskbarTap/taskbar_tap_site.h` / `.cpp` | `IObjectWithSite` + `IVisualTreeServiceCallback2`, 26H2 ancestor-walking `TaskbarFrame` registration, `BackgroundFill`/`BackgroundStroke`/`RequestedTheme` updates, `SetWindowCompositionAttribute`, Named Pipe client, auto-restore on disconnect |
| `src/TaskbarTap/TaskbarTap.def` | DLL exports |
| `src/TaskbarTap/build.ps1` | MSVC x64 build script + `protocol_check.cpp` layout assertion test |
| `src/AdaptiveTaskbar.App/Native/NativeMethods.cs` | Win32 P/Invoke declarations |
| `src/AdaptiveTaskbar.App/Native/StartupManager.cs` | `HKCU\...\Run` startup registration |
| `src/AdaptiveTaskbar.App/Services/Win32WindowSnapshotProvider.cs` | Enumerates monitors, taskbar HWNDs/edges, Z-order `WindowInfo` |
| `src/AdaptiveTaskbar.App/Services/GdiStripColorSampler.cs` | Physical-pixel 6px-tall `BitBlt` strip capture feeding `DominantColorExtractor` |
| `src/AdaptiveTaskbar.App/Services/TapInjector.cs` | Loads `Windows.UI.Xaml.dll` and invokes `InitializeXamlDiagnosticsEx` |
| `src/AdaptiveTaskbar.App/Services/TapPipeServer.cs` | Named Pipe server (`\\.\pipe\AdaptiveTaskbar_<sessionId>`) sending 24-byte frames |
| `src/AdaptiveTaskbar.App/Services/TaskbarOrchestrator.cs` | Event hooks (`SetWinEventHook`), 300ms active poll, 16ms animation tick, `TaskbarCreated` 800ms recovery |
| `src/AdaptiveTaskbar.App/UI/TrayIconController.cs` | Minimal `NotifyIcon` + `ContextMenuStrip` (enable, desktop style, exclude current/recent app, startup, re-attach, exit) |
| `src/AdaptiveTaskbar.App/Program.cs` | Single-instance mutex, TranslucentTB warning check, startup wiring, `RestoreAll` on exit |
| `build.ps1` | Root build & packaging script producing `dist/` (`AdaptiveTaskbar.App.exe` + `TaskbarTap.dll`) |

---

### Task 1: Environment Setup, Solution Scaffolding & Core Models/Config

**Files:**
- Create: `AdaptiveTaskbar.sln`
- Create: `.gitignore`
- Create: `src/AdaptiveTaskbar.Core/AdaptiveTaskbar.Core.csproj`
- Create: `src/AdaptiveTaskbar.Core/Models/RgbColor.cs`
- Create: `src/AdaptiveTaskbar.Core/Models/TaskbarModels.cs`
- Create: `src/AdaptiveTaskbar.Core/Models/AppConfig.cs`
- Create: `tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
- Create: `tests/AdaptiveTaskbar.Core.Tests/Models/AppConfigTests.cs`

**Interfaces:**
- Produces:
  - `readonly record struct RgbColor(byte R, byte G, byte B)` with `double DistanceTo(RgbColor other)`, `static RgbColor Lerp(RgbColor from, RgbColor to, double t)`, `uint ToArgb(byte alpha = 255)`
  - `readonly record struct IntRect(int Left, int Top, int Right, int Bottom)` with `int Width`, `int Height`, `bool ContainsRect(IntRect other)`
  - `enum TaskbarEdge { Top, Bottom }`
  - `enum TaskbarAppearanceMode : byte { Default = 0, Clear = 1, Solid = 2, Acrylic = 3, Blur = 4 }`
  - `enum TaskbarThemeMode : byte { Default = 0, Light = 1, Dark = 2 }`
  - `enum MonitorEvaluationKind { Desktop, MaximizedAdaptive, FullscreenPaused }`
  - `sealed record WindowInfo(nint Hwnd, string ProcessName, string ClassName, IntRect Bounds, bool IsMaximized, bool IsVisible, bool IsMinimized, bool IsCloaked, bool IsToolWindow, bool IsTopMost)`
  - `sealed record MonitorSnapshot(nint TaskbarHwnd, IntRect MonitorBounds, IntRect TaskbarBounds, TaskbarEdge Edge, IReadOnlyList<WindowInfo> WindowsTopToBottom)`
  - `sealed record MonitorEvaluationResult(MonitorEvaluationKind Kind, nint TargetWindowHwnd, string? TargetProcessName, bool FreezeSampling, IReadOnlyList<IntRect> OccludingRects, bool IsExcluded)`
  - `sealed class AppConfig` (`Enabled = true`, `DesktopStyle = Clear`, `TransitionDurationMs = 160`, `PollIntervalMs = 300`, `LuminanceHighThreshold = 0.42`, `LuminanceLowThreshold = 0.36`, `LuminanceInitialThreshold = 0.39`, `ColorChangeMinDistance = 6.0`, `ExcludedProcesses = List<string>`) and `AppConfigStore.Load(string path)` / `Save(string path, AppConfig config)`

- [ ] **Step 1: Verify/install build toolchains and initialize Git**

Check `dotnet --list-sdks` and `vswhere`; if `.NET 8 SDK` is missing run `winget install --id Microsoft.DotNet.SDK.8 --accept-package-agreements --accept-source-agreements`; if MSVC/Windows SDK is missing run `winget install --id Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" --accept-package-agreements --accept-source-agreements`. Initialize git in `d:\Antigravity\Windows`, create `.gitignore` (ignoring `bin/`, `obj/`, `dist/`, `.vs/`), and commit the spec and plan docs.

- [ ] **Step 2: Scaffold solution and Core/Test projects**

Create `AdaptiveTaskbar.sln`, `src/AdaptiveTaskbar.Core/AdaptiveTaskbar.Core.csproj` (`net8.0`, `<Nullable>enable</Nullable>`), and `tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj` (xUnit + project reference to `AdaptiveTaskbar.Core`).

- [ ] **Step 3: Write failing tests for `RgbColor` and `AppConfigStore`**

In `tests/AdaptiveTaskbar.Core.Tests/Models/AppConfigTests.cs`:
```csharp
[Fact]
public void Load_WhenFileMissing_ReturnsSpecDefaults()
{
    var cfg = AppConfigStore.Load(Path.Combine(Path.GetTempPath(), Guid.NewGuid() + ".json"));
    Assert.True(cfg.Enabled);
    Assert.Equal(TaskbarAppearanceMode.Clear, cfg.DesktopStyle);
    Assert.Equal(160, cfg.TransitionDurationMs);
    Assert.Equal(300, cfg.PollIntervalMs);
    Assert.Equal(0.42, cfg.LuminanceHighThreshold);
    Assert.Equal(0.36, cfg.LuminanceLowThreshold);
    Assert.Equal(0.39, cfg.LuminanceInitialThreshold);
    Assert.Equal(6.0, cfg.ColorChangeMinDistance);
    Assert.Empty(cfg.ExcludedProcesses);
}

[Fact]
public void SaveAndLoad_RoundTripsExcludedProcessesAndDesktopStyle()
{
    var path = Path.Combine(Path.GetTempPath(), Guid.NewGuid() + ".json");
    var cfg = new AppConfig { DesktopStyle = TaskbarAppearanceMode.Acrylic, ExcludedProcesses = ["vlc", "notepad"] };
    AppConfigStore.Save(path, cfg);
    var loaded = AppConfigStore.Load(path);
    Assert.Equal(TaskbarAppearanceMode.Acrylic, loaded.DesktopStyle);
    Assert.Equal(["vlc", "notepad"], loaded.ExcludedProcesses);
}

[Fact]
public void RgbColor_LerpAndDistance_WorkAccurately()
{
    var black = new RgbColor(0, 0, 0);
    var white = new RgbColor(255, 255, 255);
    Assert.Equal(new RgbColor(128, 128, 128), RgbColor.Lerp(black, white, 0.5));
    Assert.Equal(0xFF102030u, new RgbColor(0x10, 0x20, 0x30).ToArgb(0xFF));
    Assert.True(new RgbColor(0, 0, 0).DistanceTo(new RgbColor(3, 4, 0)) is >= 4.99 and <= 5.01);
}
```

- [ ] **Step 4: Run tests to verify they fail**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: FAIL (compile error: types not defined).

- [ ] **Step 5: Implement `RgbColor.cs`, `TaskbarModels.cs`, and `AppConfig.cs`**

Implement the exact types and signatures listed in Interfaces using `System.Text.Json` with `WriteIndented = true` and `JsonStringEnumConverter`, falling back gracefully to defaults if the JSON file is missing or malformed.

- [ ] **Step 6: Run tests to verify they pass**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: PASS (3 tests passing).

- [ ] **Step 7: Commit**

```powershell
git add AdaptiveTaskbar.sln .gitignore src/AdaptiveTaskbar.Core tests/AdaptiveTaskbar.Core.Tests
git commit -m "feat: scaffold solution with core models and config"
```

---

### Task 2: Dominant Color Extractor & WCAG Luminance Hysteresis

**Files:**
- Create: `src/AdaptiveTaskbar.Core/Sampling/DominantColorExtractor.cs`
- Create: `src/AdaptiveTaskbar.Core/Sampling/LuminanceThemeDecider.cs`
- Test: `tests/AdaptiveTaskbar.Core.Tests/Sampling/DominantColorExtractorTests.cs`
- Test: `tests/AdaptiveTaskbar.Core.Tests/Sampling/LuminanceThemeDeciderTests.cs`

**Interfaces:**
- Consumes: `RgbColor`, `IntRect`, `TaskbarThemeMode` (Task 1)
- Produces:
  - `public static class DominantColorExtractor`:
    - `public static IntRect ComputeSamplingStrip(IntRect monitorBounds, IntRect taskbarBounds, TaskbarEdge edge)` — returns 6px-tall horizontal strip: for `Top`, `Top = taskbarBounds.Bottom + 4`, `Bottom = Top + 6`; for `Bottom`, `Top = monitorBounds.Top + 4`, `Bottom = Top + 6`; `Left = monitorBounds.Left`, `Right = monitorBounds.Right`.
    - `public static RgbColor? ExtractFromBgraStrip(ReadOnlySpan<byte> bgraPixels, int width, int height, int stripLeftScreenX, IReadOnlyList<IntRect> occludingRects, int stripTopScreenY, int stripBottomScreenY)` — skips 4% horizontal margins on both ends, samples up to 64 evenly spaced columns across rows, skips columns occluded by `occludingRects`, returns `null` if >80% of candidate columns are occluded or zero valid pixels remain, otherwise groups pixels into 5-bit/channel (`>> 3`) buckets and returns the average original RGB of the largest bucket.
  - `public static class LuminanceThemeDecider`:
    - `public static double ComputeRelativeLuminance(RgbColor color)` — WCAG 2.1 sRGB linearization (`c <= 0.03928 ? c / 12.92 : Math.Pow((c + 0.055) / 1.055, 2.4)`), `0.2126*R + 0.7152*G + 0.0722*B`.
    - `public static TaskbarThemeMode DecideTheme(RgbColor color, TaskbarThemeMode currentTheme, double highThreshold = 0.42, double lowThreshold = 0.36, double initialThreshold = 0.39)` — returns `Light` (black text) or `Dark` (white text) with hysteresis.

- [ ] **Step 1: Write failing tests for `DominantColorExtractor` and `LuminanceThemeDecider`**

In `tests/AdaptiveTaskbar.Core.Tests/Sampling/DominantColorExtractorTests.cs`:
- `ComputeSamplingStrip_TopTaskbar_PlacesStrip4PxBelowTaskbar` (monitor `0,0,1920,1080`, taskbar `0,0,1920,48`, `Top` -> strip `0,52,1920,58`)
- `ComputeSamplingStrip_BottomTaskbar_PlacesStripAtWindowTopEdge` (monitor `0,0,1920,1080`, taskbar `0,1032,1920,1080`, `Bottom` -> strip `0,4,1920,10`)
- `ExtractFromBgraStrip_IgnoresActiveWhiteTabAndPicksDominantTitlebarColor` (width 1000, height 6: left 200px white `#FFFFFF`, remaining 800px `#E6EEF8` -> returns `#E6EEF8`)
- `ExtractFromBgraStrip_ExcludesOccludedHorizontalIntervals` (left 500px occluded by a black popup `#000000`, right 500px `#E6EEF8` -> returns `#E6EEF8`)
- `ReturnsNull_WhenMoreThan80PercentOccluded` (**Review Focus #1**: occluding rect covers 85% of strip width -> returns `null`)

In `tests/AdaptiveTaskbar.Core.Tests/Sampling/LuminanceThemeDeciderTests.cs`:
- `ComputeRelativeLuminance_BlackIsZero_WhiteIsOne`
- `DecideTheme_InitialCall_UsesInitialThreshold` (bright `#E6EEF8` -> `Light`; dark `#1E1E1E` -> `Dark`)
- `HoldsCurrentTheme_InsideHysteresisBand` (**Review Focus #2**: color with `L ≈ 0.38` when `currentTheme == Dark` stays `Dark`; when `currentTheme == Light` stays `Light`; crossing `L > 0.42` flips `Dark -> Light`; crossing `L < 0.36` flips `Light -> Dark`)

- [ ] **Step 2: Run tests to verify they fail**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: FAIL (types not defined).

- [ ] **Step 3: Implement `DominantColorExtractor.cs` and `LuminanceThemeDecider.cs`**

Implement exact signatures and algorithms from Interfaces (remember BGRA byte order: `B = [i]`, `G = [i+1]`, `R = [i+2]`).

- [ ] **Step 4: Run tests to verify they pass**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: PASS.

- [ ] **Step 5: Commit**

```powershell
git add src/AdaptiveTaskbar.Core/Sampling tests/AdaptiveTaskbar.Core.Tests/Sampling
git commit -m "feat: add dominant color extractor with occlusion masking and WCAG luminance hysteresis"
```

---

### Task 3: Per-Monitor Z-Order State Machine (`MonitorStateEvaluator`)

**Files:**
- Create: `src/AdaptiveTaskbar.Core/State/MonitorStateEvaluator.cs`
- Test: `tests/AdaptiveTaskbar.Core.Tests/State/MonitorStateEvaluatorTests.cs`

**Interfaces:**
- Consumes: `MonitorSnapshot`, `MonitorEvaluationResult`, `MonitorEvaluationKind`, `WindowInfo`, `IntRect` (Task 1)
- Produces:
  - `public static class MonitorStateEvaluator`:
    - `public static MonitorEvaluationResult Evaluate(MonitorSnapshot snapshot, IReadOnlySet<string> excludedProcesses)`
    - Recognized Shell flyout process names (case-insensitive): `StartMenuExperienceHost`, `SearchHost`, `ShellExperienceHost`, `Widgets` (plus class names `Windows.UI.Core.CoreWindow` owned by those hosts).
    - Recognized Task View class names: `MultitaskingViewFrame`, `XamlExplorerHostIslandWindow` when class/title is Task View (parameterized via `IsTaskViewClass` helper on `MultitaskingViewFrame`).
    - Ignored desktop/shell classes: `Progman`, `WorkerW`, `Shell_TrayWnd`, `Shell_SecondaryTrayWnd`.

- [ ] **Step 1: Write failing tests for `MonitorStateEvaluator`**

In `tests/AdaptiveTaskbar.Core.Tests/State/MonitorStateEvaluatorTests.cs`:
- `EmptyDesktop_ReturnsDesktop`
- `MaximizedWindow_ReturnsMaximizedAdaptiveWithTarget`
- `SnappedHalfScreenWindows_ReturnDesktop` (two windows touching taskbar top edge, both `IsMaximized = false` -> `Desktop`)
- `FullscreenWindow_ReturnsFullscreenPausedAndShortCircuits` (window bounds cover full monitor -> `FullscreenPaused`, ignores maximized window behind it)
- `FloatingDialogOrTopmostPiP_AboveMaximized_KeepsMaximizedAndReportsOcclusion` (non-maximized dialog or `IsTopMost = true` PiP above maximized Edge -> `MaximizedAdaptive`, `TargetWindowHwnd == edge.Hwnd`, `OccludingRects` contains the floating rect)
- `ExcludedMaximizedWindow_ShortCircuits_DoesNotBleedThrough` (**Review Focus #3**: excluded maximized `vlc` above non-excluded maximized `msedge` -> returns `Desktop`, `IsExcluded == true`, `TargetProcessName == "vlc"`)
- `ShellFlyoutOverMaximized_FreezesSamplingAndKeepsMaximized` (**Review Focus #4**: visible `StartMenuExperienceHost` above maximized `msedge` -> returns `MaximizedAdaptive`, `TargetWindowHwnd == edge.Hwnd`, `FreezeSampling == true`)
- `TaskViewActive_ReturnsDesktop` (`MultitaskingViewFrame` visible above maximized `msedge` -> returns `Desktop`)
- `InvisibleMinimizedCloakedToolWindows_AreIgnored`

- [ ] **Step 2: Run tests to verify they fail**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: FAIL.

- [ ] **Step 3: Implement `MonitorStateEvaluator.cs`**

Walk `snapshot.WindowsTopToBottom` top-to-bottom:
1. Ignore invisible, minimized, cloaked, `IsToolWindow`, and desktop/taskbar classes.
2. If Task View (`MultitaskingViewFrame`), immediately return `Desktop`.
3. If Shell flyout process (`StartMenuExperienceHost`, `SearchHost`, `ShellExperienceHost`, `Widgets`), set `flyoutOpen = true` and continue walking (do not treat as fullscreen or desktop).
4. If window bounds fully cover `snapshot.MonitorBounds` (and not a desktop class), return `FullscreenPaused`.
5. If `window.IsMaximized`:
   - If `excludedProcesses` contains `window.ProcessName` (case-insensitive), immediately return `Desktop` with `IsExcluded = true`, `TargetWindowHwnd = window.Hwnd`, `TargetProcessName = window.ProcessName`.
   - Otherwise return `MaximizedAdaptive` with `TargetWindowHwnd = window.Hwnd`, `TargetProcessName = window.ProcessName`, `FreezeSampling = flyoutOpen`, `OccludingRects = collectedOcclusions`.
6. Otherwise (floating / modal / snapped / topmost non-maximized), add `window.Bounds` to `collectedOcclusions` and continue.
7. If loop ends without finding a maximized window, return `Desktop`.

- [ ] **Step 4: Run tests to verify they pass**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: PASS.

- [ ] **Step 5: Commit**

```powershell
git add src/AdaptiveTaskbar.Core/State/MonitorStateEvaluator.cs tests/AdaptiveTaskbar.Core.Tests/State/MonitorStateEvaluatorTests.cs
git commit -m "feat: add per-monitor Z-order evaluator with flyout freeze and exclusion short-circuit"
```

---

### Task 4: Color Transition Controller & Binary IPC Protocol

**Files:**
- Create: `src/AdaptiveTaskbar.Core/State/ColorTransitionController.cs`
- Create: `src/AdaptiveTaskbar.Core/Ipc/TapProtocol.cs`
- Test: `tests/AdaptiveTaskbar.Core.Tests/State/ColorTransitionControllerTests.cs`
- Test: `tests/AdaptiveTaskbar.Core.Tests/Ipc/TapProtocolTests.cs`

**Interfaces:**
- Consumes: `RgbColor`, `TaskbarAppearanceMode`, `TaskbarThemeMode` (Task 1)
- Produces:
  - `public sealed class ColorTransitionController`:
    - Constructor `(int durationMs = 160, double minChangeDistance = 6.0)`
    - `public RgbColor CurrentColor { get; }`
    - `public bool IsAnimating { get; }`
    - `public bool SetTarget(RgbColor newTarget, long nowMs, bool immediate = false)` — returns `false` if within `minChangeDistance` of current target (debounce); otherwise starts ease-out quadratic transition (`1 - (1 - t)^2`) over `durationMs`.
    - `public RgbColor Tick(long nowMs)` — advances interpolation and returns current `RgbColor`.
  - `public enum TapCommandType : byte { SetTaskbarStyle = 1, RestoreAll = 2, Ping = 3 }`
  - `public readonly record struct TapCommandFrame(TapCommandType CommandType, TaskbarAppearanceMode Appearance, TaskbarThemeMode Theme, bool HideBorder, uint ColorArgb, ulong TargetHwnd)`
  - `public static class TapProtocol`:
    - `public const uint Magic = 0x54415031u;` (`"TAP1"` little-endian)
    - `public const byte Version = 1;`
    - `public const int FrameSize = 24;`
    - `public static void Encode(TapCommandFrame frame, Span<byte> destination)` (exact 24-byte layout: `[0..3] Magic uint32`, `[4] Version`, `[5] CommandType`, `[6] Appearance`, `[7] Theme`, `[8] Flags (bit0=HideBorder)`, `[9..11] Reserved 0`, `[12..15] ColorArgb uint32`, `[16..23] TargetHwnd uint64`)
    - `public static bool TryDecode(ReadOnlySpan<byte> source, out TapCommandFrame frame)`

- [ ] **Step 1: Write failing tests for `ColorTransitionController` and `TapProtocol`**

In `tests/AdaptiveTaskbar.Core.Tests/State/ColorTransitionControllerTests.cs`:
- `SetTarget_BelowMinDistance_DebouncesAndReturnsFalse` (`ΔRGB < 6`)
- `SetTarget_AboveMinDistance_InterpolatesWithEaseOutToTarget` (checks `t=0`, `t=80ms` > linear midpoint due to ease-out, `t=160ms` exact target and `IsAnimating == false`)
- `SetTarget_Immediate_JumpsWithoutAnimation`

In `tests/AdaptiveTaskbar.Core.Tests/Ipc/TapProtocolTests.cs`:
- `EncodeAndTryDecode_RoundTripsExact24Bytes`
- `Encode_MatchesExactCPlusPlusByteOffsets` (asserts specific byte offsets `[0..23]` match `protocol.h` contract)
- `TryDecode_RejectsWrongLengthWrongMagicOrWrongVersion` (**Review Focus #5**)

- [ ] **Step 2: Run tests to verify they fail**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: FAIL.

- [ ] **Step 3: Implement `ColorTransitionController.cs` and `TapProtocol.cs`**

Use `System.Buffers.Binary.BinaryPrimitives` for explicit little-endian encoding/decoding with zero heap allocations.

- [ ] **Step 4: Run tests to verify they pass**

Run: `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj`
Expected: PASS.

- [ ] **Step 5: Commit**

```powershell
git add src/AdaptiveTaskbar.Core/State/ColorTransitionController.cs src/AdaptiveTaskbar.Core/Ipc/TapProtocol.cs tests/AdaptiveTaskbar.Core.Tests/State/ColorTransitionControllerTests.cs tests/AdaptiveTaskbar.Core.Tests/Ipc/TapProtocolTests.cs
git commit -m "feat: add color transition controller and 24-byte binary IPC protocol"
```

---

### Task 5: Native C++20 XAML Diagnostics TAP DLL (`TaskbarTap.dll`)

**Files:**
- Create: `src/TaskbarTap/protocol.h`
- Create: `src/TaskbarTap/TaskbarTap.def`
- Create: `src/TaskbarTap/dllmain.cpp`
- Create: `src/TaskbarTap/taskbar_tap_site.h`
- Create: `src/TaskbarTap/taskbar_tap_site.cpp`
- Create: `src/TaskbarTap/protocol_check.cpp`
- Create: `src/TaskbarTap/build.ps1`

**Interfaces:**
- Consumes: 24-byte binary IPC contract from Task 4 (`TapProtocol.cs`)
- Produces:
  - `TaskbarTap.dll` (x64) exporting `DllGetClassObject` and `DllCanUnloadNow`
  - Fixed COM CLSID `CLSID_TaskbarTapSite` = `{A8D4F192-7C3E-4B85-9E12-6F0B4C8D2A11}` (shared with `TapInjector.cs`)
  - Named Pipe client connecting to `\\.\pipe\AdaptiveTaskbar_<sessionId>` (using `ProcessIdToSessionId(GetCurrentProcessId(), &sessionId)`)

- [ ] **Step 1: Write `protocol.h` and `protocol_check.cpp` (compile-time layout test)**

In `src/TaskbarTap/protocol.h`, declare `#pragma pack(push, 1)` `struct TapCommandFrame` with exact fields and:
```cpp
static_assert(sizeof(TapCommandFrame) == 24, "TapCommandFrame must be 24 bytes");
static_assert(offsetof(TapCommandFrame, color_argb) == 12, "color_argb offset must be 12");
static_assert(offsetof(TapCommandFrame, target_hwnd) == 16, "target_hwnd offset must be 16");
```
In `src/TaskbarTap/protocol_check.cpp`, assert parsing a hardcoded 24-byte buffer identical to `TapProtocolTests.Encode_MatchesExactCPlusPlusByteOffsets`.

- [ ] **Step 2: Implement `TaskbarTap.def`, `dllmain.cpp`, `taskbar_tap_site.h`, and `taskbar_tap_site.cpp`**

Key implementation rules from spec:
- `TaskbarTapSite` implements `IObjectWithSite` + `IVisualTreeServiceCallback2` (using WRL `Microsoft::WRL::RuntimeClass`).
- In `SetSite(IUnknown* pUnkSite)`:
  - When `pUnkSite != nullptr`: QI `IXamlDiagnostics` and `IVisualTreeService3`, call `AdviseVisualTreeChange(this)`, and spawn the Named Pipe listener thread connecting to `\\.\pipe\AdaptiveTaskbar_<sessionId>`.
  - When `pUnkSite == nullptr`: stop pipe thread, restore all tracked taskbars to `Default`, call `UnadviseVisualTreeChange(this)`.
- **Win11 26H2 XAML visual tree mapping** (critical):
  - Track `DesktopWindowXamlSource` elements via `IDesktopWindowXamlSourceNative::get_WindowHandle` -> `GetAncestor(islandHwnd, GA_ROOT)` to map each `DesktopWindowXamlSource.Content()` pointer to its `Shell_TrayWnd` or `Shell_SecondaryTrayWnd` HWND.
  - On `Taskbar.TaskbarFrame` visual tree additions, walk **up** the ancestor chain via `VisualTreeHelper::GetParent` (up to 24 levels, never assuming immediate parent!) to match a tracked `DesktopWindowXamlSource.Content()` and register `(taskbarHwnd -> TaskbarFrame)`.
  - Recursively walk `TaskbarFrame`'s descendants to locate `BackgroundFill` (`Shapes::IShape` / `IUIElement`), `BackgroundStroke` (`IUIElement`), and `SystemTray.SystemTrayFrame` (`IFrameworkElement`), saving original `Fill` brush, `Opacity`, and `RequestedTheme` on first touch for clean restoration.
- **Applying `TapCommandFrame` on UI thread** (`ICoreDispatcher::RunAsync`):
  - Wrap every UI callback and COM call in `try { ... } catch (...) {}` (and never let exceptions cross ABI boundaries into `explorer.exe`).
  - `Default`: restore original `BackgroundFill` brush & opacity, restore `BackgroundStroke` opacity, set `RequestedTheme = ElementTheme_Default` on `TaskbarFrame` & `SystemTrayFrame`, reset `SetWindowCompositionAttribute(hwnd, ACCENT_DISABLED)`.
  - `Clear`: `BackgroundFill.Opacity = 0.0`, `BackgroundStroke.Opacity = 0.0`, `RequestedTheme = requested`, `SetWindowCompositionAttribute(hwnd, ACCENT_ENABLE_TRANSPARENTGRADIENT, 0x00000000)`.
  - `Solid`: create `SolidColorBrush` with `{A, R, G, B}`, set `BackgroundFill.Fill = brush`, `BackgroundFill.Opacity = 1.0`, `BackgroundStroke.Opacity = hideBorder ? 0.0 : originalOpacity`, set `RequestedTheme` (`Light` / `Dark` / `Default`) on `TaskbarFrame` and `SystemTrayFrame`, set `SetWindowCompositionAttribute(hwnd, ACCENT_DISABLED)`.
  - `Acrylic` / `Blur`: `BackgroundFill.Opacity = 0.0`, `BackgroundStroke.Opacity = hideBorder ? 0.0 : originalOpacity`, `RequestedTheme = requested`, set `SetWindowCompositionAttribute(hwnd, ACCENT_ENABLE_ACRYLICBLURBEHIND / ACCENT_ENABLE_BLURBEHIND, color_argb)`.
- **Auto-restore on pipe disconnect**: when `ReadFile` returns EOF/broken pipe, dispatch `RestoreAll` to UI thread before exiting the pipe loop so closing/crashing the C# app never leaves a stuck taskbar.

- [ ] **Step 3: Write `src/TaskbarTap/build.ps1` and compile `TaskbarTap.dll` + run `protocol_check.exe`**

Locate MSVC via `vswhere.exe` (`VC\Auxiliary\Build\vcvars64.bat`), compile `protocol_check.cpp` and execute it, compile `TaskbarTap.dll` (`/std:c++20 /O2 /EHsc /LD /DEF:TaskbarTap.def`, linking `ole32.lib user32.lib runtimeobject.lib`), and verify exports with `dumpbin /exports`.
Run: `powershell -ExecutionPolicy Bypass -File src\TaskbarTap\build.ps1`
Expected: `protocol_check.exe` exits 0; `TaskbarTap.dll` produced; `DllGetClassObject` and `DllCanUnloadNow` listed in exports.

- [ ] **Step 4: Commit**

```powershell
git add src/TaskbarTap
git commit -m "feat: implement native C++20 TaskbarTap XAML diagnostics DLL for Win11 26H2"
```

---

### Task 6: Windows Desktop App (`AdaptiveTaskbar.App`) — Monitoring, Sampling, IPC & Tray UI

**Files:**
- Create: `src/AdaptiveTaskbar.App/AdaptiveTaskbar.App.csproj`
- Create: `src/AdaptiveTaskbar.App/app.manifest`
- Create: `src/AdaptiveTaskbar.App/Native/NativeMethods.cs`
- Create: `src/AdaptiveTaskbar.App/Native/StartupManager.cs`
- Create: `src/AdaptiveTaskbar.App/Services/Win32WindowSnapshotProvider.cs`
- Create: `src/AdaptiveTaskbar.App/Services/GdiStripColorSampler.cs`
- Create: `src/AdaptiveTaskbar.App/Services/TapInjector.cs`
- Create: `src/AdaptiveTaskbar.App/Services/TapPipeServer.cs`
- Create: `src/AdaptiveTaskbar.App/Services/TaskbarOrchestrator.cs`
- Create: `src/AdaptiveTaskbar.App/UI/TrayIconController.cs`
- Create: `src/AdaptiveTaskbar.App/Program.cs`

**Interfaces:**
- Consumes: All `AdaptiveTaskbar.Core` types (Tasks 1–4) and `TaskbarTap.dll` (`CLSID_TaskbarTapSite`, Named Pipe `\\.\pipe\AdaptiveTaskbar_<sessionId>`, Task 5)
- Produces: `AdaptiveTaskbar.App.exe`

- [ ] **Step 1: Create `AdaptiveTaskbar.App.csproj` and `app.manifest`**

`net8.0-windows`, `<OutputType>WinExe</OutputType>`, `<UseWindowsForms>true</UseWindowsForms>`, `<ApplicationManifest>app.manifest</ApplicationManifest>`, project reference to `AdaptiveTaskbar.Core`. In `app.manifest`, set `<dpiAwareness>PerMonitorV2</dpiAwareness>`. Add `AdaptiveTaskbar.App.csproj` to `AdaptiveTaskbar.sln`.

- [ ] **Step 2: Implement `NativeMethods.cs` and `StartupManager.cs`**

Win32 P/Invokes: `FindWindow`, `FindWindowEx`, `GetWindowThreadProcessId`, `EnumDisplayMonitors`, `GetMonitorInfo`, `MonitorFromWindow`, `EnumWindows`, `IsWindowVisible`, `IsIconic`, `IsZoomed`, `GetWindowRect`, `GetWindowLongPtr`, `GetClassName`, `DwmGetWindowAttribute` (`DWMWA_CLOAKED`, `DWMWA_EXTENDED_FRAME_BOUNDS`), `SetWinEventHook`, `UnhookWinEvent`, `RegisterWindowMessage("TaskbarCreated")`, GDI `GetDC`/`CreateCompatibleDC`/`CreateDIBSection`/`BitBlt`/`DeleteObject`/`ReleaseDC`, `LoadLibrary`/`GetProcAddress` for `InitializeXamlDiagnosticsEx`.
`StartupManager`: reads/writes `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\AdaptiveTaskbar`.

- [ ] **Step 3: Implement `Win32WindowSnapshotProvider.cs` and `GdiStripColorSampler.cs`**

- `Win32WindowSnapshotProvider.CaptureAllMonitors()`: enumerates monitors, locates each monitor's `Shell_TrayWnd` or `Shell_SecondaryTrayWnd`, detects `TaskbarEdge` (`taskbarRect.Top <= monitorRect.Top + 10 ? Top : Bottom`), enumerates visible Z-order windows via `EnumWindows` (mapping each to its `MonitorFromWindow`), resolves process name safely (catching access denied on elevated processes without crashing), and builds `MonitorSnapshot` per monitor.
- `GdiStripColorSampler.SampleStrip(IntRect strip, IReadOnlyList<IntRect> occludingRects)`: captures the 6px-tall strip via 32bpp top-down DIB `BitBlt` from desktop DC (`GetDC(0)`), passes the raw BGRA span directly to `DominantColorExtractor.ExtractFromBgraStrip`, and disposes all GDI handles in `finally`.

- [ ] **Step 4: Implement `TapInjector.cs` and `TapPipeServer.cs`**

- `TapInjector.InjectIntoExplorer(string dllPath)`: finds `Shell_TrayWnd`, gets `explorer.exe` PID, dynamically loads `Windows.UI.Xaml.dll` and invokes `InitializeXamlDiagnosticsEx("VisualDiagConnection1", explorerPid, "", dllPath, CLSID_TaskbarTapSite, "")` with retry/diagnostic HRESULT logging (explicitly surfacing friendly message if another XAML Diagnostics consumer like TranslucentTB occupies the slot).
- `TapPipeServer`: hosts `NamedPipeServerStream($"AdaptiveTaskbar_{Process.GetCurrentProcess().SessionId}")`, accepts connections from `TaskbarTap.dll` (supporting re-connections after Explorer restarts), serializes `TapCommandFrame` via `TapProtocol.Encode` into a 24-byte stack/pooled buffer, and writes asynchronously without blocking the UI thread.

- [ ] **Step 5: Implement `TaskbarOrchestrator.cs`, `TrayIconController.cs`, and `Program.cs`**

- `TaskbarOrchestrator`:
  - Subscribes to `SetWinEventHook` (`EVENT_SYSTEM_FOREGROUND`, `EVENT_OBJECT_LOCATIONCHANGE` filtered to `OBJID_WINDOW`, `EVENT_SYSTEM_MINIMIZESTART`/`END`, `EVENT_OBJECT_SHOW`/`HIDE`/`DESTROY`).
  - Hidden `NativeWindow` listens for `TaskbarCreated`, waits 800ms, re-injects `TaskbarTap.dll`, and re-applies state.
  - Per-monitor state dictionary holding `ColorTransitionController`, last sampled color, last `TaskbarThemeMode`, and last applied command (avoiding redundant IPC writes).
  - 300ms `System.Windows.Forms.Timer` active only while at least one monitor is in `MaximizedAdaptive` with `!FreezeSampling`; 16ms animation timer active only while any monitor's `ColorTransitionController.IsAnimating` is true.
  - `RestoreAll()` sends `TapCommandType.RestoreAll` before shutdown.
- `TrayIconController`:
  - Clean programmatically drawn tray icon (so zero external `.ico` asset dependency is needed initially), `ContextMenuStrip` with:
    - 启用自适应融合 (CheckBox)
    - 桌面样式 -> 完全透明 (`Clear`) / 亚克力 (`Acrylic`) / 模糊 (`Blur`) / 系统默认 (`Default`)
    - 排除当前/最近最大化应用 (dynamic menu item showing process name) + 打开配置文件 (`config.json`)
    - 开机自启 (CheckBox)
    - 重新挂载任务栏
    - 退出
- `Program.cs`:
  - Single-instance `Mutex("Local\\AdaptiveTaskbar_SingleInstance")`.
  - Checks if `TranslucentTB` process is running; if so, shows a non-blocking tray balloon / dialog explaining that Windows 11 allows only one XAML taskbar customizer and asking the user to close TranslucentTB before clicking "重新挂载任务栏".
  - Wires `AppConfigStore`, `TapPipeServer`, `TapInjector`, `TaskbarOrchestrator`, `TrayIconController`, and guarantees `RestoreAll()` on `ApplicationExit` / `ProcessExit`.

- [ ] **Step 6: Build solution and run full test suite**

Run: `dotnet build AdaptiveTaskbar.sln -c Release` and `dotnet test tests/AdaptiveTaskbar.Core.Tests/AdaptiveTaskbar.Core.Tests.csproj -c Release`
Expected: 0 build errors, 0 warnings on Core/App, all unit tests PASS.

- [ ] **Step 7: Commit**

```powershell
git add AdaptiveTaskbar.sln src/AdaptiveTaskbar.App
git commit -m "feat: implement AdaptiveTaskbar Windows desktop app, tray UI, and orchestrator"
```

---

### Task 7: Root Packaging Script & End-to-End Verification on Windows 11 26H2

**Files:**
- Create: `build.ps1`
- Create: `README.md`

**Interfaces:**
- Consumes: `src/TaskbarTap/build.ps1`, `AdaptiveTaskbar.sln`
- Produces: `dist/AdaptiveTaskbar.App.exe` + `dist/TaskbarTap.dll` + dependencies ready to run

- [ ] **Step 1: Create root `build.ps1` and concise `README.md`**

`build.ps1` builds `TaskbarTap.dll` (via `src/TaskbarTap/build.ps1`), runs `dotnet test -c Release`, publishes `AdaptiveTaskbar.App` (`dotnet publish src/AdaptiveTaskbar.App/AdaptiveTaskbar.App.csproj -c Release -r win-x64 --no-self-contained -o dist`), and copies `TaskbarTap.dll` into `dist/`.
`README.md` documents usage, prerequisites (closing TranslucentTB before launch), config location (`%AppData%\AdaptiveTaskbar\config.json`), and build command.

- [ ] **Step 2: Run full end-to-end build and test verification**

Run: `powershell -ExecutionPolicy Bypass -File build.ps1`
Expected: `protocol_check.exe` PASS, `dotnet test` PASS (all tests green), `dist/AdaptiveTaskbar.App.exe` and `dist/TaskbarTap.dll` both exist and are non-empty.

- [ ] **Step 3: Live smoke test checklist (coordinated with user)**

Confirm with the user to close `TranslucentTB`, launch `dist\AdaptiveTaskbar.App.exe`, and verify on their Windows 11 26H2 top taskbar:
1. Desktop with no maximized window -> taskbar is fully transparent (`Clear`) with white text/icons.
2. Maximize light Edge window -> taskbar smoothly transitions to seamless solid light blue-white with **black** text/icons and no dividing stroke line.
3. Maximize a dark app (e.g., terminal/dark editor) -> taskbar smoothly transitions to seamless dark solid with **white** text/icons.
4. Open Start Menu over maximized Edge -> taskbar stays frozen without flashing.
5. Open a small floating window (e.g., Calculator) over maximized Edge -> taskbar stays fused to Edge.
6. Snap two windows side-by-side (non-maximized) -> taskbar stays transparent (`Clear`).
7. Click Tray -> 退出 -> taskbar cleanly restores Windows default look.

- [ ] **Step 4: Final commit**

```powershell
git add build.ps1 README.md
git commit -m "chore: add root build script and documentation"
```
