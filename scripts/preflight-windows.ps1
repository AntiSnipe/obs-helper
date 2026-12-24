param(
  [string]$LibObsDir = $env:libobs_DIR,
  [string]$FrontendApiDir = $env:obs_frontend_api_DIR,
  [string]$W32PthreadsDir = $env:w32_pthreads_DIR,
  [string]$ObsCmakeFindersDir = $env:OBS_CMAKE_FINDERS_DIR,
  [string]$ObsDepsPrefix = $env:OBS_DEPS_PREFIX,
  [string]$ObsQtPrefix = $env:OBS_QT_PREFIX
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

# Default to the SDK that scripts/get-obs-sdk.ps1 sets up.
$sdkBuild = Join-Path $root '.sdk\obs-studio\build_x64'
if ([string]::IsNullOrWhiteSpace($LibObsDir)) { $LibObsDir = Join-Path $sdkBuild 'libobs' }
if ([string]::IsNullOrWhiteSpace($FrontendApiDir)) { $FrontendApiDir = Join-Path $sdkBuild 'frontend\api' }
$failed = $false

function Check-Command {
  param(
    [string]$Name,
    [string]$InstallHint
  )

  $cmd = Get-Command $Name -ErrorAction SilentlyContinue
  if ($cmd) {
    Write-Host "[ok] $Name found: $($cmd.Source)"
  } else {
    Write-Host "[missing] $Name"
    Write-Host "          $InstallHint"
    $script:failed = $true
  }
}

function Check-Path {
  param(
    [string]$Label,
    [string]$Path,
    [string]$FileName,
    [string]$Hint
  )

  if ([string]::IsNullOrWhiteSpace($Path)) {
    Write-Host "[missing] $Label path"
    Write-Host "          $Hint"
    $script:failed = $true
    return
  }

  $candidate = Join-Path $Path $FileName
  if (Test-Path $candidate) {
    Write-Host "[ok] $Label config found: $candidate"
  } else {
    Write-Host "[missing] $Label config at: $candidate"
    Write-Host "          $Hint"
    $script:failed = $true
  }
}

function Get-ObsBuildDir {
  param([string]$LibObsPath)
  if ([string]::IsNullOrWhiteSpace($LibObsPath)) { return $null }
  return Split-Path -Parent $LibObsPath
}

function Get-ObsSourceDir {
  param([string]$LibObsPath)
  $buildDir = Get-ObsBuildDir $LibObsPath
  if ([string]::IsNullOrWhiteSpace($buildDir)) { return $null }
  return Split-Path -Parent $buildDir
}

Write-Host "AntiSnipe OBS Helper Windows build preflight"
Write-Host ""

if ([string]::IsNullOrWhiteSpace($W32PthreadsDir) -and -not [string]::IsNullOrWhiteSpace($LibObsDir)) {
  $obsBuildDir = Get-ObsBuildDir $LibObsDir
  $inferred = Join-Path $obsBuildDir "deps\w32-pthreads"
  if (Test-Path (Join-Path $inferred "w32-pthreadsConfig.cmake")) {
    $W32PthreadsDir = $inferred
  }
}

if ([string]::IsNullOrWhiteSpace($ObsCmakeFindersDir) -and -not [string]::IsNullOrWhiteSpace($LibObsDir)) {
  $obsSourceDir = Get-ObsSourceDir $LibObsDir
  $inferred = Join-Path $obsSourceDir "cmake\finders"
  if (Test-Path (Join-Path $inferred "FindUthash.cmake")) {
    $ObsCmakeFindersDir = $inferred
  }
}

if ([string]::IsNullOrWhiteSpace($ObsDepsPrefix) -and -not [string]::IsNullOrWhiteSpace($LibObsDir)) {
  $obsSourceDir = Get-ObsSourceDir $LibObsDir
  $depsRoot = Join-Path $obsSourceDir ".deps"
  if (Test-Path $depsRoot) {
    $prefix = Get-ChildItem $depsRoot -Directory |
      Where-Object { $_.Name -match '^obs-deps-\d.*-x64$' } |
      Sort-Object LastWriteTime -Descending |
      Select-Object -First 1
    if ($prefix) {
      $ObsDepsPrefix = $prefix.FullName
    }
  }
}

if ([string]::IsNullOrWhiteSpace($ObsQtPrefix) -and -not [string]::IsNullOrWhiteSpace($LibObsDir)) {
  $obsSourceDir = Get-ObsSourceDir $LibObsDir
  $depsRoot = Join-Path $obsSourceDir ".deps"
  if (Test-Path $depsRoot) {
    $prefix = Get-ChildItem $depsRoot -Directory |
      Where-Object { $_.Name -match '^obs-deps-qt6-.*-x64$' } |
      Sort-Object LastWriteTime -Descending |
      Select-Object -First 1
    if ($prefix) {
      $ObsQtPrefix = $prefix.FullName
    }
  }
}

Check-Command "cmake" "Install CMake 3.28+ and make sure it is on PATH."

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = $null
if (Test-Path $vswhere) {
  $vs = & $vswhere -products * -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
}
if ($vs) {
  Write-Host "[ok] Visual Studio 2022 C++ tools found: $vs"
} else {
  Write-Host "[missing] Visual Studio 2022 C++ tools"
  Write-Host "          Install Visual Studio 2022 Build Tools with 'Desktop development with C++'."
  $failed = $true
}


Check-Path "libobs" $LibObsDir "libobsConfig.cmake" "Run scripts/get-obs-sdk.ps1, or set env:libobs_DIR to the folder containing libobsConfig.cmake."
Check-Path "obs-frontend-api" $FrontendApiDir "obs-frontend-apiConfig.cmake" "Run scripts/get-obs-sdk.ps1, or set env:obs_frontend_api_DIR to the folder containing obs-frontend-apiConfig.cmake."
Check-Path "w32-pthreads" $W32PthreadsDir "w32-pthreadsConfig.cmake" "Set env:w32_pthreads_DIR to the folder containing w32-pthreadsConfig.cmake. For a local OBS build this is usually build_x64\deps\w32-pthreads."
Check-Path "OBS CMake finders" $ObsCmakeFindersDir "FindUthash.cmake" "Set env:OBS_CMAKE_FINDERS_DIR to the OBS source cmake\finders folder."
Check-Path "OBS deps prefix" $ObsDepsPrefix "include\simde\simde-common.h" "Set env:OBS_DEPS_PREFIX to the extracted obs-deps x64 folder under obs-studio\.deps."
Check-Path "OBS Qt prefix" $ObsQtPrefix "lib\cmake\Qt6\Qt6Config.cmake" "Set env:OBS_QT_PREFIX to the extracted obs-deps-qt6 x64 folder under obs-studio\.deps."

Write-Host ""
if ($failed) {
  Write-Host "Preflight failed. Fix the missing items above, then run this script again."
  exit 1
}

Write-Host "Preflight passed. You can run scripts/build-windows.ps1 next."
