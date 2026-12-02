init
sleep 200
puts "START"
set t0 [clock milliseconds]
for {set i 0} {[expr {$i < 80}]} {incr i} {
  set t  [expr {[clock milliseconds]-$t0}]
  set idr [mdw 0x40021010]
  set odr [mdw 0x40021414]
  set ms  [mdw 0x20000028]
  set md  [mdb 0x2000002D]
  set pc  [mdb 0x2000003C]
  echo "S $t | $idr | $odr | $ms | $md | $pc"
  sleep 450
}
puts "DONE"
shutdown