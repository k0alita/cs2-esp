param(
    [ValidatePattern('^[A-Za-z0-9_-]+\.exe$')]
    [string]$OutputName = 'cs2esp.exe'
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
& (Join-Path $PSScriptRoot 'build-msvc.ps1') -OutputName $OutputName
if ($LASTEXITCODE -ne 0) { throw "Application build failed: $LASTEXITCODE" }
New-Item -ItemType Directory -Path build\tests -Force | Out-Null
$objects = @(Get-ChildItem -LiteralPath build\obj\x64\Release -Filter '*.obj' |
    Where-Object Name -NE 'main.obj' | ForEach-Object FullName)
& cl.exe /nologo /std:c++17 /EHsc /O2 /MD /W4 /WX /utf-8 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /Isrc /Ivendor\imgui /Ivendor\imgui\backends /Fobuild\tests\feature_tests.obj /Febuild\tests\feature_tests.exe tests\features.cpp @objects /link /SUBSYSTEM:CONSOLE /MACHINE:X64 d3d11.lib dxgi.lib user32.lib gdi32.lib dwmapi.lib dcomp.lib 2>&1 |
    Tee-Object -FilePath build\tests\features-build.log
if ($LASTEXITCODE -ne 0) { throw "Test build failed: $LASTEXITCODE" }
& .\build\tests\feature_tests.exe 2>&1 | Tee-Object -FilePath build\tests\features-result.log
if ($LASTEXITCODE -ne 0) { throw "Tests failed: $LASTEXITCODE" }

