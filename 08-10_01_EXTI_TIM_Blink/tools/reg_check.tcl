init
set arr [lindex [mdw 0x40001028] 1]
set psc [lindex [mdw 0x4000102C] 1]
echo "TIM6_ARR=0x[format %08X $arr]  TIM6_PSC=0x[format %08X $psc]"
set a1 [lindex [mdw 0x20000028] 1]
sleep 1000
set a2 [lindex [mdw 0x20000028] 1]
echo "app_ms t0=$a1  t+1000ms=$a2"
echo "ODR=[mdw 0x40021414]"
shutdown