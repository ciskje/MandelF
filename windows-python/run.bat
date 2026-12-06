@echo off
rem Launcher (dev): runs the shared viewer from ..\generic-python\source\.
rem Double-click or: run.bat [args]. Uses the `py` launcher (falls back to `python`).
setlocal
where py >nul 2>nul
if %errorlevel%==0 (
  py "%~dp0..\generic-python\source\mandel.py" %*
) else (
  python "%~dp0..\generic-python\source\mandel.py" %*
)
