param(
    [string]$OutDir = "$PSScriptRoot\out"
)

$ErrorActionPreference = 'Stop'

function Find-Clang {
    $cmd = Get-Command 'clang++' -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $localBase = Join-Path $env:LOCALAPPDATA 'llvm-mingw'
    if (Test-Path $localBase) {
        $found = Get-ChildItem -Path $localBase -Recurse -Filter 'clang++.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    throw "clang++.exe not found. Please install LLVM-MinGW UCRT."
}

$clang = Find-Clang
$clangDir = Split-Path -Parent $clang
$objdump = Join-Path $clangDir 'llvm-objdump.exe'

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$protocolCheckExe = Join-Path $OutDir 'protocol_check.exe'
$dllOut = Join-Path $OutDir 'TaskbarTap.dll'

Write-Host "[TaskbarTap] Building protocol_check.exe with $clang..."
& $clang -std=c++20 -O2 -Wall -Wextra -Werror `
    "$PSScriptRoot\protocol_check.cpp" `
    -static -o $protocolCheckExe
if ($LASTEXITCODE -ne 0) { throw "protocol_check build failed" }

Write-Host "[TaskbarTap] Running protocol_check.exe..."
& $protocolCheckExe
if ($LASTEXITCODE -ne 0) { throw "protocol_check failed with exit code $LASTEXITCODE" }

Write-Host "[TaskbarTap] Building TaskbarTap.dll (x64)..."
& $clang -std=c++20 -O2 -s -Wall -Wextra -shared `
    "-ffile-prefix-map=$PSScriptRoot=." `
    "$PSScriptRoot\dllmain.cpp" `
    "$PSScriptRoot\taskbar_tap_site.cpp" `
    "$PSScriptRoot\TaskbarTap.def" `
    -static-libgcc -static-libstdc++ `
    -lole32 -loleaut32 -luuid -luser32 -ladvapi32 -lruntimeobject `
    -o $dllOut
if ($LASTEXITCODE -ne 0) { throw "TaskbarTap.dll build failed" }

if (Test-Path $objdump) {
    Write-Host "[TaskbarTap] Checking exports and DLL dependencies..."
    $exports = & $objdump -p $dllOut | Select-String -Pattern 'DllGetClassObject|DllCanUnloadNow|DLL Name:'
    $exports | ForEach-Object { Write-Host "  $_" }
}

Write-Host "[TaskbarTap] Built successfully: $dllOut"
