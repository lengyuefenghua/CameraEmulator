# Diagnose leftover CameraEmulator virtual adapters (read-only).
$ErrorActionPreference = 'Continue'
"--- Get-NetAdapter -IncludeHidden:"
@(Get-NetAdapter -IncludeHidden -ErrorAction SilentlyContinue |
    Where-Object { $_.InterfaceDescription -like '*CameraEmulator*' -or $_.Name -like 'CameraEmulator-*' }) |
    ForEach-Object { $_.Name + ' | ' + $_.InterfaceDescription + ' | ' + $_.Status + ' | ' + $_.ifIndex }
"--- Get-PnpDevice (all classes, all presence) matching CameraEmulator:"
@(Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.FriendlyName -like '*CameraEmulator*' }) |
    ForEach-Object { $_.Status + ' | ' + $_.Class + ' | ' + $_.FriendlyName + ' | ' + $_.InstanceId }
"--- registry ROOT\WINTUN:"
$key = 'HKLM:\SYSTEM\CurrentControlSet\Enum\ROOT\WINTUN'
if (Test-Path $key) { (Get-ChildItem $key | Measure-Object).Count.ToString() + ' adapter keys' } else { 'no ROOT\WINTUN key' }
