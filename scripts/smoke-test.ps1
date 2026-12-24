# Starts a throwaway portable copy of OBS with the packaged plugin and checks
# the OBS log to confirm that it loads. It doesn't touch an installed OBS.
param(
  [Parameter(Mandatory)][string]$PluginZip,
  [Parameter(Mandatory)][string]$ObsVersion,
  [Parameter(Mandatory)][string]$ObsSha256,
  [int]$TimeoutSeconds = 60
)

$ErrorActionPreference = 'Stop'
$work = Join-Path ([IO.Path]::GetTempPath()) "obs-smoke-$ObsVersion-$PID"
New-Item -ItemType Directory -Force $work | Out-Null
$zip = Join-Path $work 'obs.zip'
$obs = Join-Path $work 'obs'

curl.exe -sSfL -o $zip "https://github.com/obsproject/obs-studio/releases/download/$ObsVersion/OBS-Studio-$ObsVersion-Windows-x64.zip"
if ($LASTEXITCODE -ne 0) { throw 'OBS download failed' }
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $ObsSha256) { throw 'OBS download does not match the expected SHA-256' }
Expand-Archive $zip $obs
Expand-Archive $PluginZip (Join-Path $work 'plugin')

Copy-Item (Join-Path $work 'plugin\plugin\bin\64bit\antisnipe-obs-helper.dll') (Join-Path $obs 'obs-plugins\64bit')
$config = Join-Path $obs 'config\obs-studio'
New-Item -ItemType Directory -Force $config | Out-Null
"[General]`r`nFirstRun=true`r`n" | Set-Content (Join-Path $config 'user.ini')

$bin = Join-Path $obs 'bin\64bit'
$process = Start-Process (Join-Path $bin 'obs64.exe') -WorkingDirectory $bin -PassThru -ArgumentList '--portable', '--multi', '--disable-updater', '--disable-shutdown-check', '--disable-missing-files-check'
$text = ''
try {
  $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
  while ((Get-Date) -lt $deadline) {
    Start-Sleep -Seconds 1
    $log = Get-ChildItem (Join-Path $config 'logs\*.txt') -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($log) {
      $stream = [IO.File]::Open($log.FullName, 'Open', 'Read', 'ReadWrite')
      $reader = New-Object IO.StreamReader $stream
      $text = $reader.ReadToEnd()
      $reader.Dispose()
    }
    if ($text -match 'Finished loading|Startup complete' -or $process.HasExited) { break }
  }
  # The dock and its first connection check run just after loading.
  if (-not $process.HasExited) { Start-Sleep -Seconds 8 }
  $crashed = $process.HasExited
} finally {
  if (-not $process.HasExited) { Stop-Process -Id $process.Id -Force }
}

$text -split "`n" | Select-String 'OBS \d+\.|antisnipe|Video Adapter|Failed|crash' | Select-Object -First 25 | ForEach-Object { Write-Host $_ }
if ($crashed) { Write-Host $text; throw "OBS $ObsVersion exited early" }
if ($text -notmatch '\[AntiSnipe Helper\] loaded') { Write-Host $text; throw "OBS $ObsVersion did not load the plugin" }
Write-Host "PASS: OBS $ObsVersion loaded the plugin and kept running."
