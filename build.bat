@echo off
setlocal
set "ROOT=D:\SecureNote-Build"
set "SOURCE=%~dp0project_02_source"
if exist "%~dp0CMakeLists.txt" set "SOURCE=%~dp0."
set "SECURENOTE_VCPKG=%ROOT%\vcpkg"
set "VCPKG_DOWNLOADS=%ROOT%\downloads"
set "VCPKG_DEFAULT_BINARY_CACHE=%ROOT%\cache\vcpkg"
set "TEMP=%ROOT%\temp"
set "TMP=%TEMP%"
for %%D in (build dependencies cache downloads temp logs debug output test-data) do if not exist "%ROOT%\%%D" mkdir "%ROOT%\%%D"
if not exist "%VCPKG_DEFAULT_BINARY_CACHE%" mkdir "%VCPKG_DEFAULT_BINARY_CACHE%"
if not exist "%SECURENOTE_VCPKG%\vcpkg.exe" (
    echo Bootstrap vcpkg tag 2026.05.25 in "%SECURENOTE_VCPKG%" first.
    exit /b 1
)
if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo MSVC x64 environment unavailable.
    exit /b 1
)
set "PATH=%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSINSTALLDIR%Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set "VCPKG_ROOT=%SECURENOTE_VCPKG%"
pushd "%ROOT%" || exit /b 1
powershell.exe -NoProfile -File "%SOURCE%\scripts\Prepare-QtPort.ps1" -VcpkgRoot "%SECURENOTE_VCPKG%" -OverlayRoot "%ROOT%\dependencies\ports" > "%ROOT%\logs\prepare-qt-port.log" 2>&1
if errorlevel 1 goto failed
"%SECURENOTE_VCPKG%\vcpkg.exe" install --triplet x64-windows-static --host-triplet x64-windows-static "--overlay-ports=%ROOT%\dependencies\ports" "--x-manifest-root=%SOURCE%" "--x-install-root=%SECURENOTE_VCPKG%\installed" "--x-buildtrees-root=%ROOT%\build\vcpkg" "--x-packages-root=%ROOT%\dependencies\packages" > "%ROOT%\logs\dependencies.log" 2>&1
if errorlevel 1 goto failed
cmake --preset windows-release -S "%SOURCE%" > "%ROOT%\logs\configure.log" 2>&1
if errorlevel 1 goto failed
cmake --build "%ROOT%\build\release" > "%ROOT%\logs\build.log" 2>&1
if errorlevel 1 goto failed
if not exist "%ROOT%\build\release\SecureNote.exe" goto failed
copy /y "%ROOT%\build\release\SecureNote.exe" "%~dp0SecureNote.exe" > nul
if errorlevel 1 goto failed
copy /y "%ROOT%\build\release\SecureNote-Dashboard.exe" "%~dp0SecureNote-Dashboard.exe" > nul
if errorlevel 1 goto failed
popd
echo Built "%~dp0SecureNote.exe" and "%~dp0SecureNote-Dashboard.exe"
exit /b 0

:failed
popd
echo Release build incomplete. See "%ROOT%\logs".
exit /b 1
