# Extract the packaged zip to a temp folder, start the app for a few seconds, then stop it.
$ErrorActionPreference = 'Continue'
$zip = Get-ChildItem 'G:\WTG\Code\CameraEmulator\dist' -Filter 'CameraEmulator-*.zip' |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $zip) { 'zip missing'; exit 1 }
$target = Join-Path $env:TEMP 'CameraEmulator-smoke'
if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
Expand-Archive -LiteralPath $zip.FullName -DestinationPath $target -Force
$exe = Join-Path $target 'CameraEmulator.exe'
if (-not (Test-Path -LiteralPath $exe)) { 'exe missing in zip'; exit 1 }
$process = Start-Process -FilePath $exe -WorkingDirectory $target -PassThru
Start-Sleep -Seconds 5
$alive = -not $process.HasExited
"zip=$($zip.Name) sizeMB=$([math]::Round($zip.Length/1MB,1)) alive=$alive" + $(if ($alive) { '' } else { ' exitCode=' + $process.ExitCode })
if ($alive) { $process.Kill(); Start-Sleep -Milliseconds 500 }
Remove-Item -LiteralPath $target -Recurse -Force
