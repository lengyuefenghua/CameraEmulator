# 普通权限调用：提交一个探针任务给提权执行器，等待结果并打印摘要。
# 用法：.\tools\probe_run.ps1 -Image "G:\path\img.png" -Seconds 10 -Fps 240
param(
    [string]$Image = '',
    [int]$Seconds = 10,
    [int]$Fps = 0,
    [int]$ForcePacketSize = 0,
    [int]$SetPacket = 0,
    [int]$FrameTimeoutMs = 0,
    [int]$PacketDelay = 0,
    [int]$Buffers = 0,
    [string]$Format = '',
    [string]$Script = '',
    [string]$ProbePath = '',
    [int]$TimeoutSeconds = 300
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$jobs = Join-Path $root '.build\probe-jobs'
New-Item -ItemType Directory -Force -Path $jobs | Out-Null

$id = 'job-' + [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
$jobFile = Join-Path $jobs ($id + '.job')
$resultFile = Join-Path $jobs ($id + '.result')
$doneFile = Join-Path $jobs ($id + '.done')

$lines = @()
if ($Script) {
    $lines += 'SCRIPT=' + $Script
} else {
    if ($Image) { $lines += 'IMAGE=' + $Image }
    $lines += 'SECONDS=' + $Seconds
    if ($Fps -gt 0) { $lines += 'FPS=' + $Fps }
    if ($ForcePacketSize -gt 0) { $lines += 'FORCE_PACKET_SIZE=' + $ForcePacketSize }
    if ($SetPacket -gt 0) { $lines += 'SET_PACKET=' + $SetPacket }
    if ($FrameTimeoutMs -gt 0) { $lines += 'FRAME_TIMEOUT_MS=' + $FrameTimeoutMs }
    if ($PacketDelay -gt 0) { $lines += 'PACKET_DELAY=' + $PacketDelay }
    if ($Buffers -gt 0) { $lines += 'BUFFERS=' + $Buffers }
    if ($Format) { $lines += 'FORMAT=' + $Format }
    if ($ProbePath) { $lines += 'PROBE=' + $ProbePath }
}
$lines | Set-Content -LiteralPath $jobFile -Encoding UTF8

Start-ScheduledTask -TaskName 'CameraEmulatorProbe'
$deadline = (Get-Date).AddSeconds($TimeoutSeconds)
while (-not (Test-Path -LiteralPath $doneFile)) {
    if ((Get-Date) -gt $deadline) { throw "probe job timeout: $id" }
    Start-Sleep -Milliseconds 500
    if (-not (Test-Path -LiteralPath $resultFile)) {
        if ((Get-ScheduledTask -TaskName 'CameraEmulatorProbe').State -ne 'Running') {
            Start-ScheduledTask -TaskName 'CameraEmulatorProbe'
        }
    }
}

Get-Content -LiteralPath $resultFile -Encoding UTF8 | Select-Object -First 1
if ($Script) {
    Get-Content -LiteralPath $resultFile -Encoding UTF8 | Select-Object -Skip 1
} else {
    Get-Content -LiteralPath $resultFile -Encoding UTF8 | Select-String -Pattern 'probe-summary|camera start failed|runner-error|frame-rate=|fps-override=|client-set-packet|packet-size-force|stream-info' | ForEach-Object { $_.Line.Trim() }
}
Remove-Item -LiteralPath $jobFile, $resultFile, $doneFile -Force -ErrorAction SilentlyContinue
