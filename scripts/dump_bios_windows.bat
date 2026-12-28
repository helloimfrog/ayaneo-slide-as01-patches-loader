@echo off
rem Reads the BIOS of an AYANEO Slide (AS01) twice with the vendor AFU tool.
rem Only the save command /O is used. This file never flashes anything.
rem It does not dump the EC. Right-click, then "Run as administrator".
setlocal
set "KEY=HKLM\HARDWARE\DESCRIPTION\System\BIOS"
set "OUT="

fltmc >nul 2>&1
if errorlevel 1 set "WHY=right-click this file and choose Run as administrator" & goto fail

reg query "%KEY%" /v BaseBoardManufacturer | findstr /r /c:"REG_SZ  *AYANEO *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail
reg query "%KEY%" /v BaseBoardProduct | findstr /r /c:"REG_SZ  *AS01 *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail

rem AFU sits next to this file, or in the repo layout. It is the same in all RAM packages.
set "SRC=%~dp0"
if not exist "%SRC%AFUWINx64.exe" set "SRC=%~dp0..\vendor\bios\32G\"
if not exist "%SRC%AFUWINx64.exe" set "WHY=AFUWINx64.exe not found" & goto fail
if not exist "%SRC%amigendrv64.sys" set "WHY=amigendrv64.sys not found" & goto fail

set /a N=0
:next
set /a N+=1
if exist "%USERPROFILE%\as01-dump-afu-%N%" goto next
set "OUT=%USERPROFILE%\as01-dump-afu-%N%"
mkdir "%OUT%"
if errorlevel 1 set "WHY=cannot create the output folder" & set "OUT=" & goto fail
echo Output: %OUT%

copy /b "%SRC%AFUWINx64.exe" "%OUT%\" >nul
copy /b "%SRC%amigendrv64.sys" "%OUT%\" >nul
cd /d "%OUT%"
if errorlevel 1 set "WHY=cannot open the output folder" & goto fail

rem Same values as tools/stock.sha256.
certutil -hashfile AFUWINx64.exe SHA256 | findstr /i /c:"9476498ae0bf344c3a573f3f995a621033be45fe8daff9bbcd25e4cceae72e6d" >nul
if errorlevel 1 set "WHY=wrong SHA-256: AFUWINx64.exe" & goto fail
certutil -hashfile amigendrv64.sys SHA256 | findstr /i /c:"ffc72f0bde21ba20aa97bee99d9e96870e5aa40cce9884e44c612757f939494f" >nul
if errorlevel 1 set "WHY=wrong SHA-256: amigendrv64.sys" & goto fail

> info.txt echo %DATE% %TIME%
reg query "%KEY%" >> info.txt

echo Reading 1 of 2 ...
AFUWINx64.exe afu1.rom /O
echo Reading 2 of 2 ...
AFUWINx64.exe afu2.rom /O

call :check afu1.rom
if errorlevel 1 goto fail
call :check afu2.rom
if errorlevel 1 goto fail

certutil -hashfile afu1.rom SHA256 > report.txt
certutil -hashfile afu2.rom SHA256 >> report.txt
type report.txt

echo Comparing both reads ...
fc /b afu1.rom afu2.rom > diff.txt
if errorlevel 2 set "WHY=could not compare the two reads" & goto fail
if not errorlevel 1 echo Both reads are IDENTICAL.>> report.txt & goto good

rem Running firmware may change NVRAM: C1000-120FFF and 19B0000-19FFFFF. Nothing else.
findstr /r /c:"^[0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F][0-9A-F]: " diff.txt > lines.txt
if errorlevel 1 set "WHY=could not understand diff.txt" & goto fail
findstr /v /r /c:"^000C[123456789ABCDEF]" /c:"^000[DEF]" /c:"^001[01]" /c:"^00120" /c:"^019[BCDEF]" lines.txt > outside.txt
if not errorlevel 1 set "WHY=the two reads differ outside NVRAM, see outside.txt" & goto fail
echo Reads differ only inside NVRAM, see diff.txt.>> report.txt

:good
echo.
echo RESULT: OK
echo Files: %OUT%
echo Keep copies in two places. Compare with an external programmer read
echo before relying on this dump for recovery.
pause
exit /b 0

:fail
echo.
echo RESULT: FAILED - %WHY%
if defined OUT > "%OUT%\FAILED.txt" echo NOT a recovery image: %WHY%
if defined OUT echo Files kept in %OUT%
pause
exit /b 1

rem $PL2 exists only in the lower 16 MiB and AmdSetupPHX only in the upper 16 MiB,
rem so a blank dump or one half read twice is missing at least one of them.
:check
if not exist "%~1" set "WHY=AFU did not create %~1. If Windows blocked the driver, use an external programmer" & exit /b 1
if not "%~z1"=="33554432" set "WHY=%~1 has %~z1 bytes, expected 33554432" & exit /b 1
findstr /m /l /c:"$PL2" "%~1" >nul
if errorlevel 1 set "WHY=%~1 is blank or incomplete, lower half" & exit /b 1
findstr /m /l /c:"AmdSetupPHX" "%~1" >nul
if errorlevel 1 set "WHY=%~1 is blank or incomplete, upper half" & exit /b 1
exit /b 0
