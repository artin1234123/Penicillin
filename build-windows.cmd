@echo off
rem Build Penicillin.exe and run its regression suite.
rem With LLVM_MINGW set, use the portable toolchain. Otherwise use Visual Studio.
cd /d "%~dp0"
if defined LLVM_MINGW goto portable
cmake -S . -B build-windows -A x64
if errorlevel 1 exit /b 1
cmake --build build-windows --config Release
if errorlevel 1 exit /b 1
ctest --test-dir build-windows -C Release --output-on-failure
exit /b %errorlevel%
:portable
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-local.ps1"
exit /b %errorlevel%
