param(
    [ValidatePattern('^[A-Za-z0-9_-]+\.exe$')]
    [string]$OutputName = 'cs2esp.exe'
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsRoot = & $vswhere -latest -products '*' -property installationPath
if (-not $vsRoot) { throw 'MSVC x64 is not installed.' }
& (Join-Path $vsRoot 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Expected x64 target environment.' }
$toolset = Get-ChildItem -LiteralPath (Join-Path $vsRoot 'VC\Tools\MSVC') -Directory |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'bin\Hostx64\x64\cl.exe') } |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
if (-not $toolset) { throw 'No installed Hostx64/x64 MSVC compiler found.' }
# An individually installed toolset can differ from Visual Studio's default.
$env:PATH = (Join-Path $toolset.FullName 'bin\Hostx64\x64') + ';' + $env:PATH
$env:INCLUDE = (Join-Path $toolset.FullName 'include') + ';' + $env:INCLUDE
$env:LIB = (Join-Path $toolset.FullName 'lib\x64') + ';' + $env:LIB
$outputDir = Join-Path $PSScriptRoot 'build\x64\Release'
$objectDir = Join-Path $PSScriptRoot 'build\obj\x64\Release'
$logDir = Join-Path $PSScriptRoot 'build\logs\x64\Release'
New-Item -ItemType Directory -Path $outputDir,$objectDir,$logDir -Force | Out-Null
$sources = @(Get-ChildItem -LiteralPath src -Filter '*.cpp' -File | ForEach-Object FullName)
$sources += @('vendor\imgui\imgui.cpp', 'vendor\imgui\imgui_draw.cpp', 'vendor\imgui\imgui_tables.cpp', 'vendor\imgui\imgui_widgets.cpp', 'vendor\imgui\backends\imgui_impl_win32.cpp', 'vendor\imgui\backends\imgui_impl_dx11.cpp')
$arguments = @('/nologo', '/std:c++17', '/EHsc', '/O2', '/MD', '/W4', '/WX', '/utf-8', '/DNDEBUG', '/D_CRT_SECURE_NO_WARNINGS', '/Isrc', '/Ivendor\imgui', '/Ivendor\imgui\backends', "/Fo$objectDir\", "/Fe$outputDir\$OutputName")
& cl.exe @arguments @sources /link /SUBSYSTEM:WINDOWS /MACHINE:X64 d3d11.lib dxgi.lib user32.lib gdi32.lib dwmapi.lib dcomp.lib 2>&1 | Tee-Object -FilePath (Join-Path $logDir 'build.log')
if ($LASTEXITCODE -ne 0) { throw "MSVC failed: $LASTEXITCODE" }
& dumpbin.exe /headers (Join-Path $outputDir $OutputName) | Tee-Object -FilePath (Join-Path $logDir 'dumpbin-headers.txt')
if ($LASTEXITCODE -ne 0) { throw "dumpbin failed: $LASTEXITCODE" }

