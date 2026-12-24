param(
  [string]$ObsPluginsDir = (Join-Path $env:ProgramData 'obs-studio\plugins'),
  [switch]$NoElevate,
  [switch]$SkipObsConfig,
  [switch]$NoPause
)

$ErrorActionPreference = 'Stop'

function Test-IsAdmin {
  $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
  $principal = New-Object Security.Principal.WindowsPrincipal($identity)
  return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Enable-ObsCustomServerVodTrack {
  if ([string]::IsNullOrWhiteSpace($env:APPDATA)) {
    throw 'APPDATA is not set, so the OBS settings folder could not be found.'
  }

  $obsConfigDir = Join-Path $env:APPDATA 'obs-studio'
  $userIni = Join-Path $obsConfigDir 'user.ini'

  New-Item -ItemType Directory -Force -Path $obsConfigDir | Out-Null

  if (Test-Path $userIni) {
    $timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $backupPath = "$userIni.antisnipe-backup-$timestamp"
    Copy-Item -LiteralPath $userIni -Destination $backupPath -Force
    Write-Host "[ok] Backed up OBS settings: $backupPath"
    $content = Get-Content -LiteralPath $userIni -Raw
  } else {
    $content = ''
  }

  $lines = New-Object 'System.Collections.Generic.List[string]'
  if (-not [string]::IsNullOrEmpty($content)) {
    foreach ($line in ($content -split "`r?`n", -1)) {
      $lines.Add($line)
    }

    while ($lines.Count -gt 0 -and $lines[$lines.Count - 1].Length -eq 0) {
      $lines.RemoveAt($lines.Count - 1)
    }
  }

  $generalStart = -1
  for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match '^\s*\[General\]\s*$') {
      $generalStart = $i
      break
    }
  }

  if ($generalStart -lt 0) {
    if ($lines.Count -gt 0 -and -not [string]::IsNullOrWhiteSpace($lines[$lines.Count - 1])) {
      $lines.Add('')
    }
    $lines.Add('[General]')
    $lines.Add('EnableCustomServerVodTrack=true')
  } else {
    $generalEnd = $lines.Count
    for ($i = $generalStart + 1; $i -lt $lines.Count; $i++) {
      if ($lines[$i] -match '^\s*\[[^\]]+\]\s*$') {
        $generalEnd = $i
        break
      }
    }

    $settingIndex = -1
    for ($i = $generalStart + 1; $i -lt $generalEnd; $i++) {
      if ($lines[$i] -match '^\s*EnableCustomServerVodTrack\s*=') {
        $settingIndex = $i
        break
      }
    }

    if ($settingIndex -ge 0) {
      $lines[$settingIndex] = 'EnableCustomServerVodTrack=true'
    } else {
      $lines.Insert($generalStart + 1, 'EnableCustomServerVodTrack=true')
    }
  }

  [System.IO.File]::WriteAllText($userIni, (($lines -join "`r`n") + "`r`n"), [System.Text.Encoding]::UTF8)
  Write-Host "[ok] Enabled Twitch VOD Track for OBS Custom RTMP: $userIni"
}

$root = $PSScriptRoot
$sourceDll = Join-Path $root 'plugin\bin\64bit\antisnipe-obs-helper.dll'
$targetDir = Join-Path $ObsPluginsDir 'antisnipe-obs-helper\bin\64bit'
$targetDataDir = Join-Path $ObsPluginsDir 'antisnipe-obs-helper\data'
$targetDll = Join-Path $targetDir 'antisnipe-obs-helper.dll'
$oldUserInstall = Join-Path $env:APPDATA 'obs-studio\plugins\antisnipe-obs-helper'

Write-Host 'AntiSnipe OBS Helper installer'
Write-Host ''

if (-not $SkipObsConfig) {
  try {
    $obsProcesses = Get-Process -Name 'obs64', 'obs' -ErrorAction SilentlyContinue
    if ($obsProcesses) {
      Write-Host '[warn] OBS appears to be open. Close OBS before starting it again so the setting sticks.'
    }

    Enable-ObsCustomServerVodTrack
  } catch {
    Write-Host "[warn] Could not update OBS Twitch VOD Track setting: $($_.Exception.Message)"
    Write-Host '       You can add EnableCustomServerVodTrack=true under [General] in OBS user.ini manually.'
  }

  Write-Host ''
}

if (-not $NoElevate -and -not (Test-IsAdmin)) {
  Write-Host 'Requesting Windows permission to install the OBS plugin...'
  $args = @(
    '-NoProfile',
    '-ExecutionPolicy', 'Bypass',
    '-File', "`"$PSCommandPath`"",
    '-ObsPluginsDir', "`"$ObsPluginsDir`"",
    '-NoElevate',
    '-SkipObsConfig'
  )
  Start-Process -FilePath 'powershell.exe' -ArgumentList $args -Verb RunAs
  exit 0
}

if (-not (Test-Path $sourceDll)) {
  Write-Host "[error] Could not find plugin DLL: $sourceDll"
  Write-Host 'Download a fresh copy of the AntiSnipe OBS Helper zip and try again.'
  exit 1
}

New-Item -ItemType Directory -Force -Path $targetDir | Out-Null
New-Item -ItemType Directory -Force -Path $targetDataDir | Out-Null
Copy-Item -LiteralPath $sourceDll -Destination $targetDll -Force

if (Test-Path $oldUserInstall) {
  Remove-Item -LiteralPath $oldUserInstall -Recurse -Force
  Write-Host "[ok] Removed old user-folder install: $oldUserInstall"
}

Write-Host "[ok] Installed to: $targetDll"
Write-Host ''
Write-Host 'Next steps:'
Write-Host '1. Open OBS.'
Write-Host '2. Open the AntiSnipe Helper dock if it is not already visible.'
Write-Host '3. Follow the setup wizard.'
Write-Host ''
if (-not $NoPause) {
  Write-Host 'Press any key to close this window.'
  $null = $Host.UI.RawUI.ReadKey('NoEcho,IncludeKeyDown')
}
