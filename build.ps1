# Builds everything with the CMake and Ninja that ship inside Visual Studio.
#   .\build.ps1              build all plugins and the lab
#   .\build.ps1 Lurch lab    build only these
#   .\build.ps1 -Install     also copy the plugins to the system VST3 folder (Windows will ask for permission)
param([Parameter(ValueFromRemainingArguments)][string[]]$Targets, [switch]$Install)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Visual Studio with the C++ workload was not found.' }
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item "env:$($Matches[1])" $Matches[2] }
    }
    $tools = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake"
    $env:PATH = "$tools\CMake\bin;$tools\Ninja;$env:PATH"
}

if (-not (Test-Path build\release\build.ninja)) {
    cmake -S . -B build\release -G Ninja -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
$ninja = @('--build', 'build\release')
if ($Targets) {
    $ninja += '--target'
    $ninja += $Targets | ForEach-Object { if ($_ -eq 'lab') { 'lab' } else { "${_}_VST3" } }
}
cmake @ninja
if ($LASTEXITCODE) { exit $LASTEXITCODE }

if ($Install) {
    # Live and FL Studio only promise to look in the system folder, and writing there needs admin rights.
    $from = "$PSScriptRoot\build\release"
    $to = "$env:CommonProgramFiles\VST3\LibreDSP"
    $copy = "New-Item -ItemType Directory -Force '$to' | Out-Null; Get-ChildItem '$from\*_artefacts\Release\VST3\*.vst3' | Copy-Item -Destination '$to' -Recurse -Force"
    Start-Process powershell -Verb RunAs -Wait -WindowStyle Hidden -ArgumentList '-NoProfile', '-Command', $copy
    Get-ChildItem $to | ForEach-Object { "installed $($_.Name)" }
}
