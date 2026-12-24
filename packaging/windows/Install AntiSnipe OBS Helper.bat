@echo off
setlocal

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install-windows.ps1"
if errorlevel 1 (
  echo.
  echo Install failed. You can report it at https://github.com/AntiSnipe/obs-helper/issues
  pause
  exit /b 1
)

exit /b 0
