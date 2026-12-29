# The tests of the comparison, the rules and the logs. No game is needed.
#   tools\quicktest\test.ps1 [part of a name]
param([string]$Name = '')
dotnet build "$PSScriptRoot\unit\Tests.csproj" -c Release -v quiet -nologo
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& "$PSScriptRoot\unit\bin\Tests.exe" $Name
exit $LASTEXITCODE
