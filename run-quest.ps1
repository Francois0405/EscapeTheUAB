param(
    [switch]$NoInstall,
    [switch]$Doctor,
    [switch]$InstallOnly,
    [switch]$NoRun,
    [string]$Serial,
    [switch]$Logcat,
    [string]$Apk
)
$ErrorActionPreference = 'Stop'
$python = Get-Command python.exe -ErrorAction SilentlyContinue
if (-not $python) { $python = Get-Command py.exe -ErrorAction SilentlyContinue }
if (-not $python) { throw 'Python 3 was not found. Install it yourself and add it to PATH.' }
$script = Join-Path $PSScriptRoot 'tools\quest.py'
$argsList = @($script)
if ($NoInstall) { $argsList += '--no-install' }
if ($Doctor) { $argsList += '--doctor' }
if ($InstallOnly) { $argsList += '--install-only' }
if ($NoRun) { $argsList += '--no-run' }
if ($Serial) { $argsList += @('--serial', $Serial) }
if ($Logcat) { $argsList += '--logcat' }
if ($Apk) { $argsList += @('--apk', $Apk) }
& $python.Source @argsList
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
