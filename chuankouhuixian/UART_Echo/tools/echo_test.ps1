# =============================================================================
# echo_test.ps1 —— 主机侧串口回显自动测试（PowerShell 5.1，UTF-8 BOM）
#
# 作用：代替手工点击"发送"，按实验要求的 6 组输入逐项收发，比较字节内容，
#       并把每一组的发送/接收十六进制与字节数写进日志，便于写进实验报告。
#
# 用法：
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\echo_test.ps1 -Port COM5
#   powershell ... -Port COM5 -SkipBanner      # 不等待启动提示
#   powershell ... -Port COM5 -TriggerReset    # 先用 OpenOCD 复位目标板再测
#
# 注意：
#   * 只测"设备返回的字节"，不判断显示；中文能否看清由串口助手的 UTF-8 设置决定。
#   * 板子上的程序必须是本工程固件（上电常亮/回显，115200 8N1）。
# =============================================================================
param(
    [Parameter(Mandatory = $true)][string]$Port,
    [int]$BaudRate = 115200,
    [string]$Label = "echo",
    [switch]$SkipBanner,
    [switch]$TriggerReset,
    [int]$ReadTimeoutMs = 600
)

$ErrorActionPreference = 'Continue'
$proj = Split-Path -Parent $PSScriptRoot
$logDir = Join-Path $proj '实测'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$logPath = Join-Path $logDir ("{0}_{1:yyyyMMdd_HHmmss}.log" -f $Label, (Get-Date))
$lines = New-Object System.Collections.Generic.List[string]

function Log([string]$text) {
    Write-Host $text
    $lines.Add($text)
}

function BytesToHex([byte[]]$bytes) {
    if ($null -eq $bytes -or $bytes.Length -eq 0) { return '(空)' }
    return (($bytes | ForEach-Object { $_.ToString('X2') }) -join ' ')
}

function Read-Exact($sp, [int]$count, [int]$timeoutMs) {
    $buf = New-Object System.Collections.Generic.List[byte]
    $deadline = [DateTime]::UtcNow.AddMilliseconds($timeoutMs)
    while ($buf.Count -lt $count -and [DateTime]::UtcNow -lt $deadline) {
        if ($sp.BytesToRead -gt 0) {
            $tmp = New-Object byte[] $sp.BytesToRead
            $n = $sp.Read($tmp, 0, $tmp.Length)
            for ($i = 0; $i -lt $n; $i++) { $buf.Add($tmp[$i]) }
        } else {
            Start-Sleep -Milliseconds 5
        }
    }
    return , $buf.ToArray()
}

function Drain($sp, [int]$quietMs = 150) {
    $buf = New-Object System.Collections.Generic.List[byte]
    $last = [DateTime]::UtcNow
    while (([DateTime]::UtcNow - $last).TotalMilliseconds -lt $quietMs) {
        if ($sp.BytesToRead -gt 0) {
            $tmp = New-Object byte[] $sp.BytesToRead
            $n = $sp.Read($tmp, 0, $tmp.Length)
            for ($i = 0; $i -lt $n; $i++) { $buf.Add($tmp[$i]) }
            $last = [DateTime]::UtcNow
        } else {
            Start-Sleep -Milliseconds 5
        }
    }
    return , $buf.ToArray()
}

function OpenocdReset {
    $od = Get-ChildItem 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins' -Directory -Filter 'com.st.stm32cube.ide.mcu.externaltools.openocd.win32*' |
        ForEach-Object { Join-Path $_.FullName 'tools\bin\openocd.exe' } | Where-Object { Test-Path $_ } | Select-Object -First 1
    $scripts = Get-ChildItem 'E:\stm32IDE\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins' -Directory -Filter 'com.st.stm32cube.ide.mcu.debug.openocd*' |
        ForEach-Object { Join-Path $_.FullName 'resources\openocd\st_scripts' } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $od -or -not $scripts) { Log '[复位] 找不到 OpenOCD，跳过'; return }
    # 用 cmd 承接 openocd 的 stderr；PowerShell 5.1 把 stderr 当错误，直接 & 会在 Stop 模式下中断脚本
    $cmd = '"{0}" -s "{1}" -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg -c "reset_config srst_only srst_nogate connect_assert_srst" -c "init; reset run; shutdown" 2>&1' -f $od, $scripts
    $out = & cmd /c $cmd | Out-String
    foreach ($ln in ($out -split "`r?`n")) {
        if ($ln -match 'DPIDR|CMSIS-DAP|Error|Resetting') { Log ("[复位] " + $ln.Trim()) }
    }
}

