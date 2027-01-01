@echo off
setlocal EnableExtensions DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1
where git.exe >nul 2>&1 || goto missing
if not exist ".git" goto missing
set "current="
for /f "delims=" %%B in ('git symbolic-ref --quiet --short HEAD') do set "current=%%B"
if not "%current%"=="main" goto branch
git diff --quiet HEAD --
if errorlevel 2 goto giterror
if errorlevel 1 goto dirty
echo Fetching origin/main...
rem Keep all post-update commands in one parsed block: pull may replace this file.
(
  git pull --ff-only origin main
  if errorlevel 1 (
    echo Git pull failed. See Git's message above. No build started.
    pause
    exit /b 1
  )
  call "%~dp0build.bat"
  if errorlevel 1 exit /b 1
  exit /b 0
)
:missing
echo Git and a cloned MusicBar repository are required. For ZIP use build.bat.
goto stop
:branch
echo Expected branch main. Check the current branch or detached HEAD below.
git status --short --branch
goto stop
:dirty
echo Tracked files changed. Review these changes before updating:
git status --short --branch --untracked-files=no
goto stop
:giterror
echo Git could not check local changes. See the error above.
:stop
pause
exit /b 1
