param(
    [string]$Configuration = "Release",
    [string]$OutDir = "$PSScriptRoot\dist"
)

$ErrorActionPreference = 'Stop'

function Find-DotNet {
    $localDotNet = Join-Path $env:LOCALAPPDATA 'Microsoft\dotnet\dotnet.exe'
    if (Test-Path $localDotNet) {
        $sdks = & $localDotNet --list-sdks 2>$null
        if ($sdks) { return $localDotNet }
    }
    $cmd = Get-Command 'dotnet' -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "dotnet SDK not found. Please install .NET 8 SDK."
}

$dotnet = Find-DotNet
Write-Host "[AdaptiveTaskbar] Using dotnet: $dotnet"

Write-Host "[AdaptiveTaskbar] Step 1/3: Building native TaskbarTap.dll..."
$tapOut = Join-Path $PSScriptRoot 'src\TaskbarTap\out'
& powershell -ExecutionPolicy Bypass -File "$PSScriptRoot\src\TaskbarTap\build.ps1" -OutDir $tapOut
if ($LASTEXITCODE -ne 0) { throw "TaskbarTap build failed" }

Write-Host "[AdaptiveTaskbar] Step 2/3: Running unit tests..."
& $dotnet test "$PSScriptRoot\tests\AdaptiveTaskbar.Core.Tests\AdaptiveTaskbar.Core.Tests.csproj" -c $Configuration --no-restore
if ($LASTEXITCODE -ne 0) { throw "Unit tests failed" }

Write-Host "[AdaptiveTaskbar] Step 3/3: Publishing AdaptiveTaskbar.App to $OutDir..."
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

# If an older TaskbarTap.dll is still mapped in explorer.exe, rename it out of the way so rebuilds succeed.
$existingTap = Join-Path $OutDir 'TaskbarTap.dll'
if (Test-Path $existingTap) {
    try {
        Remove-Item -Force $existingTap -ErrorAction Stop
    } catch {
        $staleName = "TaskbarTap.locked.$(Get-Date -Format 'yyyyMMddHHmmss').tmp"
        Write-Host "[AdaptiveTaskbar] Existing TaskbarTap.dll is in use by explorer.exe; renaming to $staleName"
        Move-Item -Force $existingTap (Join-Path $OutDir $staleName)
    }
}
Get-ChildItem -Path $OutDir -Filter 'TaskbarTap.locked.*.tmp' -ErrorAction SilentlyContinue | ForEach-Object {
    try { Remove-Item -Force $_.FullName -ErrorAction Stop } catch { }
}

# Clean stale build artifacts so dist\ stays clean with only the release binaries.
Get-ChildItem -Path $OutDir -File -ErrorAction SilentlyContinue | Where-Object {
    $_.Name -notlike 'TaskbarTap.locked.*.tmp' -and $_.Name -ne 'config.json'
} | ForEach-Object {
    try { Remove-Item -Force $_.FullName -ErrorAction Stop } catch { }
}

& $dotnet publish "$PSScriptRoot\src\AdaptiveTaskbar.App\AdaptiveTaskbar.App.csproj" `
    -c $Configuration -r win-x64 --no-self-contained `
    -p:PublishSingleFile=true `
    -p:DebugType=none `
    -p:DebugSymbols=false `
    -p:Deterministic=true `
    -o $OutDir
if ($LASTEXITCODE -ne 0) { throw "App publish failed" }

Copy-Item (Join-Path $tapOut 'TaskbarTap.dll') (Join-Path $OutDir 'TaskbarTap.dll') -Force

Write-Host ""
Write-Host "[AdaptiveTaskbar] Build & packaging complete!"
Write-Host "  App: $(Join-Path $OutDir 'AdaptiveTaskbar.App.exe')"
Write-Host "  TAP: $(Join-Path $OutDir 'TaskbarTap.dll')"
