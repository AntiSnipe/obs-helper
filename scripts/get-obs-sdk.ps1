# Downloads the OBS source and builds only the two libraries the plugin links
# against. Everything goes into .sdk, which Git ignores.
param(
  [string]$ObsVersion = '31.1.1',
  [string]$ObsCommit = 'a32b3f9f6d5e1cf6fa0f8105a2ed46ec0b4d991c'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$obs = Join-Path $root '.sdk\obs-studio'

if (-not (Test-Path (Join-Path $obs 'CMakeLists.txt'))) {
  git clone --quiet --depth 1 --branch $ObsVersion https://github.com/obsproject/obs-studio.git $obs
  if ($LASTEXITCODE -ne 0) { exit 1 }
}

$commit = git -C $obs rev-parse HEAD
if ($commit -ne $ObsCommit) {
  Write-Host "[error] Expected OBS commit $ObsCommit but found $commit"
  exit 1
}

# OBS's configure step reads this submodule even with its plugins turned off.
git -C $obs submodule update --quiet --init --recursive --depth 1 deps/libdshowcapture/src
if ($LASTEXITCODE -ne 0) { exit 1 }

Push-Location $obs
try {
  cmake --preset windows-x64 -DENABLE_PLUGINS=OFF -DENABLE_FRONTEND=OFF -DENABLE_SCRIPTING=OFF "-DOBS_VERSION_OVERRIDE=$ObsVersion"
  if ($LASTEXITCODE -ne 0) { exit 1 }
  cmake --build build_x64 --target obs-frontend-api --config RelWithDebInfo --parallel
  if ($LASTEXITCODE -ne 0) { exit 1 }
} finally {
  Pop-Location
}

Write-Host "OBS $ObsVersion SDK ready. Run scripts/build-windows.ps1 next."
