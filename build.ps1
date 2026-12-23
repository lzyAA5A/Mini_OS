param([string]$target = "")
# Mini_OS 构建/烧录脚本（本机沙箱可用配置）
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$env:PLATFORMIO_CORE_DIR = "F:\1231\.piohome"
New-Item -ItemType Directory -Force -Path "F:\1231\.tmpbuild" | Out-Null
$env:TEMP = "F:\1231\.tmpbuild"
$env:TMP = "F:\1231\.tmpbuild"
$pio = "F:\1231\.pio-venv\Scripts\platformio.exe"
if (-not (Test-Path $pio)) { $pio = "pio" }
$log = Join-Path $root "build.log"
$args2 = @("run", "-d", $root)
if ($target -ne "") { $args2 += @("-t", $target); $log = Join-Path $root "upload.log" }
$out = & $pio @args2 2>&1
$out | Out-File -FilePath $log -Encoding utf8
$out | Select-Object -Last 15
$code = $LASTEXITCODE
if ($code -ne 0) { Write-Host "FAILED (exit $code), see $log"; exit $code }
Write-Host "OK, log: $log"
