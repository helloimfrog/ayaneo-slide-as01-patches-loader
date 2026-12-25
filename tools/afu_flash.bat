@echo off
rem DANGER: writes the BIOS of an AYANEO Slide (AS01). A bad write can brick it for good.
rem Takes no argument: right-click this file, then "Run as administrator". Needs, next to it:
rem   AFUWINx64.exe, amigendrv64.sys
rem   bios-mod.rom        image built from a fresh dump of THIS machine
rem   bios-original.rom   that dump, untouched
rem Both images are recognised by SHA-256, so renaming a file cannot get past the check.
rem NONE means locked. Fill in both only after checking the fresh dump, see AGENTS.md 4.3.
setlocal
set "WANT=NONE"
set "ORIG=NONE"
set "KEY=HKLM\HARDWARE\DESCRIPTION\System\BIOS"

if "%WANT%"=="NONE" set "WHY=locked, no image has been approved for this machine yet" & goto fail
if "%ORIG%"=="NONE" set "WHY=locked, no original dump has been approved yet" & goto fail
cd /d "%~dp0"
if errorlevel 1 set "WHY=cannot open the folder of this file" & goto fail
fltmc >nul 2>&1
if errorlevel 1 set "WHY=right-click this file and choose Run as administrator" & goto fail
reg query "%KEY%" /v BaseBoardManufacturer | findstr /r /c:"REG_SZ  *AYANEO *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail
reg query "%KEY%" /v BaseBoardProduct | findstr /r /c:"REG_SZ  *AS01 *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail

call :hash AFUWINx64.exe 9476498ae0bf344c3a573f3f995a621033be45fe8daff9bbcd25e4cceae72e6d
if errorlevel 1 set "WHY=AFUWINx64.exe is missing or wrong" & goto fail
call :hash amigendrv64.sys ffc72f0bde21ba20aa97bee99d9e96870e5aa40cce9884e44c612757f939494f
if errorlevel 1 set "WHY=amigendrv64.sys is missing or wrong" & goto fail
call :hash bios-mod.rom %WANT%
if errorlevel 1 set "WHY=bios-mod.rom is missing or is not the approved image" & goto fail
call :hash bios-original.rom %ORIG%
if errorlevel 1 set "WHY=bios-original.rom is missing or is not the approved dump" & goto fail
powershell -NoProfile -Command "Add-Type -A System.Windows.Forms; $p=[Windows.Forms.SystemInformation]::PowerStatus; if ($p.PowerLineStatus -ne 'Online' -or $p.BatteryLifePercent -lt 0.5) {exit 1}"
if errorlevel 1 set "WHY=plug in the charger and charge the battery to 50 percent" & goto fail

echo STEP 1 of 3: check the file. Nothing is written.
AFUWINx64.exe bios-mod.rom /D
if errorlevel 1 set "WHY=AFU rejected the file" & goto fail
echo.
echo STEP 2 of 3: WRITE THE BIOS. If this goes wrong the machine may never start again.
echo Have the BitLocker recovery key saved somewhere else first.
set "OK="
set /p OK="Type FLASH to write, anything else to stop: "
if not "%OK%"=="FLASH" set "WHY=stopped by you" & goto fail
echo Writing. Do not touch the power button, the charger or the USB drive.
AFUWINx64.exe bios-mod.rom /p
set "RC=%errorlevel%"

echo.
echo STEP 3 of 3: read the BIOS back. Nothing is written. Do NOT restart yet.
set /a N=0
:next
set /a N+=1
set "NEW=after-%N%.rom"
if exist "%NEW%" goto next
AFUWINx64.exe %NEW% /O
set "SIZE=0"
for %%F in ("%NEW%") do set "SIZE=%%~zF"
if not "%SIZE%"=="33554432" goto unknown
call :same bios-mod.rom
if not errorlevel 1 goto written
call :same bios-original.rom
if not errorlevel 1 goto unchanged

:unknown
echo.
echo RESULT: UNKNOWN. AFU exit code %RC%.
echo Do NOT restart or shut down. Keep the charger in and send a photo of this screen.
pause
exit /b 2

:written
echo.
echo RESULT: WRITTEN. AFU exit code %RC%. The chip holds the new BIOS.
echo Take a photo, then restart. The first start can take longer than usual.
pause
exit /b 0

:unchanged
echo.
echo RESULT: NOT WRITTEN. AFU exit code %RC%. The chip still holds the old BIOS.
echo Either the write was refused, or it is waiting for a restart.
echo Take a photo of this screen BEFORE you restart.
pause
exit /b 1

:fail
echo.
echo RESULT: NOTHING WRITTEN - %WHY%
pause
exit /b 1

:hash
if not exist "%~1" exit /b 1
certutil -hashfile "%~1" SHA256 | findstr /i /c:"%~2" >nul
exit /b %errorlevel%

rem 0 when the chip matches the file outside the areas the machine rewrites by itself:
rem fTPM and PSP data C1000-120FFF, APCB 525xxx, APOB 537000-576FFF, NVRAM 19C0000-19FFFFF.
:same
fc /b "%~1" "%NEW%" > "%TEMP%\as01-fc.txt"
if errorlevel 2 exit /b 2
if not errorlevel 1 exit /b 0
findstr /r /c:"^[0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F]: " "%TEMP%\as01-fc.txt" > "%TEMP%\as01-diff.txt"
if errorlevel 1 exit /b 2
findstr /v /r /c:"^000C[123456789ABCDEF]" /c:"^000[DEF]" /c:"^001[01]" /c:"^00120" /c:"^00525" /c:"^0053[789ABCDEF]" /c:"^005[456]" /c:"^0057[0123456]" /c:"^019[CDEF]" "%TEMP%\as01-diff.txt" >nul
if errorlevel 1 exit /b 0
exit /b 1
