@echo off
setlocal
for /f "tokens=2 delims=:" %%C in ('chcp') do set "oldcp=%%C"
chcp 65001 >nul
cd /d "%~dp0" || exit /b 1
if not exist build mkdir build
echo Building MusicBar x64. Please wait...
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File ".\build.ps1" > "build\build.log" 2>&1
set "rc=%errorlevel%"
type "build\build.log"
echo.
if "%rc%"=="0" (
  echo OK: dist\MusicBar.exe
) else (
  echo FAILED. See build\build.log
)
if defined oldcp chcp %oldcp% >nul
pause
exit /b %rc%
