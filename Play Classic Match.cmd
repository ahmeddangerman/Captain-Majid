@echo off
setlocal
set "game=%~dp0build\task013-msvc-final\captain-match-window.exe"
set "content=%~dp0..\Captain-Majid-analysis"
set "pack=%content%\field-ai-pipe-20261204.cmjpack"
set "distance=%content%\pass-distance-20261109.cmjpdist"
set "velocity=%content%\shot-velocity-20261111.cmjball"

for %%F in ("%game%" "%pack%" "%distance%" "%velocity%") do (
    if not exist "%%~fF" (
        echo Missing file: "%%~fF"
        echo See the Windows Classic launch instructions in docs\PLAYABLE_DEMO.md.
        pause
        exit /b 1
    )
)
set "sessions=%content%\classic-playtests"
if not exist "%sessions%\" mkdir "%sessions%"
if not exist "%sessions%\" (
    echo Could not open the playtest folder: "%sessions%"
    pause
    exit /b 1
)
set "saves=%content%\classic-saves"
if not exist "%saves%\" mkdir "%saves%"
if not exist "%saves%\" (
    echo Could not open the save folder: "%saves%"
    pause
    exit /b 1
)
for /f %%T in ('powershell.exe -NoProfile -Command "Get-Date -Format yyyyMMdd-HHmmss-fff"') do set "stamp=%%T"
set "recording=%sessions%\match-%stamp%-%RANDOM%"
start "" "%game%" "%pack%" --first-match --distance "%distance%" --velocity "%velocity%" --aspect 4:3 --save-dir "%saves%" --record "%recording%"
exit /b %errorlevel%

