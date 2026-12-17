@echo off
setlocal
python "%~dp0Register-DataTableItems.py" restraint %*
set "RESULT=%ERRORLEVEL%"
if "%~1"=="" pause
exit /b %RESULT%
