@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "editor_python=build\rebirth-editor-python\Scripts\python.exe"
if not exist "%editor_python%" (
    where python.exe >nul 2>nul
    if errorlevel 1 (
        py -3 -m venv build\rebirth-editor-python
    ) else (
        python -m venv build\rebirth-editor-python
    )
    if errorlevel 1 goto failed
)
"%editor_python%" -c "from PySide6 import QtWidgets" >nul 2>nul
if errorlevel 1 (
    "%editor_python%" -m pip install -r tools\editor-requirements.txt
    if errorlevel 1 goto failed
)
start "" "%~dp0build\rebirth-editor-python\Scripts\pythonw.exe" "%~dp0tools\classic_creator_studio.py" %*
popd
exit /b 0

:failed
echo The Classic Creator Studio needs Python 3 and its desktop components. Check the setup message above.
pause
popd
exit /b 1
