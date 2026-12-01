@echo off
setlocal
powershell.exe -NoProfile -File "%~dp0project_02_source\scripts\Package.ps1" -Workspace "%~dp0." -SubmissionName "%~1"
exit /b %ERRORLEVEL%
