# 检测板载 CMSIS-DAP 调试器与可移动磁盘（DAPLink）
# 用法：右键“使用 PowerShell 运行”，或命令行
#   powershell -ExecutionPolicy Bypass -File tools\detect_probe.ps1

$ErrorActionPreference = 'SilentlyContinue'
Write-Host '=== 1) 调试器类 USB 设备 ===' -ForegroundColor Cyan
# 不能用 'DAP' 这种短片段，否则会误中 Adapter
$probePattern = 'CMSIS-?DAP|DAPLink|MBED|ST-?LINK|STLink|STMicroelectronics|USB Serial'
$devs = Get-PnpDevice -PresentOnly | Where-Object { $_.FriendlyName -match $probePattern }
if ($devs) {
    $devs | Select-Object Status, Class, FriendlyName, InstanceId | Format-List
} else {
    Write-Host '  没有发现 CMSIS-DAP / DAPLink / ST-LINK 设备。' -ForegroundColor Yellow
    Write-Host '  → 检查 USB 线是否插在板载 DAP 对应的口、是否是数据线。'
}

Write-Host ''
Write-Host '=== 2) 可移动磁盘（DAPLink 拖拽模式） ===' -ForegroundColor Cyan
$vols = Get-Volume | Where-Object { $_.DriveType -eq 'Removable' -and $_.DriveLetter }
$hit = $false
foreach ($v in $vols) {
    $label = $v.FileSystemLabel
    $free = [math]::Round($v.SizeRemaining / 1MB)
    Write-Host ("  {0}:  卷标='{1}'  剩余 {2} MB" -f $v.DriveLetter, $label, $free)
    if ($label -match 'DAPLINK|MBED|MICROBIT') {
        $hit = $true
        $bin = Join-Path $PSScriptRoot '..\Debug\08-10_01_EXTI_TIM_Blink.bin'
        Write-Host '  → 发现 DAPLink 盘：把 .bin 复制到该盘根目录即可烧录' -ForegroundColor Green
        if (Test-Path $bin) {
            Write-Host ("     Copy-Item '{0}' '{1}:\' -Force" -f (Resolve-Path $bin).Path, $v.DriveLetter)
        }
    }
}
if (-not $hit) {
    Write-Host '  没有发现 DAPLINK/MBED 卷（多数板载 DAP 只在 SWD 模式工作，这属正常）。'
}

Write-Host ''
Write-Host '=== 3) 本机已装的烧录工具 ===' -ForegroundColor Cyan
$py = 'E:\deepseek\resources\runtime\primary-runtime\dependencies\python\python.exe'
$keil = @('C:\Keil_v5\UV4\UV4.exe', 'C:\Keil\UV4\UV4.exe') | Where-Object { Test-Path $_ }
$cp = @(
    'C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe',
    'C:\Program Files (x86)\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe'
) | Where-Object { Test-Path $_ }
$pyocdOk = $false
if (Test-Path $py) {
    $r = & $py -c "import importlib.util as u;print('ok' if u.find_spec('pyocd') else 'no')" 2>$null
    $pyocdOk = ($r -eq 'ok')
}
$ocd = Get-Command openocd -ErrorAction SilentlyContinue

Write-Host ("  Keil UV4               : {0}" -f $(if ($keil) { $keil[0] } else { '未安装' }))
Write-Host ("  STM32CubeProgrammer    : {0}" -f $(if ($cp)   { $cp[0]   } else { '未安装' }))
Write-Host ("  pyocd                  : {0}" -f $(if ($pyocdOk) { '已安装' } else { '未安装（powershell -File tools\flash_pyocd.ps1 -Install）' }))
Write-Host ("  openocd                : {0}" -f $(if ($ocd)  { $ocd.Source } else { '未安装' }))

Write-Host ''
Write-Host '=== 结论 ===' -ForegroundColor Cyan
if ($devs) {
    Write-Host '  调试器已就绪：Keil 用 CMSIS-DAP Debugger + SWD；或 pyocd flash -t stm32f407ze <hex>。'
} elseif ($hit) {
    Write-Host '  进入 DAPLink 拖拽模式：把 Debug 下的 .bin 复制到该盘根目录。'
} else {
    Write-Host '  没检测到调试器：先查线/口/供电，再看《烧录与实测_操作步骤.md》第二节与第十节。'
}
