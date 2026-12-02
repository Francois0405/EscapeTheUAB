@echo off
setlocal
where python.exe >nul 2>nul
if errorlevel 1 (
  echo Python 3 is required and must be available on PATH.
  exit /b 1
)
python.exe "%~dp0tools\quest.py" %*
exit /b %ERRORLEVEL%
