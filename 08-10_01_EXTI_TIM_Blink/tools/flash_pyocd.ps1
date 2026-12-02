# 用 PyOCD 把 Debug 下的 HEX 烧到板载 CMSIS-DAP（DAPLink）
# 用法（在工程目录下）：
#   powershell -ExecutionPolicy Bypass -File tools\flash_pyocd.ps1
#   powershell -ExecutionPolicy Bypass -File tools\flash_pyocd.ps1 -Install   首次使用先装 pyocd
#   powershell -ExecutionPolicy Bypass -File tools\flash_pyocd.ps1 -Frequency 1M -Verify
param(
    [switch]$Install,
    [string]$Python = 'E:\deepseek\resources\runtime\primary-runtime\dependencies\python\python.exe',
    [string]$Target = 'stm32f407ze',
    [string]$Hex    = "$PSScriptRoot\..\Debug\08-10_01_EXTI_TIM_Blink.hex",
    [string]$Frequency,
    [switch]$Verify
)

$ErrorActionPreference = 'Stop'

function Invoke-Py {
    param([string[]]$PyArgs)
    & $Python @PyArgs
    if ($LASTEXITCODE -ne 0) { throw ("pyocd 退出码 " + $LASTEXITCODE) }
}

if (-not (Test-Path $Python)) { throw "找不到 Python：$Python" }

if ($Install) {
    Write-Host '>>> 安装 / 升级 pyocd（需要联网）' -ForegroundColor Cyan
    Invoke-Py @('-m', 'pip', 'install', '--upgrade', 'pyocd')
}

$has = & $Python -c "import importlib.util as u;print('ok' if u.find_spec('pyocd') else 'no')"
if ($has -ne 'ok') {
    throw '未安装 pyocd：先运行 powershell -ExecutionPolicy Bypass -File tools\flash_pyocd.ps1 -Install'
}

Write-Host ''
Write-Host '>>> 1) 已连接的调试器' -ForegroundColor Cyan
Invoke-Py @('-m', 'pyocd', 'list')

if (-not (Test-Path $Hex)) {
    throw "找不到 HEX：$Hex（先在 CubeIDE/Keil 里 Build 一次）"
}
$hexFull = (Resolve-Path $Hex).Path
$len = (Get-Item $hexFull).Length

Write-Host ''
Write-Host (">>> 2) 烧录 {0}（{1} 字节，目标 {2}）" -f $hexFull, $len, $Target) -ForegroundColor Cyan
$flashArgs = @('-m', 'pyocd', 'flash', '-t', $Target, '--format', 'hex')
if ($Frequency) { $flashArgs += @('-f', $Frequency) }
if ($Verify)    { $flashArgs += '--verify' }
$flashArgs += $hexFull
Invoke-Py $flashArgs

Write-Host ''
Write-Host '>>> 3) 复位运行' -ForegroundColor Cyan
Invoke-Py @('-m', 'pyocd', 'reset', '-t', $Target)

Write-Host ''
Write-Host '完成。预期：L7 常亮，按一次 K1 进入闪烁（当前工程 400 ms 完整周期），再按回常亮。' -ForegroundColor Green
