@echo off
rem Turns hibernation on for an AYANEO Slide (AS01) and hibernates once as a test.
rem Fast Startup stays off: it would restore an old kernel session, and the ACPI fixes that the
rem USB loader makes at boot would not be picked up after a shutdown.
rem Right-click, "Run as administrator". To undo, run in an administrator window: powercfg /h off
setlocal
fltmc >nul 2>&1
if errorlevel 1 set "WHY=right-click this file and choose Run as administrator" & goto fail
reg query "HKLM\HARDWARE\DESCRIPTION\System\BIOS" /v BaseBoardProduct | findstr /r /c:"REG_SZ  *AS01 *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail

powercfg /h on
if errorlevel 1 set "WHY=Windows did not turn hibernation on. Check free space on drive C" & goto fail
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Power" /v HiberbootEnabled /t REG_DWORD /d 0 /f >nul
if errorlevel 1 set "WHY=could not turn Fast Startup off" & goto fail

echo.
echo HIBERNATION IS ON.
echo Save your work and close all programs. Leave the USB stick in.
echo Press any key to hibernate now, or close this window to stop here.
pause >nul
shutdown /h
if errorlevel 1 set "WHY=Windows refused to hibernate" & goto fail
ping -n 6 127.0.0.1 >nul
echo.
echo RESULT: OK if this window is still open after you turned the machine back on.
pause
exit /b 0

:fail
echo.
echo RESULT: FAILED - %WHY%
pause
exit /b 1
