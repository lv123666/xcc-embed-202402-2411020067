init
sleep 300
puts "=== steady check ==="
for {set i 0} {[expr {$i < 8}]} {incr i} {
  set odr [mdw 0x40021414]
  set ms  [mdw 0x20000028]
  set mode [mdb 0x2000002D]
  set cnt [mdb 0x2000003C]
  echo "S $odr $ms $mode $cnt"
  sleep 400
}
shutdown