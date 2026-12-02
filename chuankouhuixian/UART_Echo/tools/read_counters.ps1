# 一次性读 STM32 内部收发计数（SWD，不需要串口）
param(
    [string]$Port = '',          # 仅用于显示提示，可留空
    [int]$Watch = 0              # >0 时每 1 s 读一次，共 $Watch 次
)

$ErrorActionPreference = 'Continue'

function Find-OpenOcd {
    $dir = Get-ChildItem 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins' -Directory -Filter 'com.st.stm32cube.ide.mcu.externaltools.openocd.win32*' |
        Select-Object -First 1
    if (-not $dir) { throw '找不到 CubeIDE 自带的 openocd' }
    Join-Path $dir.FullName 'tools\bin\openocd.exe'
}
function Find-Scripts {
    $dir = Get-ChildItem 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins' -Directory -Filter 'com.st.stm32cube.ide.mcu.debug.openocd*' |
        Select-Object -First 1
    if (-not $dir) { throw '找不到 CubeIDE 自带的 openocd 脚本目录' }
    Join-Path $dir.FullName 'resources\openocd\st_scripts'
}

$od = Find-OpenOcd
$sc = Find-Scripts

function Read-Counters {
    # 兼容两种固件布局（移动重生成后变量地址有偏移），两种地址都读，自动挑有数据的一组
$c = 'init; ' +
     'echo N_RX=[mdw 0x20000434]; echo N_TX=[mdw 0x20000438]; echo N_OVF=[mdw 0x2000043c]; ' +
     'echo O_RX=[mdw 0x20000430]; echo O_TX=[mdw 0x20000434]; echo O_OVF=[mdw 0x20000438]; shutdown'
    $cmd = '"{0}" -s "{1}" -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg -c "{2}" 2>&1' -f $od, $sc, $c
    $out = (& cmd /c $cmd | Out-String)
    function Get-Val([string]$text, [string]$key) {
        $m = [regex]::Match($text, $key + '=0x[0-9a-fA-F]+:\s*([0-9a-fA-F]{8})')
        if ($m.Success) { return [Convert]::ToInt64($m.Groups[1].Value, 16) }
        return $null
    }
    $nRx = Get-Val $out 'N_RX'; $nTx = Get-Val $out 'N_TX'; $nOv = Get-Val $out 'N_OVF'
    $oRx = Get-Val $out 'O_RX'; $oTx = Get-Val $out 'O_TX'; $oOv = Get-Val $out 'O_OVF'
    if ($null -eq $nRx -and $null -eq $oRx) { throw ("读寄存器失败：`n" + $out) }
    # 新布局优先；若新布局全 0 而旧布局有数，说明板上还是旧固件
    if (($nRx -eq 0 -and $nTx -eq 0) -and (($oRx + $oTx) -gt 0)) {
        [pscustomobject]@{ RxTotal = $oRx; TxTotal = $oTx; RxOverflow = $oOv; Layout = 'old(0x20000430)' }
    } else {
        [pscustomobject]@{ RxTotal = $nRx; TxTotal = $nTx; RxOverflow = $nOv; Layout = 'new(0x20000434)' }
    }
}

Write-Host '== STM32 内部收发计数（SWD 读 RAM 变量）==' -ForegroundColor Cyan
Write-Host '   新版布局 0x20000434 / 0x20000438 / 0x2000043c；旧版布局 0x20000430 / 0x20000434 / 0x20000438（脚本自动识别）'
if ($Port) { Write-Host ("   串口若为 {0}，可与下面的数值对照" -f $Port) }

if ($Watch -le 0) {
    $r = Read-Counters
    Write-Host ("   收 {0} 字节 / 发 {1} 字节 / 溢出 {2}  （{3}）" -f $r.RxTotal, $r.TxTotal, $r.RxOverflow, $r.Layout) -ForegroundColor Green
    if ($r.RxTotal -eq $r.TxTotal) { Write-Host '   收发相等：收到的字节都已原样发回' }
    if ($r.RxOverflow -gt 0) { Write-Host '   注意：出现过溢出丢字节' -ForegroundColor Yellow }
    exit 0
}

for ($i = 1; $i -le $Watch; $i++) {
    $r = Read-Counters
    Write-Host ("[{0:HH:mm:ss}] 收 {1,6} 发 {2,6} 溢出 {3}" -f (Get-Date), $r.RxTotal, $r.TxTotal, $r.RxOverflow)
    Start-Sleep -Seconds 1
}
exit 0
