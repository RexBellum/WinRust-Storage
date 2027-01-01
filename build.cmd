@echo off
rem SPDX-License-Identifier: MIT OR Apache-2.0
rem Compile the icon and version resources, then link the standalone x64 GUI.
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER call "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
rc /nologo storage.rc
if errorlevel 1 exit /b 1
cl /nologo /WX /utf-8 /std:c++20 /EHsc /O2 /W4 /permissive- /sdl /GS /guard:cf /MT storage.cpp storage.res /Fe:winrust-storage.exe /link /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /guard:cf /CETCOMPAT /subsystem:windows user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib uuid.lib dwmapi.lib
exit /b %errorlevel%

