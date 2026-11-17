# Remove leftover CameraEmulator Wintun adapters (diagnostic cleanup).
# Uses PnP device removal, which needs an elevated context.
$ErrorActionPreference = 'Continue'
$devices = @(Get-PnpDevice -Class Net -ErrorAction SilentlyContinue |
    Where-Object { $_.FriendlyName -like 'CameraEmulator-*' -or $_.FriendlyName -like 'CameraEmulator Tunnel*' })
"found=$($devices.Count)"
$removed = 0
foreach ($device in $devices) {
    try {
        Remove-PnpDevice -InstanceId $device.InstanceId -Confirm:$false -ErrorAction Stop
        $removed++
    } catch {
        $result = & pnputil.exe /remove-device $device.InstanceId 2>&1 | Out-String
        if ($LASTEXITCODE -eq 0) { $removed++ } else { "failed $($device.InstanceId): $($_.Exception.Message)" }
    }
}
Start-Sleep -Seconds 2
$left = @(Get-PnpDevice -Class Net -ErrorAction SilentlyContinue |
    Where-Object { $_.FriendlyName -like 'CameraEmulator-*' -or $_.FriendlyName -like 'CameraEmulator Tunnel*' })
"removed=$removed left=$($left.Count)"
