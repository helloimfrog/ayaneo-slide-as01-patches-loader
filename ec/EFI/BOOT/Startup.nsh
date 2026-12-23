echo -off
if exist fs0:\FEC64.NSH then 
set test "fs0:"
endif
if exist fs1:\FEC64.NSH then 
set test "fs1:"
endif
if exist fs2:\FEC64.NSH then 
set test "fs2:"
endif
if exist fs3:\FEC64.NSH then 
set test "fs3:"
endif
if exist fs4:\FEC64.NSH then 
set test "fs4:"
endif
if exist fs5:\FEC64.NSH then 
set test "fs5:"
endif
if exist fs6:\FEC64.NSH then 
set test "fs6:"
endif
if exist fs7:\FEC64.NSH then 
set test "fs7:"
endif
if exist fs8:\FEC64.NSH then 
set test "fs8:"
endif


%test%
cls 3
ls
date
time
FEC64.NSH
