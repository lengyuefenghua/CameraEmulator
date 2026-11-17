# 列出网卡、MTU 与巨帧属性（诊断用，只读）。
Get-NetAdapter -IncludeHidden -ErrorAction SilentlyContinue |
    Select-Object Name, InterfaceDescription, Status, ifIndex, LinkSpeed |
    Format-Table -AutoSize | Out-String -Width 220

Get-NetIPInterface -AddressFamily IPv4 -ErrorAction SilentlyContinue |
    Select-Object ifIndex, InterfaceAlias, NlMtu, ConnectionState |
    Format-Table -AutoSize | Out-String -Width 220

Get-NetAdapter -IncludeHidden -ErrorAction SilentlyContinue | ForEach-Object {
    $adapter = $_
    $props = Get-NetAdapterAdvancedProperty -Name $adapter.Name -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -match 'Jumbo|巨帧' -or $_.RegistryKeyword -match 'Jumbo' }
    foreach ($p in $props) {
        '{0} | {1} = {2} (valid: {3})' -f $adapter.Name, $p.DisplayName, $p.DisplayValue, ($p.ValidDisplayValues -join ',')
    }
}
