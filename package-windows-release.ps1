# Empaqueta el build Windows Release. Con -Build compila antes; sin el, reutiliza el existente.
param([switch]$Build)
$ErrorActionPreference = 'Stop'
$repoRoot = $PSScriptRoot
$buildDirectory = Join-Path $repoRoot 'build\windows-release'
$binaryDirectory = Join-Path $buildDirectory 'bin'
$exe = Join-Path $binaryDirectory 'EntornVGI.exe'
$assets = Join-Path $binaryDirectory 'assets'

if ($Build) {
    $shell = (Get-Process -Id $PID).Path
    & $shell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $repoRoot 'run-windows.ps1') -Configuration Release -NoRun
    if ($LASTEXITCODE -ne 0) { throw 'La compilacion Release ha fallado; no se empaqueta.' }
}

if (-not (Test-Path -LiteralPath $exe) -or -not (Test-Path -LiteralPath $assets -PathType Container)) {
    throw "No hay un build Windows Release empaquetable en $binaryDirectory. Ejecuta .\package-windows-release.ps1 -Build."
}
# Solo Release: un build Debug llevaria el editor (F6) y los paneles de depuracion.
$cache = Join-Path $buildDirectory 'CMakeCache.txt'
if (-not (Test-Path -LiteralPath $cache) -or
    -not (Select-String -LiteralPath $cache -Pattern '^CMAKE_BUILD_TYPE:\w+=Release$' -Quiet)) {
    throw "$buildDirectory no esta configurado como Release; no se empaqueta."
}

# Runtime de Visual C++: sin estas DLL el juego no arranca en un PC sin Visual Studio.
$redistRoot = $env:VCToolsRedistDir
if (-not $redistRoot) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $vsPath = & $vswhere -latest -prerelease -products * -property installationPath
        if ($vsPath) {
            $redistRoot = Get-ChildItem -Path (Join-Path $vsPath 'VC\Redist\MSVC') -Directory -ErrorAction SilentlyContinue |
                Where-Object { $_.Name -match '^\d+(\.\d+)+$' } |
                Sort-Object { [version]$_.Name } -Descending |
                Select-Object -First 1 -ExpandProperty FullName
        }
    }
}
$crtDirectory = $null
if ($redistRoot) {
    $crtDirectory = Get-ChildItem -Path (Join-Path $redistRoot 'x64') -Directory -Filter 'Microsoft.VC*.CRT' -ErrorAction SilentlyContinue |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $crtDirectory) {
    throw 'No se encuentra el runtime redistribuible de Visual C++ (VC\Redist\MSVC). Instalalo desde Visual Studio Installer.'
}

$version = 'unknown'
$gradle = Get-Content -LiteralPath (Join-Path $repoRoot 'android\app\build.gradle') -Raw
if ($gradle -match 'gameVersionName\s*=\s*"([^"]+)"') { $version = $Matches[1] }
$commit = 'unknown'
if (Get-Command git -ErrorAction SilentlyContinue) {
    $head = git -C $repoRoot rev-parse --short HEAD
    if ($LASTEXITCODE -eq 0) {
        $commit = $head
        if (git -C $repoRoot status --porcelain --untracked-files=no) { $commit += '-dirty' }
    }
}

$distRoot = Join-Path $repoRoot 'build\dist'
$packageName = "EscapeTheUAB-windows-x64-$version-$commit-" + (Get-Date -Format 'yyyyMMdd-HHmmss')
$packageDirectory = Join-Path $distRoot $packageName
New-Item -ItemType Directory -Path $packageDirectory -Force | Out-Null
Copy-Item -LiteralPath $exe -Destination $packageDirectory
Copy-Item -LiteralPath $assets -Destination (Join-Path $packageDirectory 'assets') -Recurse
Get-ChildItem -LiteralPath $binaryDirectory -Filter '*.dll' -File |
    Copy-Item -Destination $packageDirectory
Get-ChildItem -LiteralPath $crtDirectory -Filter '*.dll' -File |
    Copy-Item -Destination $packageDirectory -Force
# Ficheros de trabajo que el juego no carga.
Get-ChildItem -LiteralPath (Join-Path $packageDirectory 'assets') -Recurse -File -Force |
    Where-Object { $_.Name -match '\.(blend\d*|bak)$|\.tmp-|^\.gitkeep$|^\.DS_Store$' } |
    Remove-Item -Force

@'
@echo off
cd /d "%~dp0"
start "" "EntornVGI.exe" %*
'@ | Set-Content -LiteralPath (Join-Path $packageDirectory 'run.bat') -Encoding Ascii
@'
EscapeTheUAB - Windows 10/11 x64

Ejecuta run.bat. Hace falta un driver con OpenGL 3.3 o superior.

WASD y raton: moverse y mirar.  Shift: correr.  Ctrl: agacharse.
E: interactuar o coger (mantener para lanzar).  F: linterna.
Tab: inventario y misiones.  Esc: pausa.  F4: multijugador.
'@ | Set-Content -LiteralPath (Join-Path $packageDirectory 'LEEME.txt') -Encoding Ascii
@'
Local Release package. Do not upload or distribute yet.

The repository's asset license review has unresolved entries. Clear and document
those rights before distributing this package on itch.io, Steam, or elsewhere.
'@ | Set-Content -LiteralPath (Join-Path $packageDirectory 'DISTRIBUTION_BLOCKED.txt') -Encoding UTF8

$archive = "$packageDirectory.zip"
Compress-Archive -LiteralPath $packageDirectory -DestinationPath $archive -CompressionLevel Optimal
$hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
"$hash  $packageName.zip" | Set-Content -LiteralPath "$archive.sha256" -Encoding Ascii
Write-Host "[EscapeTheUAB] Paquete Release local: $archive" -ForegroundColor Green
