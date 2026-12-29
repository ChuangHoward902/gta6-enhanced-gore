@echo off
rem  Enhanced Gore - updater. It belongs beside EnhancedGore.asi (the mods folder, or VISE's plugins folder).
rem  Close the game, then double-click this file.
rem
rem  What it does, and nothing else:
rem   - asks GitHub for the newest release of ChuangHoward902/gta6-enhanced-gore;
rem   - if it is newer than the EnhancedGore.asi (or EnhancedGore.dll) in this folder, asks you, downloads the
rem     release's zip and compares it with the SHA-256 that GitHub gives for it;
rem   - keeps the old file as EnhancedGore.asi.old and puts the new one in its place.
rem  Your settings (EnhancedGore.ini) and all other mods stay as they are. It needs no admin rights, sends nothing
rem  about you or your PC, and works only in this folder and in a temporary one, which it deletes at the end.
rem  It uses curl, tar and PowerShell, which are part of Windows 10 (1803) and newer.
rem
rem  Options:  /check  only look, change nothing     /y  don't ask     /nopause  don't wait for a key at the end
rem  Exit code: 0 updated or nothing to do, 1 something failed (nothing was changed), 2 you said no.
setlocal EnableExtensions DisableDelayedExpansion
set "API=https://api.github.com/repos/ChuangHoward902/gta6-enhanced-gore/releases/latest"
set "FROM=https://github.com/ChuangHoward902/gta6-enhanced-gore/releases/download/"
set "ONLY==https"
set "HERE=%~dp0"
set "SYS=%SystemRoot%\System32"
set "PS=%SYS%\WindowsPowerShell\v1.0\powershell.exe"
set "PSModulePath="
set "CHECK=" & set "YES=" & set "NOPAUSE=" & set "RC=1" & set "TMPD="
:args
if "%~1"=="" goto begin
if /i "%~1"=="/check" set "CHECK=1"
if /i "%~1"=="/y" set "YES=1"
if /i "%~1"=="/nopause" set "NOPAUSE=1"
shift
goto args

:begin
echo.
echo  Enhanced Gore updater
echo  =====================
echo.
for %%T in ("%SYS%\curl.exe" "%SYS%\tar.exe" "%PS%") do if not exist "%%~T" echo  Windows has no %%~nxT here. Please update by hand: see README.txt.& goto end
set "NAME=EnhancedGore.asi"
if not exist "%HERE%%NAME%" set "NAME=EnhancedGore.dll"
if not exist "%HERE%%NAME%" echo  There is no EnhancedGore.asi in this folder. Put this file beside it.& goto end
set "MINE=%HERE%%NAME%"

set "HAVE="
for /f "usebackq delims=" %%V in (`%PS% -NoProfile -Command "$v=(Get-Item -LiteralPath $env:MINE).VersionInfo; '{0}.{1}.{2}' -f $v.FileMajorPart,$v.FileMinorPart,$v.FileBuildPart"`) do set "HAVE=%%V"
if not defined HAVE echo  Can't read the version of %NAME%.& goto end
echo  Installed:  %HAVE%

rem  A folder nobody else has: two of these started in the same second get the same random numbers, and mkdir then fails for one.
set /a TRIES=0
:folder
set /a TRIES+=1
if %TRIES% gtr 20 echo  Can't make a temporary folder.& set "TMPD="& goto end
set "TMPD=%TEMP%\EnhancedGore-update-%RANDOM%%RANDOM%"
mkdir "%TMPD%" 2>nul
if errorlevel 1 goto folder
"%SYS%\curl.exe" -fsSL --proto %ONLY% --max-time 30 -o "%TMPD%\release.json" "%API%"
if errorlevel 1 echo  GitHub doesn't answer. Try again later.& goto end

rem  The answer is only used where it looks exactly as expected: a version, our own download address, a SHA-256.
set "NEW=" & set "URL=" & set "SHA=" & set "NEWER="
for /f "usebackq tokens=1-4" %%A in (`%PS% -NoProfile -Command "try{$r=Get-Content -LiteralPath ($env:TMPD+'\release.json') -Raw -Encoding UTF8 | ConvertFrom-Json -ErrorAction Stop}catch{exit}; if($r.tag_name -cnotmatch '^v(\d{1,4}\.\d{1,4}\.\d{1,4})$'){exit}; $n=$Matches[1]; $a=@($r.assets | Where-Object {$_.name -ceq ('EnhancedGore-'+$n+'.zip')}); if($a.Count -ne 1){exit}; $u=$env:FROM+'v'+$n+'/EnhancedGore-'+$n+'.zip'; if($a[0].browser_download_url -cne $u -or $a[0].digest -cnotmatch '^sha256:([0-9a-f]{64})$'){exit}; $s=$Matches[1]; $n,$u,$s,[int]([version]$n -gt [version]$env:HAVE) -join ' '"`) do set "NEW=%%A" & set "URL=%%B" & set "SHA=%%C" & set "NEWER=%%D"
if not defined NEWER echo  Can't make sense of GitHub's answer. Please update by hand: see README.txt.& goto end
echo  Newest:     %NEW%
echo.
if "%NEWER%"=="0" echo  Nothing to do: you have the newest version.& set "RC=0"& goto end
if defined CHECK echo  There is a new version. Run this file without /check to install it.& set "RC=0"& goto end

%PS% -NoProfile -Command "try{[IO.File]::Open($env:MINE,'Open','ReadWrite','None').Close()}catch{exit 1}"
if errorlevel 1 echo  %NAME% is in use or can't be written. Close the game and try again.& goto end
if defined YES goto download
set "ANSWER="
set /p "ANSWER= Install %NEW% now? [Y/N] "
if /i not "%ANSWER%"=="y" if /i not "%ANSWER%"=="yes" echo  Nothing was changed.& set "RC=2"& goto end

:download
echo  Downloading...
"%SYS%\curl.exe" -fL --progress-bar --proto %ONLY% --max-time 900 -o "%TMPD%\new.zip" "%URL%"
if errorlevel 1 echo  The download failed. Nothing was changed.& goto end
%PS% -NoProfile -Command "$h=[Security.Cryptography.SHA256]::Create(); $f=[IO.File]::OpenRead($env:TMPD+'\new.zip'); $x=[BitConverter]::ToString($h.ComputeHash($f)).Replace('-','').ToLower(); $f.Close(); if($x -cne $env:SHA){exit 1}"
if errorlevel 1 echo  The download isn't the file GitHub describes. Nothing was changed.& goto end
mkdir "%TMPD%\new"
"%SYS%\tar.exe" -xf "%TMPD%\new.zip" -C "%TMPD%\new" mods/EnhancedGore.asi
if errorlevel 1 echo  The zip can't be opened. Nothing was changed.& goto end
if not exist "%TMPD%\new\mods\EnhancedGore.asi" echo  The new file is missing: an antivirus may have taken it. Nothing was changed.& goto end

copy /y /b "%MINE%" "%MINE%.old" >nul
if errorlevel 1 echo  The old file can't be kept. Nothing was changed.& goto end
copy /y /b "%TMPD%\new\mods\EnhancedGore.asi" "%MINE%" >nul
if errorlevel 1 goto putback
fc /b "%TMPD%\new\mods\EnhancedGore.asi" "%MINE%" >nul
if errorlevel 1 goto putback
echo.
echo  Done: Enhanced Gore %HAVE% -^> %NEW%. The old one is %NAME%.old.
set "RC=0"
goto end

:putback
copy /y /b "%MINE%.old" "%MINE%" >nul
if errorlevel 1 echo  The new file can't be written, nor the old one put back: rename %NAME%.old to %NAME%.& goto end
echo  The new file can't be written. The old one is back.

:end
if defined TMPD rd /s /q "%TMPD%" 2>nul
echo.
if not defined NOPAUSE pause
exit /b %RC%
