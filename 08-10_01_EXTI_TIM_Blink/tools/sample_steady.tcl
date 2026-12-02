init
echo "=== RUN_MARK start ==="
set start [clock milliseconds]
for {set i 0} {$i < 220} {incr i} {
  set t [expr {[clock milliseconds] - $start}]
  set odr [lindex [mdw 0x40021414] 1]
  set st  [lindex [mdw 0x2000002C] 1]
  set ms  [lindex [mdw 0x20000028] 1]
  echo "S $t $odr $st $ms"
  sleep 18
}
echo "=== RUN_MARK end ==="
shutdown