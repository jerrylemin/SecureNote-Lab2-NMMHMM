@echo off
setlocal
set "ROOT=D:\SecureNote-Build"
set "TEMP=%ROOT%\temp"
set "TMP=%TEMP%"
if not exist "%ROOT%\build\release\CTestTestfile.cmake" (
    echo Test build is unavailable.
    exit /b 1
)
set "CTEST=ctest.exe"
for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do if exist "%%V\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe" set "CTEST=%%V\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe"
"%CTEST%" --test-dir "%ROOT%\build\release" --output-on-failure --no-tests=error --output-log "%ROOT%\logs\tests.log"
exit /b %ERRORLEVEL%
