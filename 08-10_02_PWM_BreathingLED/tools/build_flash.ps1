#requires -Version 5.1
<#
build_flash.ps1 —— 改宏 -> 编译 -> 生成 hex/bin -> 烧录 -> （可选）采样 -> 分析

用法示例：
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_flash.ps1 -StartMode BLINK -Label blink_check
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_flash.ps1 -StartMode BREATHE -BreatheInterval 10 -Label breathe4s -Samples 260

参数：
  -StartMode        STEADY | BLINK | BREATHE（对应 app.h 的 APP_START_MODE）
  -BreatheInterval  呼吸更新间隔 ms（默认 5，任务4 用 10）
  -Label            日志名（实测\<Label>.log）
  -Samples          SWD 采样点数（0 = 不采样）
#>
param(
    [ValidateSet('STEADY', 'BLINK', 'BREATHE')]
    [string]$StartMode = 'STEADY',
    [int]$BreatheInterval = 5,
    [string]$Label = 'check',
    [int]$Samples = 120
)

$ErrorActionPreference = 'Continue'
$Project = 'E:\GitHubDesktopSetup-x64\xcc-embed-202402-2411020067\08-10_02_PWM_BreathingLED'
$IdeRoot = 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE'
$Builder = Join-Path $IdeRoot 'stm32cubeidec.exe'
$Plugins = Join-Path $IdeRoot 'plugins'
$Objcopy = Join-Path $Plugins 'com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32.14.3.rel1.win32_1.0.100.202602081740\tools\bin\arm-none-eabi-objcopy.exe'
$OpenOcd = Join-Path $Plugins 'com.st.stm32cube.ide.mcu.externaltools.openocd.win32_2.4.500.202604080855\tools\bin\openocd.exe'
$Scripts = Join-Path $Plugins 'com.st.stm32cube.ide.mcu.debug.openocd_2.3.400.202606220929\resources\openocd\st_scripts'

function Set-Header([string]$Path, [string]$Pattern, [string]$Replacement) {
    $text = [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8)
    if (-not [regex]::IsMatch($text, $Pattern)) { throw "未找到可替换的宏：$Pattern in $Path" }
    $new = [regex]::Replace($text, $Pattern, $Replacement)
    [System.IO.File]::WriteAllText($Path, $new, (New-Object System.Text.UTF8Encoding($false)))
}

# 1) 改宏
$appH = Join-Path $Project 'Core\Inc\app.h'
Set-Header $appH '(?m)^#define\s+APP_START_MODE\s+APP_MODE_\w+' "#define APP_START_MODE              APP_MODE_$StartMode"
Set-Header $appH '(?m)^#define\s+APP_BREATHE_INTERVAL_MS\s+\d+U' "#define APP_BREATHE_INTERVAL_MS     ${BreatheInterval}U"

# 2) touch 全部 Core 源文件，避免 mtime 增量构建漏编译
Get-ChildItem (Join-Path $Project 'Core') -Recurse -Include *.c, *.h, *.s | ForEach-Object {
    $_.LastWriteTime = Get-Date
}

# 3) 编译
$ws = Join-Path $env:TEMP 'cubeide_ws_pwm'
& $Builder -nosplash -application org.eclipse.cdt.managedbuilder.core.headlessbuild -data $ws -build '08-10_02_PWM_BreathingLED/Debug' 2>&1 |
    Select-String -Pattern 'error|warning|Build Finished|Finished' | ForEach-Object { $_.Line }
if ($LASTEXITCODE -ne 0) { throw "编译失败" }

# 4) 重新生成 hex/bin（每次 build 后必须重做）
$elf = Join-Path $Project 'Debug\08-10_02_PWM_BreathingLED.elf'
$hex = Join-Path $Project 'Debug\08-10_02_PWM_BreathingLED.hex'
$bin = Join-Path $Project 'Debug\08-10_02_PWM_BreathingLED.bin'
& $Objcopy -O ihex $elf $hex
& $Objcopy -O binary $elf $bin

# 5) 烧录
$flash = & $OpenOcd -s $Scripts -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg -c "reset_config srst_only srst_nogate connect_assert_srst; program {$hex} verify reset exit" 2>&1
$flash | Select-String -Pattern 'Programming|Verified|Resetting|Error' | ForEach-Object { $_.Line }
if (-not ($flash -match 'Verified OK')) { throw "烧录/校验失败" }

# 6) 采样
if ($Samples -gt 0) {
    $log = Join-Path $Project "实测\$Label.log"
    $tcl = Join-Path $env:TEMP "sample_$Label.tcl"
    $lines = @(
        'init'
        'set start [clock milliseconds]'
        "for {set i 0} {`$i < $Samples} {incr i} {"
        '  set t [expr {[clock milliseconds]-$start}]'
        '  echo "S $t [mdw 0x40014434] [mdw 0x2000002c] [mdw 0x40021414]"'
        '  sleep 22'
        '}'
        'shutdown'
    )
    $lines | Set-Content $tcl -Encoding ASCII
    & $OpenOcd -s $Scripts -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg -c "reset_config srst_only srst_nogate" -f $tcl 2>&1 |
        Select-String -Pattern '^S \d' | ForEach-Object { $_.Line } | Set-Content $log -Encoding ASCII
    Write-Host "SAMPLE=$log"
}