Log ("=== 串口回显自动测试  {0:yyyy-MM-dd HH:mm:ss} ===" -f (Get-Date))
Log ("端口 {0}, {1} 8N1, 无流控；日志 {2}" -f $Port, $BaudRate, $logPath)

$sp = New-Object System.IO.Ports.SerialPort $Port, $BaudRate, 'None', 8, 'One'
$sp.Handshake = 'None'
$sp.ReadTimeout = 500
$sp.WriteTimeout = 1000
$sp.Open()
Log ("串口已打开：{0}" -f $sp.PortName)
if ($TriggerReset) { $sp.DiscardInBuffer(); OpenocdReset; Start-Sleep -Milliseconds 400 }

$allPass = $true

# ---- 1. 启动提示 ----
$banner = @()
if (-not $SkipBanner) {
    Start-Sleep -Milliseconds 200
    $banner = Drain $sp 400
    $bannerText = [System.Text.Encoding]::ASCII.GetString($banner)
    Log ("[1 启动提示] 收到 {0} 字节: {1}" -f $banner.Length, (BytesToHex $banner))
    Log ("              文本: {0}" -f ($bannerText -replace "`r", '\r' -replace "`n", '\n'))
    $okBanner = ($banner.Length -gt 0) -and ($bannerText -match 'ready')
    if (-not $okBanner) { $allPass = $false }
    Log ("              判定: {0}（应为一行提示并以 CR LF 结束）" -f $(if ($okBanner) { 'PASS' } else { 'FAIL' }))
} else {
    Log "[1 启动提示] 已跳过（-SkipBanner）"
}

# ---- 2..7. 逐项收发 ----
$cases = @(
    @{ Name = '2 英文 hello';      Send = [System.Text.Encoding]::ASCII.GetBytes('hello');                                  Expect = $null },
    @{ Name = '3 重复收发 A/12345/hello'; Send = @([System.Text.Encoding]::ASCII.GetBytes('A'), [System.Text.Encoding]::ASCII.GetBytes('12345'), [System.Text.Encoding]::ASCII.GetBytes('hello')); Expect = $null },
    @{ Name = '4 中文 你好(UTF-8)'; Send = [System.Text.Encoding]::UTF8.GetBytes('你好');                                  Expect = $null },
    @{ Name = '5 HEX 00 01 7F 80 FF'; Send = [byte[]](0x00, 0x01, 0x7F, 0x80, 0xFF);                                     Expect = $null },
    @{ Name = '6 换行 hello CRLF x2'; Send = [System.Text.Encoding]::ASCII.GetBytes("hello`r`nhello`r`n");               Expect = $null }
)

foreach ($c in $cases) {
    $segments = @()
    if ($c.Send -is [byte[]]) { $segments = @(, $c.Send) } else { $segments = $c.Send }
    $sentAll = New-Object System.Collections.Generic.List[byte]
    $recvAll = New-Object System.Collections.Generic.List[byte]
    foreach ($seg in $segments) {
        $sp.DiscardInBuffer()
        $sp.Write($seg, 0, $seg.Length)
        $r = Read-Exact $sp $seg.Length $ReadTimeoutMs
        foreach ($b in $seg) { $sentAll.Add($b) }
        foreach ($b in $r) { $recvAll.Add($b) }
        Start-Sleep -Milliseconds 60
    }
    $sentHex = BytesToHex $sentAll.ToArray()
    $recvHex = BytesToHex $recvAll.ToArray()
    $same = ($sentAll.Count -eq $recvAll.Count)
    if ($same) {
        for ($i = 0; $i -lt $sentAll.Count; $i++) { if ($sentAll[$i] -ne $recvAll[$i]) { $same = $false; break } }
    }
    Log ("[{0}] 发送 {1} 字节: {2}" -f $c.Name, $sentAll.Count, $sentHex)
    Log ("           接收 {0} 字节: {1}" -f $recvAll.Count, $recvHex)
    Log ("           判定: {0}" -f $(if ($same) { 'PASS' } else { 'FAIL' }))
    if (-not $same) { $allPass = $false }
}

$sp.Close()
Log ("=== 总判定: {0} ===" -f $(if ($allPass) { 'ALL PASS' } else { 'HAS FAIL' }))
Set-Content -Path $logPath -Value $lines -Encoding UTF8
Log ("日志已写入 {0}" -f $logPath)
if (-not $allPass) { exit 1 }
exit 0
