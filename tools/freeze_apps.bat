@echo off
rem Windows freezes desktop programs in sleep with its "dam" driver (Desktop Activity Moderator).
rem On the AYANEO Slide (AS01) we looked at, that driver was disabled, so games kept running in sleep.
rem First run: turns the driver back on (its Windows default). Restart. Second run: measures one sleep.
rem Right-click, "Run as administrator". To undo: sc config dam start= disabled, then restart.
setlocal
set "KEY=HKLM\SYSTEM\CurrentControlSet\Services\dam"
fltmc >nul 2>&1
if errorlevel 1 set "WHY=right-click this file and choose Run as administrator" & goto fail
reg query "HKLM\HARDWARE\DESCRIPTION\System\BIOS" /v BaseBoardProduct | findstr /r /c:"REG_SZ  *AS01 *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail

reg query "%KEY%" /v Start | findstr /r /c:"0x1 *$" >nul
if not errorlevel 1 goto test
echo Old setting:
reg query "%KEY%" /v Start
sc config dam start= system
reg query "%KEY%" /v Start | findstr /r /c:"0x1 *$" >nul
if errorlevel 1 set "WHY=Windows did not keep the new setting" & goto fail
echo.
echo RESULT: TURNED ON. Restart the machine, then run this file again to test.
pause
exit /b 0

:test
sc query dam | findstr /c:"RUNNING" >nul
if errorlevel 1 set "WHY=the dam driver is on but not running. Restart once. If this comes back, send a photo" & goto fail
echo The dam driver is running.
echo 1. Unplug the charger.
echo 2. Start menu, Power, Sleep. Wait 2 minutes and listen to the fan.
echo 3. Press the power button once, come back here and press any key.
echo.
rem This loop is a desktop program too. A gap between two rounds is time it was frozen.
powershell -NoProfile -Command "$t=Get-Date; $l=$t; $f=0; while(-not [Console]::KeyAvailable){ Start-Sleep -Milliseconds 500; $n=Get-Date; $g=($n-$l).TotalSeconds; if($g -gt 3){$f+=$g}; $l=$n }; [void][Console]::ReadKey($true); Start-Sleep 3; $s=0; $e=0; Get-WinEvent -FilterHashtable @{LogName='System';ProviderName='Microsoft-Windows-Kernel-Power';Id=507;StartTime=$t} -ErrorAction SilentlyContinue | ForEach-Object { $d=@{}; ([xml]$_.ToXml()).Event.EventData.Data | ForEach-Object { $d[$_.Name]=$_.'#text' }; $u=[double]$d.DurationInUs/1e6; $s+=$u; $e+=$u*[double]$d.EnergyDrain/1000 }; if($s -eq 0){'RESULT: no sleep was recorded'}else{ $v='PROGRAMS KEEP RUNNING'; if($f -gt $s/2){$v='PROGRAMS FREEZE'}; 'RESULT: {0}. Slept {1:N0} s, frozen {2:N0} s, power {3:N1} W' -f $v,$s,$f,($e/$s) }"
pause
exit /b 0

:fail
echo.
echo RESULT: FAILED - %WHY%
pause
exit /b 1
