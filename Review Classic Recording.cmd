@echo off
setlocal
set "CAPTAIN_REVIEW_GAME=%~dp0build\task009-msvc-final4\captain-match-window.exe"
set "CAPTAIN_REVIEW_CONTENT=%~dp0..\Captain-Majid-analysis"
set "CAPTAIN_REVIEW_RESTART_PROVIDER=%CAPTAIN_REVIEW_CONTENT%\field-ai-n-20261201.cmjpack"
set "CAPTAIN_REVIEW_SELECTION=%~1"
powershell.exe -NoProfile -STA -File "%~dp0tools\review_classic_recording.ps1"
if errorlevel 1 (
    pause
    exit /b 1
)

