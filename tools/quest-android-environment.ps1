param(
    [string]$ToolchainRoot = (Join-Path $PSScriptRoot '..\build\android-toolchain'),
    [switch]$InstallSdkPackages,
    [switch]$BuildApk
)

$ErrorActionPreference = 'Stop'
$root = [System.IO.Path]::GetFullPath($ToolchainRoot)
$sdk = Join-Path $root 'android-sdk'
$jdk = Get-ChildItem -Path (Join-Path $root 'jdk') -Directory -ErrorAction SilentlyContinue |
    Where-Object { Test-Path (Join-Path $_.FullName 'bin\java.exe') } |
    Select-Object -First 1 -ExpandProperty FullName

if (-not $jdk) {
    throw "Local JDK 17 not found under $(Join-Path $root 'jdk')."
}
$javaVersion = (& (Join-Path $jdk 'bin\java.exe') -version 2>&1 | Out-String)
if ($javaVersion -notmatch 'version "17\.') {
    throw "Expected local JDK 17, found: $javaVersion"
}

$cmdlineTools = Join-Path $sdk 'cmdline-tools\latest\bin\sdkmanager.bat'
if (-not (Test-Path -LiteralPath $cmdlineTools)) {
    $archive = Join-Path $root 'downloads\commandlinetools-win-15859902_latest.zip'
    if (-not (Test-Path -LiteralPath $archive)) {
        throw "Android SDK Command-line Tools are missing. Carlos must accept the official terms and save the official ZIP at $archive; see docs/quest/ANDROID_TOOLCHAIN.md."
    }
    $sha = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    $expectedSha = '90ae805d20434428bffcb699c290860f19bb5f66a67e6b330067e3de801fb04a'
    if ($sha -ne $expectedSha) { throw "Command-line Tools SHA-256 mismatch: $sha; expected $expectedSha." }

    $staging = Join-Path $root 'cmdline-tools-unpack'
    $target = Join-Path $sdk 'cmdline-tools\latest'
    if (Test-Path -LiteralPath $target) { throw "Refusing to overwrite existing tools: $target" }
    New-Item -ItemType Directory -Force -Path $staging | Out-Null
    New-Item -ItemType Directory -Force -Path (Split-Path $target -Parent) | Out-Null
    Expand-Archive -LiteralPath $archive -DestinationPath $staging
    $unpacked = Join-Path $staging 'cmdline-tools'
    if (-not (Test-Path -LiteralPath (Join-Path $unpacked 'bin\sdkmanager.bat'))) {
        throw 'Command-line Tools archive layout was unexpected; sdkmanager.bat was not found.'
    }
    Move-Item -LiteralPath $unpacked -Destination $target
    $cmdlineTools = Join-Path $target 'bin\sdkmanager.bat'
}

# Session-only environment. Nothing is written to user or machine environment settings.
$env:JAVA_HOME = $jdk
$env:ANDROID_HOME = $sdk
$env:ANDROID_SDK_ROOT = $sdk
$env:ANDROID_NDK_HOME = Join-Path $sdk 'ndk\27.3.13750724'
$env:PATH = "$(Join-Path $jdk 'bin');$(Join-Path $sdk 'platform-tools');$env:PATH"

Write-Output "JAVA_HOME=$env:JAVA_HOME"
Write-Output "ANDROID_HOME=$env:ANDROID_HOME"
Write-Output "ANDROID_NDK_HOME=$env:ANDROID_NDK_HOME"
& (Join-Path $jdk 'bin\java.exe') -version
$installedOutput = & $cmdlineTools --list_installed 2>&1
if ($LASTEXITCODE -ne 0) { throw "sdkmanager --list_installed failed ($LASTEXITCODE)." }
$installedOutput | Write-Output
$installedText = $installedOutput | Out-String

if ($InstallSdkPackages) {
    Write-Output 'Review each Android SDK license in the following interactive prompt. Accept only if authorized by Carlos.'
    & $cmdlineTools --licenses
    if ($LASTEXITCODE -ne 0) { throw "Android SDK license review/acceptance did not complete ($LASTEXITCODE)." }

    $packages = @(
        'platform-tools',
        'platforms;android-34',
        'build-tools;34.0.0',
        'ndk;27.3.13750724',
        'cmake;3.30.5'
    ) | Where-Object { $installedText -notmatch [regex]::Escape($_) }
    if ($packages.Count -eq 0) {
        Write-Output 'All requested Android SDK packages are already installed.'
    } else {
        Write-Output "Installing missing SDK packages: $($packages -join ', ')"
        & $cmdlineTools --install @packages
        if ($LASTEXITCODE -ne 0) { throw "Android SDK package installation failed ($LASTEXITCODE)." }
        $installedOutput = & $cmdlineTools --list_installed 2>&1
        if ($LASTEXITCODE -ne 0) { throw "sdkmanager --list_installed failed after installation ($LASTEXITCODE)." }
        $installedText = $installedOutput | Out-String
    }
}

if ($BuildApk) {
    $requiredPackages = @('platform-tools', 'platforms;android-34', 'build-tools;34.0.0', 'ndk;27.3.13750724', 'cmake;3.30.5')
    $missing = @($requiredPackages | Where-Object { $installedText -notmatch [regex]::Escape($_) })
    if ($missing.Count -gt 0) { throw "SDK packages missing; run with -InstallSdkPackages first: $($missing -join ', ')" }
    if (-not $env:VCPKG_ROOT -or -not (Test-Path (Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'))) {
        throw 'Set VCPKG_ROOT in this PowerShell session to an existing vcpkg checkout.'
    }

    $subst = Join-Path $env:SystemRoot 'System32\subst.exe'
    $usedDrives = @((Get-PSDrive -PSProvider FileSystem).Name)
    $drive = @('R','Q','P','O','N','M','L','K','J','I','H') | Where-Object { $_ -notin $usedDrives } | Select-Object -First 1
    if (-not $drive) { throw 'No free temporary drive letter is available to shorten the Gradle cache path.' }
    & $subst "$drive`:" $root
    if ($LASTEXITCODE -ne 0) { throw "Could not create temporary $drive`: drive mapping." }
    Write-Output "Gradle cache mapped temporarily to $drive`: to avoid the Windows MAX_PATH limit."

    $savedGradleHome = $env:GRADLE_USER_HOME
    $savedVcpkgDownloads = $env:VCPKG_DOWNLOADS
    try {
        # Prefab AAR paths exceed MAX_PATH with the checkout path plus Gradle cache;
        # use a temporary DOS drive only for the existing local cache.
        $env:GRADLE_USER_HOME = "$drive`:\build\android-toolchain\gradle-home"
        $env:VCPKG_DOWNLOADS = "$drive`:\build\android-toolchain\vcpkg-downloads"
        $python = Get-Command python.exe -ErrorAction SilentlyContinue
        if (-not $python) { throw 'python.exe was not found in PATH.' }
        & $python.Source (Join-Path $PSScriptRoot 'quest.py') --no-install
        if ($LASTEXITCODE -ne 0) { throw "Android APK build failed ($LASTEXITCODE)." }
    } finally {
        $env:GRADLE_USER_HOME = $savedGradleHome
        $env:VCPKG_DOWNLOADS = $savedVcpkgDownloads
        & $subst "$drive`:" /d | Out-Null
    }
}

Write-Output 'Toolchain environment is scoped to this PowerShell process.'
