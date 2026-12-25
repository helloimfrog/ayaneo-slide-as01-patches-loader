@echo off
rem Runs AFU's file check /D on a modified AS01 BIOS. Writes nothing to the chip.
rem Right-click, "Run as administrator": checks bios-mod.rom next to this file.
rem From a command prompt: afu_verify.bat other.rom
setlocal
set "ROM=%~dp0bios-mod.rom"
if not "%~1"=="" set "ROM=%~f1"
cd /d "%~dp0"
fltmc >nul 2>&1
if errorlevel 1 set "WHY=right-click this file and choose Run as administrator" & goto fail
if not exist "%ROM%" set "WHY=file not found: %ROM%" & goto fail
if not exist AFUWINx64.exe set "WHY=AFUWINx64.exe not found" & goto fail
if not exist amigendrv64.sys set "WHY=amigendrv64.sys not found" & goto fail
AFUWINx64.exe "%ROM%" /D
echo.
echo Exit code: %errorlevel%. Nothing was written.
echo Pass means the file is well formed and made for this machine.
echo It does NOT prove that the BIOS will accept it when writing.
pause
exit /b 0

:fail
echo.
echo RESULT: FAILED - %WHY%
pause
exit /b 1
