@echo off
rem SPDX-License-Identifier: MIT OR Apache-2.0
rem Build the console scanner with PSAPI for peak working set measurements.
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER call "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
cl /nologo /utf-8 /std:c++20 /EHsc /O2 /W4 /WX /MT profile.cpp /Fe:profile.exe /link user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib uuid.lib dwmapi.lib psapi.lib
exit /b %errorlevel%
