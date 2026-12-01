@echo off
setlocal
if not exist "%~dp0SecureNote.exe" (
    echo SecureNote.exe is unavailable. Run build.bat to build the Release executable.
    exit /b 1
)
start "" "%~dp0SecureNote.exe" %*
