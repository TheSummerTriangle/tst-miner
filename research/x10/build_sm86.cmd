@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
rem Run with the MSVC and CUDA x64 toolchain loaded.
rem First argument is a pinned extended TARI source tree with x10-guards.patch applied.
setlocal
if "%~1"=="" exit /b 2
set "TARI=%~f1"
set "TST=%~dp0..\.."
set "CRYPTO=%TARI%\third_party\cuckoo\src\crypto"
set "CUCKAROO=%TARI%\third_party\cuckoo\src\cuckaroo"
set "OUT=%TARI%\bin"
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /c /O2 /MD /EHsc /std:c++20 /I"%TST%\include" /I"%TST%\third_party\swap-c29" ^
    "%TST%\src\consensus\cuckaroo29s.cpp" /Fo"%OUT%\consensus.obj"
if errorlevel 1 exit /b 1
cl /nologo /c /O2 /MD /EHsc /std:c++20 /I"%TST%\include" ^
    "%TST%\src\consensus\text.cpp" /Fo"%OUT%\text.obj"
if errorlevel 1 exit /b 1
cl /nologo /c /O2 /MD "%TST%\third_party\swap-c29\blake2b-ref.c" /Fo"%OUT%\swap-blake2.obj"
if errorlevel 1 exit /b 1
cl /nologo /c /O2 /MD "%CRYPTO%\blake2b-ref.c" /Fo"%OUT%\tromp-blake2.obj"
if errorlevel 1 exit /b 1
nvcc -O3 -std=c++20 -arch=sm_86 --default-stream per-thread -DXBITS=7 -DIDXSHIFT=9 ^
    -DPROOFSIZE=32 -DGRAPH_UNION_SKIP=1 -DRECOVERY_SMALL_OUTPUT=1 -DSEEDA_REHASH=1 ^
    -maxrregcount=96 -Xptxas -flcm=cg -Xcompiler "/MD /wd4244 /wd4267 /wd4334 /wd4018" ^
    -I"%TARI%" -I"%TARI%\compat" -I"%CUCKAROO%" -I"%CRYPTO%" -I"%TST%\include" ^
    "%~dp0swap_sm86.cu" "%OUT%\consensus.obj" "%OUT%\text.obj" ^
    "%OUT%\swap-blake2.obj" "%OUT%\tromp-blake2.obj" -o "%OUT%\tst_x10_swap.exe"
exit /b %errorlevel%
