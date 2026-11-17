param(
    [string]$Path = 'G:\WTG\Code\CameraEmulator\.build\test.bmp',
    [int]$Width = 640,
    [int]$Height = 480
)
# Generate a 24bpp BMP test image with a horizontal gradient (diagnostic only).
$ErrorActionPreference = 'Stop'
$rowBytes = $Width * 3
if ($rowBytes % 4 -ne 0) { throw "width must make rows 4-byte aligned: $Width" }
$imageBytes = [int64]$rowBytes * $Height
$fileSize = 54 + $imageBytes

$row = New-Object byte[] $rowBytes
for ($x = 0; $x -lt $Width; $x++) {
    $value = [byte](($x * 255) / [math]::Max(1, $Width - 1))
    $row[$x * 3] = $value
    $row[$x * 3 + 1] = $value
    $row[$x * 3 + 2] = $value
}

$stream = [System.IO.File]::Create($Path)
try {
    $writer = [System.IO.BinaryWriter]::new($stream)
    $header = New-Object byte[] 54
    $header[0] = 0x42; $header[1] = 0x4D
    [Array]::Copy([BitConverter]::GetBytes([int]$fileSize), 0, $header, 2, 4)
    [Array]::Copy([BitConverter]::GetBytes([int]54), 0, $header, 10, 4)
    [Array]::Copy([BitConverter]::GetBytes([int]40), 0, $header, 14, 4)
    [Array]::Copy([BitConverter]::GetBytes([int]$Width), 0, $header, 18, 4)
    [Array]::Copy([BitConverter]::GetBytes([int]$Height), 0, $header, 22, 4)
    [Array]::Copy([BitConverter]::GetBytes([int16]1), 0, $header, 26, 2)
    [Array]::Copy([BitConverter]::GetBytes([int16]24), 0, $header, 28, 2)
    [Array]::Copy([BitConverter]::GetBytes([int]$imageBytes), 0, $header, 34, 4)
    $writer.Write($header)
    for ($y = 0; $y -lt $Height; $y++) { $writer.Write($row) }
    $writer.Flush()
} finally {
    $stream.Close()
}
"bmp=$Path ${Width}x${Height} bytes=$fileSize"
