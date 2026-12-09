@echo off
setlocal
if not defined OMP_NUM_THREADS set OMP_NUM_THREADS=16
if not defined MKL_NUM_THREADS set MKL_NUM_THREADS=16
if not defined CMAKE_BUILD_PARALLEL_LEVEL set CMAKE_BUILD_PARALLEL_LEVEL=16
if not defined FORK_BUILD_AFFINITY set FORK_BUILD_AFFINITY=FFFF
start "" /b /wait /belownormal /affinity %FORK_BUILD_AFFINITY% pwsh.exe -NoProfile -File "%~dp0windows-cpu.ps1" %*
exit /b %errorlevel%
