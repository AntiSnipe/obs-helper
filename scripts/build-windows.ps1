param(
  [string]$LibObsDir = $env:libobs_DIR,
  [string]$FrontendApiDir = $env:obs_frontend_api_DIR,
  [string]$W32PthreadsDir = $env:w32_pthreads_DIR,
  [string]$ObsCmakeFindersDir = $env:OBS_CMAKE_FINDERS_DIR,
  [string]$ObsDepsPrefix = $env:OBS_DEPS_PREFIX,
  [string]$ObsQtPrefix = $env:OBS_QT_PREFIX,
  [ValidateSet('Debug', 'Release', 'RelWithDebInfo')]
  [string]$Configuration = 'RelWithDebInfo'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

# Default to the SDK that scripts/get-obs-sdk.ps1 sets up.
$sdkBuild = Join-Path $root '.sdk\obs-studio\build_x64'
if ([string]::IsNullOrWhiteSpace($LibObsDir)) { $LibObsDir = Join-Path $sdkBuild 'libobs' }
if ([string]::IsNullOrWhiteSpace($FrontendApiDir)) { $FrontendApiDir = Join-Path $sdkBuild 'frontend\api' }
Set-Location $root

function Convert-ToCMakePath {
  param([string]$Path)
  if ([string]::IsNullOrWhiteSpace($Path)) { return $Path }
  return $Path.Replace('\', '/')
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

if ([string]::IsNullOrWhiteSpace($W32PthreadsDir) -and -not [string]::IsNullOrWhiteSpace($LibObsDir)) {
  $obsBuildDir = Split-Path -Parent $LibObsDir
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

& (Join-Path $PSScriptRoot 'preflight-windows.ps1') `
  -LibObsDir $LibObsDir `
  -FrontendApiDir $FrontendApiDir `
  -W32PthreadsDir $W32PthreadsDir `
  -ObsCmakeFindersDir $ObsCmakeFindersDir `
  -ObsDepsPrefix $ObsDepsPrefix `
  -ObsQtPrefix $ObsQtPrefix
if (-not $?) {
  exit 1
}

$cmakePrefixPath = "$(Convert-ToCMakePath $ObsDepsPrefix);$(Convert-ToCMakePath $ObsQtPrefix)"

cmake --preset windows-x64 `
  -Dlibobs_DIR="$(Convert-ToCMakePath $LibObsDir)" `
  -Dobs-frontend-api_DIR="$(Convert-ToCMakePath $FrontendApiDir)" `
  -Dw32-pthreads_DIR="$(Convert-ToCMakePath $W32PthreadsDir)" `
  -DCMAKE_MODULE_PATH="$(Convert-ToCMakePath $ObsCmakeFindersDir)" `
  -DCMAKE_PREFIX_PATH="$cmakePrefixPath"

if ($LASTEXITCODE -ne 0) { exit 1 }

cmake --build --preset windows-x64 --config $Configuration
if ($LASTEXITCODE -ne 0) { exit 1 }

$dll = Join-Path $root "build/windows-x64/$Configuration/antisnipe-obs-helper.dll"
if (Test-Path $dll) {
  Write-Host ""
  Write-Host "Built: $dll"
} else {
  Write-Host ""
  Write-Host "Build finished, but expected DLL was not found at: $dll"
  exit 1
}
