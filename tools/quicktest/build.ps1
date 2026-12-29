# Builds bin\quicktest.exe and bin\quicklab.dll, the library that it puts into the test copies. Needs what the plugin needs, and the .NET SDK.
# The plugin itself is not built here, see the README.
. "$PSScriptRoot\..\common.ps1"
if (-not $VsVars) { $VsVars = Find-VsVars }
$lab = "$PSScriptRoot\quicklab"
$out = cmd /c "`"$VsVars`" x86 >nul && cmake -S `"$lab`" -B `"$lab\build`" -G Ninja -DCMAKE_BUILD_TYPE=Release 2>&1 && cmake --build `"$lab\build`" --target quicklab 2>&1"
if ($LASTEXITCODE) { $out | Select-String 'error|FAILED' | Select-Object -First 30; throw 'quicklab.dll was not built' }
dotnet build "$PSScriptRoot\tool\quicktest.csproj" -c Release -v quiet -nologo
exit $LASTEXITCODE
