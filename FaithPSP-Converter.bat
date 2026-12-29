@echo off
cd /d "%~dp0"
where py >nul 2>nul && (set "PY=py -3") || (set "PY=python")
%PY% -c "import numpy, PIL, tkinter" 2>nul
if errorlevel 1 (
  echo Python 3 with numpy and Pillow is required.
  echo Install Python from https://www.python.org/downloads/ then run: pip install numpy pillow
  pause
  exit /b 1
)
%PY% tools\gui.py
if errorlevel 1 pause
