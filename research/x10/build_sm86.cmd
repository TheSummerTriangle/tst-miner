@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Run with the Windows x64 MSVC, CUDA and CMake tools on PATH.
rem Pass the pinned extended TARI source directory with both X10 patches applied.
setlocal
if "%~1"=="" exit /b 2
if "%~2"=="" exit /b 2
cmake -S "%~dp0." -B "%~f2" -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release -DX10_TARI_SOURCE="%~f1"
if errorlevel 1 exit /b 1
cmake --build "%~f2" --target tst_x10_swap
exit /b %errorlevel%
