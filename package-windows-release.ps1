# Empaqueta el build Windows Release existente; no configura ni compila.
$ErrorActionPreference = 'Stop'
$repoRoot = $PSScriptRoot
$binaryDirectory = Join-Path $repoRoot 'build\windows-release\bin'
$exe = Join-Path $binaryDirectory 'EntornVGI.exe'
$assets = Join-Path $binaryDirectory 'assets'
if (-not (Test-Path -LiteralPath $exe) -or -not (Test-Path -LiteralPath $assets -PathType Container)) {
    throw "No hay un build Windows Release empaquetable en $binaryDirectory. Ejecuta run-windows.cmd -Configuration Release -NoRun primero."
}

$distRoot = Join-Path $repoRoot 'build\dist'
$packageName = 'EscapeTheUAB-windows-x64-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
$packageDirectory = Join-Path $distRoot $packageName
New-Item -ItemType Directory -Path $packageDirectory -Force | Out-Null
Copy-Item -LiteralPath $exe -Destination (Join-Path $packageDirectory 'EntornVGI.exe')
Copy-Item -LiteralPath $assets -Destination (Join-Path $packageDirectory 'assets') -Recurse
Get-ChildItem -LiteralPath $binaryDirectory -Filter '*.dll' -File |
    Copy-Item -Destination $packageDirectory
@'
@echo off
cd /d "%~dp0"
EntornVGI.exe %*
'@ | Set-Content -LiteralPath (Join-Path $packageDirectory 'run.bat') -Encoding Ascii
@'
Local Release package. Do not upload or distribute yet.

The repository's asset license review has unresolved entries. Clear and document
those rights before distributing this package on itch.io, Steam, or elsewhere.
'@ | Set-Content -LiteralPath (Join-Path $packageDirectory 'DISTRIBUTION_BLOCKED.txt') -Encoding UTF8
$archive = "$packageDirectory.zip"
Compress-Archive -Path (Join-Path $packageDirectory '*') -DestinationPath $archive -CompressionLevel Optimal
Write-Host "[EscapeTheUAB] Paquete Release local: $archive" -ForegroundColor Green
