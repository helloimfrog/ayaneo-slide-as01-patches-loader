echo -off
# Starts dump_ec.nsh by itself. Copy to EFI\BOOT\Startup.nsh on the dump USB only.
# This is not the vendor Startup.nsh and it never flashes.
# Press ESC during the shell countdown to skip it.
if exist fs0:\dump_ec.nsh then
  fs0:
  goto run
endif
if exist fs1:\dump_ec.nsh then
  fs1:
  goto run
endif
if exist fs2:\dump_ec.nsh then
  fs2:
  goto run
endif
if exist fs3:\dump_ec.nsh then
  fs3:
  goto run
endif
if exist fs4:\dump_ec.nsh then
  fs4:
  goto run
endif
if exist fs5:\dump_ec.nsh then
  fs5:
  goto run
endif
if exist fs6:\dump_ec.nsh then
  fs6:
  goto run
endif
if exist fs7:\dump_ec.nsh then
  fs7:
  goto run
endif
if exist fs8:\dump_ec.nsh then
  fs8:
  goto run
endif
echo STOP: dump_ec.nsh was not found on fs0: to fs8:
goto end

:run
dump_ec.nsh

:end
