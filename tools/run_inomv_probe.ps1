# 诊断用：以最高权限运行 INOMV SDK 探针，并把输出写入 .build\inomv-probe.log。
# 由计划任务 CameraEmulatorProbe 调用，避免每次都点 UAC。

$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
$log = Join-Path $root '.build\inomv-probe.log'
$env:PATH = 'G:\QT\6.8.3\msvc2022_64\bin;C:\Program Files\INOVISION\INOMV\Runtimes\x64;' + $env:PATH
Set-Location (Join-Path $root '.build')

"[{0}] probe start" -f (Get-Date -Format o) | Set-Content -LiteralPath $log -Encoding UTF8
& (Join-Path $root '.build\windows-debug\inomv_sdk_probe.exe') *>> $log
$code = $LASTEXITCODE
"[{0}] probe exit={1}" -f (Get-Date -Format o), $code | Add-Content -LiteralPath $log -Encoding UTF8

# 同一提权会话里跑 Wintun 端到端集成测试（原先因防火墙丢 GVSP 而失败）。
$tests = Join-Path $root '.build\windows-debug\camera_tests.exe'
"tests exist: $(Test-Path $tests)" | Add-Content -LiteralPath $log -Encoding UTF8
& $tests "[StreamLoopback],[GvcpAcquisition],[WintunPeer]" --success 2>&1 |
    Out-File -FilePath $log -Append -Encoding utf8
$testCode = $LASTEXITCODE
"[{0}] wintun-tests exit={1}" -f (Get-Date -Format o), $testCode | Add-Content -LiteralPath $log -Encoding UTF8
exit $code
