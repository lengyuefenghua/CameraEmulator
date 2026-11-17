# 提权任务执行器：由计划任务 CameraEmulatorProbe 以最高权限运行。
# 处理 .build\probe-jobs\*.job（KEY=VALUE）：
#   SCRIPT=<ps1 路径>  执行该脚本并捕获输出
#   否则              执行 INOMV 探针（IMAGE/SECONDS/FPS）
# 结果写到同名 .result，完成后建 .done。只处理本目录任务文件，不监听网络。

$ErrorActionPreference = 'Continue'
$root = 'G:\WTG\Code\CameraEmulator'
$jobs = Join-Path $root '.build\probe-jobs'
$defaultProbe = Join-Path $root '.build\windows-debug\inomv_sdk_probe.exe'
$env:PATH = 'G:\QT\6.8.3\msvc2022_64\bin;C:\Program Files\INOVISION\INOMV\Runtimes\x64;' + $env:PATH
New-Item -ItemType Directory -Force -Path $jobs | Out-Null

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
$elevated = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

Get-ChildItem -LiteralPath $jobs -Filter '*.job' -File | Sort-Object LastWriteTime | ForEach-Object {
    $jobFile = $_.FullName
    $base = Join-Path $jobs ([System.IO.Path]::GetFileNameWithoutExtension($jobFile))
    $header = "runner elevated=$elevated job=$([System.IO.Path]::GetFileName($jobFile))"
    $values = @{}
    foreach ($line in (Get-Content -LiteralPath $jobFile -Encoding UTF8)) {
        $pair = $line.Split('=', 2)
        if ($pair.Count -eq 2) { $values[$pair[0].Trim()] = $pair[1] }
    }

    $output = ''
    if ($values.ContainsKey('SCRIPT')) {
        try {
            $output = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $values['SCRIPT'] 2>&1 | Out-String
        } catch {
            $output = "script-error: $($_.Exception.Message)"
        }
    } else {
        foreach ($name in @('CAMERA_EMULATOR_PROBE_IMAGE','CAMERA_EMULATOR_PROBE_SECONDS','CAMERA_EMULATOR_PROBE_FPS','CAMERA_EMULATOR_PROBE_FORCE_PACKET_SIZE','CAMERA_EMULATOR_PROBE_SET_PACKET','CAMERA_EMULATOR_PROBE_FRAME_TIMEOUT_MS','CAMERA_EMULATOR_PROBE_PACKET_DELAY','CAMERA_EMULATOR_PROBE_BUFFERS','CAMERA_EMULATOR_PROBE_FORMAT','CAMERA_EMULATOR_PROBE_WARMUP_SECONDS')) {
            Remove-Item -LiteralPath ('Env:' + $name) -ErrorAction SilentlyContinue
        }
        if ($values.ContainsKey('IMAGE')) { $env:CAMERA_EMULATOR_PROBE_IMAGE = $values['IMAGE'] }
        if ($values.ContainsKey('SECONDS')) { $env:CAMERA_EMULATOR_PROBE_SECONDS = $values['SECONDS'] }
        if ($values.ContainsKey('FPS')) { $env:CAMERA_EMULATOR_PROBE_FPS = $values['FPS'] }
        if ($values.ContainsKey('FORCE_PACKET_SIZE')) { $env:CAMERA_EMULATOR_PROBE_FORCE_PACKET_SIZE = $values['FORCE_PACKET_SIZE'] }
        if ($values.ContainsKey('SET_PACKET')) { $env:CAMERA_EMULATOR_PROBE_SET_PACKET = $values['SET_PACKET'] }
        if ($values.ContainsKey('FRAME_TIMEOUT_MS')) { $env:CAMERA_EMULATOR_PROBE_FRAME_TIMEOUT_MS = $values['FRAME_TIMEOUT_MS'] }
        if ($values.ContainsKey('PACKET_DELAY')) { $env:CAMERA_EMULATOR_PROBE_PACKET_DELAY = $values['PACKET_DELAY'] }
        if ($values.ContainsKey('BUFFERS')) { $env:CAMERA_EMULATOR_PROBE_BUFFERS = $values['BUFFERS'] }
        if ($values.ContainsKey('FORMAT')) { $env:CAMERA_EMULATOR_PROBE_FORMAT = $values['FORMAT'] }
        if ($values.ContainsKey('WARMUP_SECONDS')) { $env:CAMERA_EMULATOR_PROBE_WARMUP_SECONDS = $values['WARMUP_SECONDS'] }
        $probe = if ($values.ContainsKey('PROBE')) { $values['PROBE'] } else { $defaultProbe }
        try {
            Set-Location (Join-Path $root '.build')
            $output = & $probe 2>&1 | Out-String
        } catch {
            $output = "runner-error: $($_.Exception.Message)"
        }
    }

    ($header + "`r`n" + $output) | Set-Content -LiteralPath "$base.result" -Encoding UTF8
    New-Item -ItemType File -Force -Path "$base.done" | Out-Null
}
