param(
  [ValidateSet('Debug', 'Release', 'RelWithDebInfo')]
  [string]$Configuration = 'RelWithDebInfo',
  [string]$Version = '0.2.0',
  [string]$OutputDir = ''
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

if ([string]::IsNullOrWhiteSpace($OutputDir)) {
  $OutputDir = Join-Path $root 'dist'
}

$dll = Join-Path $root "build\windows-x64\$Configuration\antisnipe-obs-helper.dll"
if (-not (Test-Path $dll)) {
  Write-Host "[missing] $dll"
  Write-Host "Run scripts\build-windows.ps1 first."
  exit 1
}

$safeVersion = $Version.TrimStart('v')
$packageName = "AntiSnipe-OBS-Helper-$safeVersion-windows-x64"
$staging = Join-Path $root "build\package\$packageName"
$zipPath = Join-Path $OutputDir "$packageName.zip"

if (Test-Path $staging) {
  Remove-Item -LiteralPath $staging -Recurse -Force
}

New-Item -ItemType Directory -Force -Path (Join-Path $staging 'plugin\bin\64bit') | Out-Null
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null

Copy-Item -LiteralPath $dll -Destination (Join-Path $staging 'plugin\bin\64bit\antisnipe-obs-helper.dll') -Force
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $staging 'LICENSE.txt') -Force
Copy-Item -LiteralPath (Join-Path $root 'packaging\windows\README.md') -Destination (Join-Path $staging 'README.md') -Force
Copy-Item -LiteralPath (Join-Path $root 'packaging\windows\install-windows.ps1') -Destination (Join-Path $staging 'install-windows.ps1') -Force
Copy-Item -LiteralPath (Join-Path $root 'packaging\windows\Install AntiSnipe OBS Helper.bat') -Destination (Join-Path $staging 'Install AntiSnipe OBS Helper.bat') -Force

if (Test-Path $zipPath) {
  Remove-Item -LiteralPath $zipPath -Force
}

Compress-Archive -Path (Join-Path $staging '*') -DestinationPath $zipPath -Force

Write-Host ''
Write-Host "Packaged: $zipPath"
