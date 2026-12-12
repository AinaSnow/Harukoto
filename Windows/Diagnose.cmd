@echo off
setlocal DisableDelayedExpansion
set "HARUKOTO_PS7=%~dp0PowerShell\pwsh.exe"
if not exist "%HARUKOTO_PS7%" set "HARUKOTO_PS7=%ProgramFiles%\PowerShell\7\pwsh.exe"
if not exist "%HARUKOTO_PS7%" set "HARUKOTO_PS7=%LOCALAPPDATA%\Microsoft\PowerShell\7\pwsh.exe"
if not exist "%HARUKOTO_PS7%" for %%H in (pwsh.exe) do set "HARUKOTO_PS7=%%~$PATH:H"
if not defined HARUKOTO_PS7 (
  echo PowerShell 7 is required. Install it or add pwsh.exe to PATH.
  pause
  exit /b 1
)
"%HARUKOTO_PS7%" -NoProfile -File "%~dp0diagnose-ime.ps1"
pause
