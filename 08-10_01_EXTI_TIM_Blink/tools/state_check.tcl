init
echo "=== state after flash ==="
set st [lindex [mdw 0x2000002C] 1]
set ms [lindex [mdw 0x20000028] 1]
set nt [lindex [mdw 0x20000038] 1]
set pc [lindex [read_memory 0x20000038 32 1] 0]
echo "STATE_WORD=0x[format %08X $st]"
echo "APP_MS=$ms"
echo "NEXT_TOGGLE=$nt"
echo "S_PC=$(stm32f4x.cpu curstate)"
echo "=== reset and read again ==="
reset run
sleep 500
set st2 [lindex [mdw 0x2000002C] 1]
set ms2 [lindex [mdw 0x20000028] 1]
set nt2 [lindex [mdw 0x20000038] 1]
echo "STATE_WORD2=0x[format %08X $st2]  APP_MS2=$ms2  NEXT2=$nt2"
echo "ODR=[mdw 0x40021414]"
sleep 450
echo "ODR_after450=[mdw 0x40021414]  APP_MS3=[mdw 0x20000028]  NT3=[mdw 0x20000038]"
shutdown