param([string]$Hex = "")
$ErrorActionPreference = 'Continue'
$proj = Split-Path -Parent $PSScriptRoot
if (-not $Hex) { $Hex = Join-Path $proj 'Debug\UART_Echo.hex' }
if (-not (Test-Path $Hex)) { throw "找不到固件: $Hex" }
$od = Get-ChildItem 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins' -Directory -Filter 'com.st.stm32cube.ide.mcu.externaltools.openocd.win32*' |
      ForEach-Object { Join-Path $_.FullName 'tools\bin\openocd.exe' } | Where-Object { Test-Path $_ } | Select-Object -First 1
$sc = Get-ChildItem 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins' -Directory -Filter 'com.st.stm32cube.ide.mcu.debug.openocd*' |
      ForEach-Object { Join-Path $_.FullName 'resources\openocd\st_scripts' } | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $od -or -not $sc) { throw '找不到 CubeIDE 自带的 OpenOCD / 脚本目录' }
$out = & $od -s $sc -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg `
       -c 'reset_config srst_only srst_nogate connect_assert_srst' `
       -c "program {$Hex} verify reset exit" 2>&1
$out | Select-String -Pattern 'CMSIS-DAP|SWD DPIDR|device id|flash size|Programming|Verified|Error|Info : stm32f4x' |
      ForEach-Object { $_.Line.Trim() }
if ($out -match 'Verified OK') { "烧录成功" ; exit 0 }
"烧录失败" ; exit 1