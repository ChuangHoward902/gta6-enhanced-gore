@echo off
rem Builds EnhancedGore.asi with Visual Studio's C++ compiler (2022 or newer, or its Build Tools, with "Desktop development with C++").
rem Double-click it. The plugin comes to standalone\build\EnhancedGore.asi.
setlocal EnableExtensions
cd /d "%~dp0"
echo %CMDCMDLINE% | findstr /I /C:"/c " >nul && set "PAUSE_AT_END=1"
where cl >nul 2>&1
if not errorlevel 1 goto have_cl
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_cl
setlocal EnableDelayedExpansion
for /f "usebackq delims=" %%I in (`""!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath"`) do if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
endlocal & set "VCVARS=%VCVARS%"
if not defined VCVARS goto no_cl
call "%VCVARS%" >nul
where cl >nul 2>&1
if errorlevel 1 goto no_cl
:have_cl
if not exist build mkdir build
set "SDK=..\sdk\vicehook"
if not exist "%SDK%\ViceHook.def" set "SDK=sdk\vicehook"
set "SRC=..\src"
lib /nologo /machine:x64 /def:"%SDK%\ViceHook.def" /out:build\ViceHook.lib >nul
if errorlevel 1 goto failed
rem The intestines are part of it when they are here (guts\guts.bin and guts\guts.tex); without them a belly is filled with the game's own pieces.
set "GUTS="
if exist guts\guts.bin if exist guts\guts.tex set "GUTS=/dGORE_GUTS"
rc /nologo %GUTS% /I. /fo build\EnhancedGore.res EnhancedGore.rc
if errorlevel 1 goto failed
rem /Brepro, /experimental:deterministic and /pathmap: the same source always gives the same file, byte for byte, wherever it is.
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /experimental:deterministic /pathmap:"%ROOT%"=. /D_CRT_SECURE_NO_WARNINGS /I. /I"%SRC%" /I"%SDK%\inc" /Fobuild\ main.cpp menu.cpp panel.cpp support.cpp ^
  "%SRC%\wounds.cpp" "%SRC%\limbs.cpp" "%SRC%\gibs.cpp" "%SRC%\goreskin.cpp" "%SRC%\objsize.cpp" "%SRC%\places.cpp" "%SRC%\npchealth.cpp" ^
  "%SRC%\bodyshape.cpp" "%SRC%\metaped.cpp" "%SRC%\spawn.cpp" "%SRC%\jobs.cpp" "%SRC%\ttpf.cpp" ^
  build\EnhancedGore.res /link /Brepro build\ViceHook.lib delayimp.lib /DELAYLOAD:ViceHook.dll user32.lib /OUT:build\EnhancedGore.asi
if errorlevel 1 goto failed
echo.
echo Built standalone\build\EnhancedGore.asi
goto done
:no_cl
echo Visual Studio's C++ compiler was not found. Install Visual Studio Community (free) from https://visualstudio.microsoft.com
echo with "Desktop development with C++", then run this again.
:failed
echo.
echo Build stopped.
set "BUILD_FAILED=1"
:done
if defined PAUSE_AT_END pause
if defined BUILD_FAILED exit /b 1
exit /b 0
