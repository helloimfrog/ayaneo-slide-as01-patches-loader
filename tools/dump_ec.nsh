echo -off
# Reads the 128 KiB EC flash of an AYANEO Slide (AS01) with the vendor tool.
# Uses only the save option of ifu. Never flashes. Not yet tried on real hardware.
# USB root must hold only: EFI\BOOT\BootX64.efi, ifu.efi, dump_ec.nsh
# Never name this file startup.nsh: it must not run by itself.
# Usage: fs0:   then   dump_ec   (one read per run, run it twice)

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
echo If you see EC ACK Fail, discard the file and do not retry.
pause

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
if exist ec1.bin then
  mv ITEFW.bin ec2.bin
  ls ec2.bin
  echo Second read saved as ec2.bin
  goto check
endif
mv ITEFW.bin ec1.bin
ls ec1.bin
echo First read saved as ec1.bin. If the machine behaves normally, run dump_ec again.

:check
echo The size must be exactly 131072 bytes. Save OK alone proves nothing.
echo Both files must have the same SHA-256. Compare them on another computer.

:end
