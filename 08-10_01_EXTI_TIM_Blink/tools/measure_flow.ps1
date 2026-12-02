# ASCII-only helper (saved as UTF-8 WITH BOM so PowerShell 5.1 reads the Chinese folder name correctly):
# touch sources (avoid stale mtime from Copy-Item restores) -> build -> objcopy -> flash -> verify TIM6 ARR
# -> sample PF6 ODR + s_app_ms over SWD -> analyze.
param(
  [Parameter(Mandatory=$true)][string]$Label,
  [int]$Iters = 260,
  [string]$Proj = 'E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067\08-10_01_EXTI_TIM_Blink'
)

$ErrorActionPreference = 'Continue'
$ide     = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\stm32cubeidec.exe'
$plugins = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins'
$gnubin  = Join-Path $plugins 'com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740\tools\bin'
$ocd     = (Get-ChildItem $plugins -Recurse -Filter 'openocd.exe' | Select-Object -First 1).FullName
$scripts = Join-Path (Get-ChildItem $plugins -Directory | Where-Object Name -match 'debug\.openocd' | Select-Object -First 1).FullName 'resources\openocd\st_scripts'
$py      = 'E:\deepseek\resources\runtime\primary-runtime\dependencies\python\python.exe'
$elf     = Join-Path $Proj 'Debug\08-10_01_EXTI_TIM_Blink.elf'
$logDir  = Join-Path $Proj '实测'

Write-Host '--- touch sources ---'
$now = Get-Date
Get-ChildItem (Join-Path $Proj 'Core') -Recurse -Include *.c, *.h | ForEach-Object { $_.LastWriteTime = $now }

Write-Host '--- build ---'
& $ide -nosplash -application org.eclipse.cdt.managedbuilder.core.headlessbuild -data 'C:\Users\ASUS\AppData\Local\Temp\cubeide_ws_blink' -build '08-10_01_EXTI_TIM_Blink/Debug' 2>&1 |
  Select-String -Pattern 'Build Finished|error:' | ForEach-Object { $_.Line }

Write-Host '--- objcopy hex/bin ---'
& (Join-Path $gnubin 'arm-none-eabi-objcopy.exe') -O ihex $elf (Join-Path $Proj 'Debug\08-10_01_EXTI_TIM_Blink.hex')
& (Join-Path $gnubin 'arm-none-eabi-objcopy.exe') -O binary $elf (Join-Path $Proj 'Debug\08-10_01_EXTI_TIM_Blink.bin')

Write-Host '--- symbols ---'
$nmOut = & (Join-Path $gnubin 'arm-none-eabi-nm.exe') -S $elf
$line = ($nmOut | Select-String -Pattern '\bs_app_ms\s*$').Line
$appMsAddr = (($line.Trim() -split '\s+')[0]).PadLeft(8, '0')
Write-Host "s_app_ms = 0x$appMsAddr"

Write-Host '--- flash ---'
& $ocd -s $scripts -f 'interface/cmsis-dap.cfg' -f 'target/stm32f4x.cfg' -c "program {$elf} verify reset exit" 2>&1 |
  Select-String -Pattern 'Verified|Error' | ForEach-Object { $_.Line }

Write-Host '--- target check (TIM6 ARR/PSC) ---'
$chk = @"
init
echo "CHECK_ARR=[lindex [mdw 0x40001028] 1] CHECK_PSC=[lindex [mdw 0x4000102C] 1]"
shutdown
"@
$chkPath = Join-Path $Proj 'tools\check_run.tcl'
[System.IO.File]::WriteAllText($chkPath, $chk, (New-Object System.Text.UTF8Encoding($false)))
$chkOut = & $ocd -s $scripts -f 'interface/cmsis-dap.cfg' -f 'target/stm32f4x.cfg' -f $chkPath 2>&1
$chkOut | Select-String -Pattern 'CHECK_' | ForEach-Object { $_.Line }

Write-Host "--- sample ($Iters x ~31 ms) ---"
$tcl = @"
init
echo "=== RUN_MARK start ==="
set start [clock milliseconds]
for {set i 0} {`$i < $Iters} {incr i} {
  set t [expr {[clock milliseconds] - `$start}]
  set odr [lindex [mdw 0x40021414] 1]
  set ms  [lindex [mdw 0x$appMsAddr] 1]
  echo "S `$t `$odr `$ms"
  sleep 18
}
echo "=== RUN_MARK end ==="
shutdown
"@
$tclPath = Join-Path $Proj 'tools\sample_run.tcl'
[System.IO.File]::WriteAllText($tclPath, $tcl, (New-Object System.Text.UTF8Encoding($false)))
$out = & $ocd -s $scripts -f 'interface/cmsis-dap.cfg' -f 'target/stm32f4x.cfg' -f $tclPath 2>&1
$lines = $out | ForEach-Object { $_.ToString() }
$log = Join-Path $logDir ($Label + '.log')
[System.IO.File]::WriteAllLines($log, $lines, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "log = $log ($($lines.Count) lines)"

Write-Host '--- analyze ---'
& $py (Join-Path $logDir 'analyze_log.py') ($log + '::' + $Label)
