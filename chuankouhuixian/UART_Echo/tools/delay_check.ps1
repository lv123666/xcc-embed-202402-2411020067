# 测量“延时回显”的往返时间：发送 N 字节，记录从 Write 完成到收齐回显的毫秒数
# 用法：powershell -NoProfile -ExecutionPolicy Bypass -File tools\delay_check.ps1 -Port COM5 -Text hello -Rounds 5
param(
    [Parameter(Mandatory = $true)][string]$Port,
    [string]$Text = 'hello',
    [int]$Rounds = 5,
    [int]$ReadTimeoutMs = 3000
)

$ErrorActionPreference = 'Continue'

if (-not ([System.Management.Automation.PSTypeName]'Devices.Port').Type) {
    Add-Type -AssemblyName System.IO.Ports -ErrorAction SilentlyContinue
}

$sp = New-Object System.IO.Ports.SerialPort $Port, 115200, 'None', 8, 'One'
$sp.ReadTimeout = 200
$sp.WriteTimeout = 1000

try {
    $sp.Open()
} catch {
    Write-Host ("打开 {0} 失败：{1}" -f $Port, $_.Exception.Message) -ForegroundColor Red
    Write-Host '多半是串口助手还占着这个口，先点“关闭串口”再跑本脚本。' -ForegroundColor Yellow
    exit 2
}

Write-Host ("端口 {0} 已打开；发送 '{1}' 共 {2} 轮" -f $Port, $Text, $Rounds) -ForegroundColor Cyan
Start-Sleep -Milliseconds 300
$sp.DiscardInBuffer()

$bytes = [System.Text.Encoding]::UTF8.GetBytes($Text)
$lat = @()

for ($i = 1; $i -le $Rounds; $i++) {
    $sp.DiscardInBuffer()
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $sp.Write($bytes, 0, $bytes.Length)

    $got = New-Object System.Collections.Generic.List[byte]
    $deadline = [DateTime]::Now.AddMilliseconds($ReadTimeoutMs)
    while ($got.Count -lt $bytes.Length -and [DateTime]::Now -lt $deadline) {
        try {
            $b = $sp.ReadByte()
            if ($b -ge 0) { $got.Add([byte]$b) }
        } catch { }
    }
    $sw.Stop()

    $ok = ($got.Count -eq $bytes.Length)
    for ($k = 0; $k -lt $got.Count -and $k -lt $bytes.Length; $k++) {
        if ($got[$k] -ne $bytes[$k]) { $ok = $false }
    }

    if ($ok) {
        $ms = $sw.Elapsed.TotalMilliseconds
        $lat += $ms
        Write-Host ("[{0}] 收齐 {1} 字节，往返 {2:F0} ms" -f $i, $got.Count, $ms) -ForegroundColor Green
    } else {
        Write-Host ("[{0}] 失败：收到 {1} 字节，内容不符（超时 {2} ms）" -f $i, $got.Count, $ReadTimeoutMs) -ForegroundColor Red
    }
    Start-Sleep -Milliseconds 400
}

if ($lat.Count -gt 0) {
    $avg = ($lat | Measure-Object -Average).Average
    $min = ($lat | Measure-Object -Minimum).Minimum
    $max = ($lat | Measure-Object -Maximum).Maximum
    Write-Host ("往返均值 {0:F0} ms（最小 {1:F0} / 最大 {2:F0}，n={3}）" -f $avg, $min, $max, $lat.Count) -ForegroundColor Cyan
    Write-Host '说明：脚本里的 400 ms 轮间隔是人为等待，不计入上面的单轮往返。' -ForegroundColor DarkGray
}

$sp.Close()
exit 0
