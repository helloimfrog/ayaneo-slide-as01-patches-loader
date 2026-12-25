@echo off
rem Collects sleep, driver, ACPI and crash information on an AYANEO Slide (AS01).
rem Changes no setting. Runs a temporary interrupt trace while the machine sleeps. Right-click, then "Run as administrator".
setlocal
set "KEY=HKLM\HARDWARE\DESCRIPTION\System\BIOS"
set "OUT="

fltmc >nul 2>&1
if errorlevel 1 set "WHY=right-click this file and choose Run as administrator" & goto fail
reg query "%KEY%" /v BaseBoardProduct | findstr /r /c:"REG_SZ  *AS01 *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail

set /a N=0
:next
set /a N+=1
if exist "%USERPROFILE%\as01-info-%N%" goto next
set "OUT=%USERPROFILE%\as01-info-%N%"
mkdir "%OUT%"
if errorlevel 1 set "WHY=cannot create the output folder" & goto fail
cd /d "%OUT%"
if errorlevel 1 set "WHY=cannot open the output folder" & goto fail

rem Kernel trace flags: 0x1 processes, 0x2 threads, 0x4 driver addresses, 0x20 DPC,
rem 0x40 interrupts, 0x100 disk I/O. This names the driver or program that keeps the machine busy. The session is stopped below and does not survive a reboot.
set "LOG=NT Kernel Logger"
logman start "%LOG%" -p "Windows Kernel Trace" 0x167 -o "%OUT%\interrupts.etl" -bs 1024 -nb 16 64 -max 300 -mode Circular -ets > trace.txt 2>&1
logman query "%LOG%" -ets >> trace.txt 2>&1
dir /b >> trace.txt
rem logman may add a number to the file name, so match any interrupts*.etl.
set "TRACER=logman"
if exist "interrupts*.etl" goto sleep
logman stop "%LOG%" -ets >> trace.txt 2>&1
rem Fallback. Its CPU sampling adds interrupts of its own.
set "TRACER=wpr"
wpr -start CPU -filemode >> trace.txt 2>&1
if errorlevel 1 set "TRACER=none"

:sleep
echo.
echo Trace: %TRACER%
echo 1. Unplug the charger.
echo 2. Start menu, Power, Sleep. Leave the machine alone for 20 minutes.
echo    Windows records no blocker details for sleeps shorter than 10 minutes.
echo 3. Wake it with one short press of the power button, come back to this window and press any key.
echo.
pause >nul
if "%TRACER%"=="logman" logman stop "%LOG%" -ets >> trace.txt 2>&1
if "%TRACER%"=="wpr" wpr -stop "%OUT%\interrupts.etl" >> trace.txt 2>&1
dir >> trace.txt

echo Collecting for about 2 minutes. Do not touch the machine ...
rem 60 second idle check: USB devices that do not suspend, timer requests.
powercfg /energy /duration 60 /output "%OUT%\energy.html" > energy.txt 2>&1

> system.txt echo %DATE% %TIME%
ver >> system.txt
reg query "%KEY%" >> system.txt
reg query "HKLM\SYSTEM\CurrentControlSet\Control\CrashControl" >> system.txt

powercfg /a > power.txt 2>&1
powercfg /lastwake >> power.txt 2>&1
powercfg /devicequery wake_armed >> power.txt 2>&1
powercfg /requests >> power.txt 2>&1
powercfg /sleepstudy /output "%OUT%\sleepstudy.html" >nul 2>&1

rem Events 506/507: standby enter/exit, with software and hardware low-power time.
wevtutil qe System /q:"*[System[Provider[@Name='Microsoft-Windows-Kernel-Power'] and (EventID=506 or EventID=507)]]" /c:20 /rd:true /f:xml > standby-events.xml 2>&1
powercfg /qh > power-settings.txt 2>&1
tasklist /v /fo csv > processes.csv 2>&1
pnputil /enum-devices /connected > devices.txt 2>&1
rem Idle timers of the audio drivers (PowerSettings) decide whether the audio controller may rest.
for /f "delims=" %%K in ('reg query "HKLM\SYSTEM\CurrentControlSet\Control\Class\{4d36e96c-e325-11ce-bfc1-08002be10318}" ^| findstr /r /c:"\\[0-9][0-9][0-9][0-9]$"') do reg query "%%K" /s >> audio-settings.txt 2>nul

driverquery /v /fo csv > drivers.csv 2>&1
pnputil /enum-drivers > driver-packages.txt 2>&1

rem Live ACPI tables. Only DSDT, FADT and SSDTs.
for /f "delims=" %%K in ('reg query HKLM\HARDWARE\ACPI ^| findstr /r /c:"\\DSDT$" /c:"\\FADT$" /c:"\\SSD[0-9A-Z]*$"') do reg export "%%K" "acpi-%%~nxK.reg" /y >nul

rem The GPIO driver that is really loaded lives in the driver store.
for /d %%D in ("%SystemRoot%\System32\DriverStore\FileRepository\amdgpio2.inf_amd64_*") do (
    mkdir "%%~nxD" 2>nul
    copy /b "%%D\amdgpio2.sys" "%%~nxD\" >nul 2>&1
)

if exist "%SystemRoot%\Minidump\*.dmp" mkdir minidump
if exist "%SystemRoot%\Minidump\*.dmp" copy /b "%SystemRoot%\Minidump\*.dmp" minidump\ >nul

echo.
if exist "interrupts*.etl" (echo RESULT: OK) else echo RESULT: OK, but without the interrupt trace
echo Files: %OUT%
echo Minidumps hold parts of memory. Do not post this folder in public.
pause
exit /b 0

:fail
echo.
echo RESULT: FAILED - %WHY%
pause
exit /b 1
