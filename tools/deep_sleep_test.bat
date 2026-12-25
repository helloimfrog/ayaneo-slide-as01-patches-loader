@echo off
rem Answers one question on an AYANEO Slide (AS01): does the fan stop once the chip really sleeps?
rem Turns the Realtek audio controller off for one short sleep, prints the deep sleep time, turns it back on.
rem Right-click, "Run as administrator". Keep the gamepad disabled in Device Manager during the test.
rem If this window is closed early, run the file again.
setlocal
set "HDAC=PCI\VEN_1022&DEV_15E3&SUBSYS_F00002F3&REV_00"
set "WHY="

fltmc >nul 2>&1
if errorlevel 1 set "WHY=right-click this file and choose Run as administrator" & goto fail
reg query "HKLM\HARDWARE\DESCRIPTION\System\BIOS" /v BaseBoardProduct | findstr /r /c:"REG_SZ  *AS01 *$" >nul
if errorlevel 1 set "WHY=this machine is not an AYANEO AS01" & goto fail

pnputil /disable-device /deviceid "%HDAC%"
if errorlevel 1 set "WHY=could not turn off the audio controller" & goto restore
ping -n 31 127.0.0.1 >nul
for /f "delims=" %%T in ('powershell -NoProfile -Command "(Get-Date).ToString('o')"') do set "T0=%%T"
echo.
echo SOUND IS OFF.
echo 1. Unplug the charger.
echo 2. Start menu, Power, Sleep. Wait 3 minutes and listen to the fan.
echo 3. Press the power button once, come back here and press any key.
echo.
pause >nul
ping -n 4 127.0.0.1 >nul

:restore
pnputil /enable-device /deviceid "%HDAC%"
if errorlevel 1 echo NOTE: sound is still off. Run this file again, or enable High Definition Audio Controller in Device Manager.
if defined WHY goto fail
echo.
powershell -NoProfile -Command "$s=0;$c=0;$h=0;$n=0;$e=0; Get-WinEvent -FilterHashtable @{LogName='System';ProviderName='Microsoft-Windows-Kernel-Power';Id=507;StartTime=[datetime]$env:T0} -ErrorAction SilentlyContinue | ForEach-Object { $d=@{}; ([xml]$_.ToXml()).Event.EventData.Data | ForEach-Object { $d[$_.Name]=$_.'#text' }; $u=[double]$d.DurationInUs; $s+=$u; $c+=[double]$d.DripsResidencyInUs; $h+=[double]$d.HwDripsResidencyInUs; $n+=[double]$d.DripsTransitions; $e+=$u*[double]$d.EnergyDrain }; if($s -eq 0){'RESULT: no sleep was recorded'}else{'RESULT: slept {0:N0} s, CPU rest {1:N0} s in {2:N0} parts, DEEP SLEEP {3:N1} s, power {4:N1} W' -f ($s/1e6),($c/1e6),$n,($h/1e6),($e/$s/1000)}"
echo Restart the machine to get the normal Realtek sound back.
pause
exit /b 0

:fail
echo.
echo RESULT: FAILED - %WHY%
pause
exit /b 1
