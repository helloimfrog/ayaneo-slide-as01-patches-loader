echo -off
# Reads the 128 KiB EC flash of an AYANEO Slide (AS01) with the vendor tool.
# Uses only the save option of ifu. Never flashes. Tried on one real AS01 with EC 0.1B.1.
# USB root must hold only: EFI\BOOT\BootX64.efi, ifu.efi, dump_ec.nsh
# Automatic USB: also copy dump_ec_startup.nsh to EFI\BOOT\Startup.nsh.
# Manual use: fs0:   then   dump_ec
# Reads twice (ec1.bin, ec2.bin) with one key press in between.

if not exist ifu.efi then
  echo STOP: ifu.efi is not here. Switch to the USB drive first, for example fs0:
  goto end
endif
if exist FEC64.NSH then
  echo STOP: vendor flash script found. Remove FEC64.NSH from this USB drive.
  goto end
endif
if exist ITE_Eii*.bin then
  echo STOP: vendor EC image found. Remove it from this USB drive.
  goto end
endif
if exist ITEFW.bin then
  echo STOP: ITEFW.bin is left over from an earlier read. Rename or delete it.
  goto end
endif
if exist ec2.bin then
  echo STOP: ec2.bin already exists. Copy the dumps to another computer.
  goto end
endif

echo WARNING: the EC stops its normal work during the read.
echo Fan control and charging are not updated until it finishes.
echo Plug in the charger and let the machine cool down first.
echo If it hangs, hold the power button. There is no timeout.
if exist ec1.bin then
  echo ec1.bin already exists. Only the second read is left.
  goto second
endif

echo FIRST READ
# Same two commands as the vendor script: select the flash region.
mm 66 DD -w 1 -io
mm 66 DD -w 1 -io
# S 128 = save 128 KiB. j = resume the EC without reset, so the file gets closed.
# k = skip the keyboard controller command.
ifu /S 128 /j /k

if not exist ITEFW.bin then
  echo FAILED: ifu did not create ITEFW.bin
  goto end
endif
mv ITEFW.bin ec1.bin
ls ec1.bin

:second
echo LOOK AT THE SCREEN. Press q to stop if you saw EC ACK Fail,
echo if ec1.bin is not 131072 bytes, or if the fan or keyboard acts strangely.
echo After EC ACK Fail do not retry. Otherwise press another key for read two.
pause

echo SECOND READ
mm 66 DD -w 1 -io
mm 66 DD -w 1 -io
ifu /S 128 /j /k

if not exist ITEFW.bin then
  echo FAILED: ifu did not create ITEFW.bin
  goto end
endif
mv ITEFW.bin ec2.bin
ls ec2.bin
comp ec1.bin ec2.bin

echo Both files must be 131072 bytes with no difference. Save OK proves nothing.
echo If you saw EC ACK Fail, discard both files.
echo Done. Hold the power button to turn off, remove the USB drive,
echo then check both files on another computer.

:end
