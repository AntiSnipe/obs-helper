# Runs the packaged installer, starts OBS, and checks the OBS log to confirm that
# the plugin loads. It changes the real OBS settings, so it only runs in CI.
param(
  [Parameter(Mandatory)][string]$PluginZip,
  [Parameter(Mandatory)][string]$ObsVersion,
  [Parameter(Mandatory)][string]$ObsSha256,
  [int]$TimeoutSeconds = 60
)

$ErrorActionPreference = 'Stop'
if (-not $env:CI) { throw 'This test changes OBS settings, so it only runs in CI.' }
$work = Join-Path ([IO.Path]::GetTempPath()) "obs-smoke-$ObsVersion-$PID"
New-Item -ItemType Directory -Force $work | Out-Null
$zip = Join-Path $work 'obs.zip'
$obs = Join-Path $work 'obs'

curl.exe -sSfL -o $zip "https://github.com/obsproject/obs-studio/releases/download/$ObsVersion/OBS-Studio-$ObsVersion-Windows-x64.zip"
if ($LASTEXITCODE -ne 0) { throw 'OBS download failed' }
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne $ObsSha256) { throw 'OBS download does not match the expected SHA-256' }
Expand-Archive $zip $obs
Expand-Archive $PluginZip (Join-Path $work 'plugin')

& (Join-Path $work 'plugin\install-windows.ps1') -NoElevate -NoPause

$config = Join-Path $env:APPDATA 'obs-studio'
$userIni = Join-Path $config 'user.ini'
if ((Get-Content $userIni -Raw) -notmatch '(?m)^EnableCustomServerVodTrack=true\r?$') { throw 'The installer did not update user.ini' }
(Get-Content $userIni) -replace '^\[General\]$', "[General]`r`nFirstRun=true" | Set-Content $userIni

$exe = Get-ChildItem $obs -Recurse -Filter obs64.exe | Select-Object -First 1
if (-not $exe) { throw 'obs64.exe was not found in the OBS download' }
$process = Start-Process $exe.FullName -WorkingDirectory $exe.DirectoryName -PassThru -ArgumentList '--multi', '--disable-updater', '--disable-shutdown-check', '--disable-missing-files-check'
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
