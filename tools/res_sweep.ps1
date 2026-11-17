param(
    [int]$Seconds = 8,
    [string]$ProbePath = 'G:\WTG\Code\CameraEmulator\.build\windows-release\inomv_sdk_probe.exe',
    [string]$BmpDir = 'G:\WTG\Code\CameraEmulator\.build\sweep-bmp',
    [string]$Tag = 'default',
    [int]$MaxCases = 99
)
# Resolution sweep: run the INOMV probe for each geometry in Mono8 and RGB8 and print a table.
$ErrorActionPreference = 'Stop'
$root = 'G:\WTG\Code\CameraEmulator'
$jobs = Join-Path $root '.build\probe-jobs'
New-Item -ItemType Directory -Force -Path $jobs, $BmpDir | Out-Null

$cases = @(
    @{ Name = '30W';   W = 640;  H = 480 },
    @{ Name = '50W';   W = 800;  H = 600 },
    @{ Name = '100W';  W = 1024; H = 1024 },
    @{ Name = '150W';  W = 1440; H = 1080 },
    @{ Name = '200W';  W = 1600; H = 1200 },
    @{ Name = '300W';  W = 2048; H = 1536 },
    @{ Name = '500W';  W = 2592; H = 1944 },
    @{ Name = '1200W'; W = 4000; H = 3000 },
    @{ Name = '2000W'; W = 5000; H = 4000 },
    @{ Name = '2500W'; W = 5000; H = 5000 }
)

function Wait-TaskIdle {
    for ($i = 0; $i -lt 120; $i++) {
        if ((Get-ScheduledTask -TaskName 'CameraEmulatorProbe').State -ne 'Running') { break }
        Start-Sleep -Milliseconds 500
    }
    # A leftover Wintun adapter with the same IP would steal traffic; wait until it is gone.
    for ($i = 0; $i -lt 60; $i++) {
        $left = @(Get-NetAdapter -IncludeHidden -ErrorAction SilentlyContinue |
            Where-Object { $_.InterfaceDescription -like '*CameraEmulator*' -or $_.Name -like 'CameraEmulator-*' })
        if ($left.Count -eq 0) { return $true }
        Start-Sleep -Milliseconds 500
    }
    return $false
}

function Invoke-Probe {
    param([string]$Image, [string]$Format, [int]$Seconds)
    $fps = ''
    $frames = ''
    for ($attempt = 1; $attempt -le 3; $attempt++) {
        # Serialize: never trigger while a previous run is still shutting down.
        if (-not (Wait-TaskIdle)) { Start-Sleep -Seconds 2 }
        $id = 'job-' + [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds() + '-' + (Get-Random -Maximum 100000)
        $jobFile = Join-Path $jobs ($id + '.job')
        $resultFile = Join-Path $jobs ($id + '.result')
        $doneFile = Join-Path $jobs ($id + '.done')
        $lines = @(
            ('IMAGE=' + $Image),
            ('SECONDS=' + [string]$Seconds),
            'FPS=240',
            'WARMUP_SECONDS=6',
            'FRAME_TIMEOUT_MS=30000',
            ('FORMAT=' + $Format),
            ('PROBE=' + $ProbePath)
        )
        if ($Format -eq 'RGB8') { $lines += 'BUFFERS=4' }
        $lines | Set-Content -LiteralPath $jobFile -Encoding UTF8
        Start-ScheduledTask -TaskName 'CameraEmulatorProbe'
        $deadline = (Get-Date).AddSeconds(180)
        while (-not (Test-Path -LiteralPath $doneFile)) {
            if ((Get-Date) -gt $deadline) { break }
            Start-Sleep -Milliseconds 400
        }
        $text = ''
        if (Test-Path -LiteralPath $resultFile) { $text = Get-Content -LiteralPath $resultFile -Encoding UTF8 -Raw }
        if ($text -match 'probe-summary frames=(\d+) incomplete=(\d+) seconds=([\d\.]+) fps=([\d\.]+)') {
            $frames = $matches[1]; $fps = $matches[4]
            Remove-Item -LiteralPath $jobFile, $resultFile, $doneFile -Force -ErrorAction SilentlyContinue
            break
        }
        Remove-Item -LiteralPath $jobFile, $resultFile, $doneFile -Force -ErrorAction SilentlyContinue
        if ($attempt -lt 3) {
            Write-Host ('DEBUG retry ' + $attempt + ': ' + ($text -replace "`r?`n", ' | '))
            Start-Sleep -Seconds 2
        } else {
            Write-Host ('DEBUG fail: ' + ($text -replace "`r?`n", ' | '))
        }
    }
    Start-Sleep -Seconds 1
    [pscustomobject]@{ Frames = $frames; Fps = $fps }
}

"tag=$Tag probe=$ProbePath seconds=$Seconds"
'{0,-7} {1,-11} {2,-6} {3,-8} {4,-8} {5,-8} {6,-8}' -f 'case', 'geometry', 'format', 'frameMiB', 'fps', 'MiBps', 'frames'
foreach ($case in ($cases | Select-Object -First $MaxCases)) {
    $bmp = Join-Path $BmpDir ("{0}x{1}.bmp" -f $case.W, $case.H)
    if (-not (Test-Path -LiteralPath $bmp)) {
        powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\make_test_bmp.ps1') -Path $bmp -Width $case.W -Height $case.H | Out-Null
    }
    foreach ($format in @('MONO8', 'RGB8')) {
        $result = Invoke-Probe -Image $bmp -Format $format -Seconds $Seconds
        $bpp = if ($format -eq 'RGB8') { 3 } else { 1 }
        $miB = [math]::Round(($case.W * $case.H * $bpp) / 1MB, 2)
        $mibps = ''
        if ($result.Fps -ne '') { $mibps = [math]::Round([double]$result.Fps * $miB, 0) }
        '{0,-7} {1,-11} {2,-6} {3,-8} {4,-8} {5,-8} {6,-8}' -f $case.Name, ("{0}x{1}" -f $case.W, $case.H), $format, $miB, $(if ($result.Fps) { $result.Fps } else { 'FAIL' }), $mibps, $result.Frames
    }
}
