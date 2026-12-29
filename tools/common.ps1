# Shared settings for the build / install / self-test scripts.
$Root      = Split-Path $PSScriptRoot -Parent
# GOTHIC_DIR = another game to test in, for example a copy of Gothic or Gothic II
$Archolos  = if ($env:GOTHIC_DIR) { $env:GOTHIC_DIR } else { "C:\Program Files (x86)\Steam\steamapps\common\TheChroniclesOfMyrtana" }
$System    = Join-Path $Archolos "System"
$Autorun   = Join-Path $System "Autorun"
$PluginDll = Join-Path $Autorun "zFastSaveLoad.dll"
$PluginMenu = Join-Path $Autorun "zFastSaveLoad.d"
$SharedMenu = Join-Path $Autorun "zMimikkk.d"        # the page of all my plugins in the menu of Union
$Logs      = Join-Path $System "zFastSaveLoad"
$Exe       = if (Test-Path (Join-Path $System "Gothic2.exe")) { "Gothic2.exe" } else { "GothicMod.exe" }
$BuildDir  = if ($Exe -eq "Gothic2.exe") { "build" } else { "build-g1" }
$Engine    = if ($Exe -eq "Gothic2.exe") { "G2A" } else { "G1" }
$BuildDll  = Join-Path $Root (Join-Path $BuildDir "zFastSaveLoad.dll")
$BuildMenu = Join-Path $Root $(if ($BuildDir -like "*g1*") { "menu\zFastSaveLoad-g1.d" } else { "menu\zFastSaveLoad-g2a.d" })   # made by menu\menu.pl
$VsVars    = ""   # path to vcvarsall.bat; empty = find the newest Visual Studio or Build Tools with C++
$env:PATH += ";C:\Program Files (x86)\Microsoft Visual Studio\Installer"

function Find-VsVars {
  $vswhere = "C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe"
  if (Test-Path $vswhere) {
    # -products * includes the Build Tools, which vswhere leaves out by default
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vs) { return Join-Path $vs "VC\Auxiliary\Build\vcvarsall.bat" }
  }
  throw "no Visual Studio or Build Tools with C++ found - install one, or set `$VsVars in tools\common.ps1"
}
function Invoke-Build {
  if (-not $VsVars) { $VsVars = Find-VsVars }
  if (-not (Test-Path (Join-Path $Root "$BuildDir\build.ninja"))) {
    $out = cmd /c "`"$VsVars`" x86 >nul && cmake -S `"$Root`" -B `"$Root\$BuildDir`" -G Ninja -DENGINE=$Engine -DCMAKE_BUILD_TYPE=Release 2>&1"
    if ($LASTEXITCODE -ne 0) { $out | Select-Object -Last 30; throw "cmake configure failed" }
  }
  $out = cmd /c "`"$VsVars`" x86 >nul && cmake --build `"$Root\$BuildDir`" 2>&1"
  if ($LASTEXITCODE -ne 0) { $out | Select-String 'error|FAILED' | Select-Object -First 30; throw "build failed" }
  Write-Host "build ok: $BuildDll"
}
function Assert-GameClosed {
  if (Get-Process Gothic2, GothicMod -ErrorAction SilentlyContinue) { throw "Gothic is running - close the game first" }
}
