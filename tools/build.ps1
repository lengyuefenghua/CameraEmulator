param(
    [Parameter(Position = 0)]
    [ValidateSet('configure', 'build', 'test', 'xml-test', 'package', 'run')]
    [string]$Action = 'build',
    [Parameter(Position = 1)]
    [string]$Filter = ''
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
# Local defaults; CI overrides these through environment variables.
$cmake = if ($env:CAMERA_CMAKE) { $env:CAMERA_CMAKE } else { 'G:\QT\Tools\CMake_64\bin\cmake.exe' }
$ninja = if ($env:CAMERA_NINJA) { $env:CAMERA_NINJA } else { 'G:\QT\Tools\Ninja\ninja.exe' }
$vsVars = if ($env:CAMERA_VCVARS -eq 'none') { $null } elseif ($env:CAMERA_VCVARS) { $env:CAMERA_VCVARS } else {
    @(
        'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat',
        'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat',
        'C:\Program Files\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat'
    ) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
$vcvarsArgs = ' x64' + $(if ($env:CAMERA_VCVARS_VER -eq 'auto') { '' } elseif ($env:CAMERA_VCVARS_VER) { ' -vcvars_ver=' + $env:CAMERA_VCVARS_VER } else { ' -vcvars_ver=14.44' })
$python = @(
    'C:\Users\wtg\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe',
    'C:\Program Files\Python312\python.exe'
) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
$qtRoot = if ($env:CAMERA_QT_ROOT) { $env:CAMERA_QT_ROOT } else { 'G:\QT\6.8.3\msvc2022_64' }
$qtBin = Join-Path $qtRoot 'bin'
$msvcRedist = if ($env:CAMERA_MSVC_REDIST) { $env:CAMERA_MSVC_REDIST } else {
    @(
        'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Redist\MSVC\14.44.35112\x64\Microsoft.VC143.CRT',
        'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Redist\MSVC\14.44.35112\x64\Microsoft.VC143.CRT'
    ) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
$packageDir = Join-Path $repo 'dist\camera_emulator'
$exeName = 'CameraEmulator.exe'
$buildDir = Join-Path $repo '.build\windows-debug'
$releaseDir = Join-Path $repo '.build\windows-release'
$cameraExe = Join-Path $buildDir $exeName
$runPath = if (Test-Path -LiteralPath (Join-Path $packageDir $exeName)) { Join-Path $packageDir $exeName } else { $cameraExe }
$releaseExe = Join-Path $releaseDir $exeName
$appDataDir = Join-Path $env:LOCALAPPDATA 'CameraEmulator'
$logDir = Join-Path $appDataDir 'logs'
$runLogDir = Join-Path $repo '.build\runtime-logs'

foreach ($tool in @($cmake, $ninja)) {
    if ($tool -like '*\*' -or $tool -like '*/*') {
        if (-not (Test-Path -LiteralPath $tool)) { throw "Required build tool not found: $tool" }
    } elseif (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        throw "Required build tool not found on PATH: $tool"
    }
}
if ($vsVars -and -not (Test-Path -LiteralPath $vsVars)) { throw "Required vcvars not found: $vsVars" }

if ($Action -eq 'run') {
    $resolvedRunPath = [System.IO.Path]::GetFullPath($runPath)
    $resolvedPackageExe = [System.IO.Path]::GetFullPath((Join-Path $packageDir $exeName))
    if ($resolvedRunPath -eq $resolvedPackageExe) { $env:CAMERA_LOG_DIR = $runLogDir }
    $env:PATH = $qtBin + ';' + $env:PATH
    $process = Start-Process -FilePath $resolvedRunPath -WorkingDirectory (Split-Path -Parent $resolvedRunPath) -Environment @{ CAMERA_LOG_DIR = $runLogDir; PATH = $qtBin + ';' + $env:PATH } -PassThru
    Write-Output ('Started ' + $exeName + ' PID=' + $process.Id)
    exit 0
}

$cmakeCommand = switch ($Action) {
    'configure' { '"' + $cmake + '" --preset windows-debug -DCMAKE_PREFIX_PATH="' + $qtRoot + '"' }
    'build' { '"' + $cmake + '" --build --preset windows-debug' }
    'test' {
        if ($Filter) { '"' + $cmake + '" --build --preset windows-debug --target camera_tests && "' + (Join-Path $repo '.build\windows-debug\camera_tests.exe') + '" "[' + $Filter + ']"' }
        else { '"' + $cmake + '" --build --preset windows-debug && "' + $cmake + '" --build ' + '"' + (Join-Path $repo '.build\windows-debug') + '" --target test' }
    }
    'xml-test' { '"' + $cmake + '" --build --preset windows-debug --target camera_xml_dump && "' + (Join-Path $repo '.build\windows-debug\camera_xml_dump.exe') + '" "' + (Join-Path $repo '.build\windows-debug\generated-camera.xml') + '" && "' + $python + '" "' + (Join-Path $repo 'tools\validate_xml.py') + '" "' + (Join-Path $repo '.build\windows-debug\generated-camera.xml') + '" --schema "' + (Join-Path $repo 'tests\fixtures\genicam\GenApiSchema_Version_1_1.xsd') + '" --contract "' + (Join-Path $repo 'tests\fixtures\xml_contract.json') + '"' }
    'package' {
        $steps = @(
            ('"' + $cmake + '" --preset windows-release -DCMAKE_PREFIX_PATH="' + $qtRoot + '"'),
            ('"' + $cmake + '" --build --preset windows-release --target clean'),
            ('"' + $cmake + '" --build --preset windows-release --target camera_emulator'),
            ('"' + $cmake + '" -E make_directory "' + $packageDir + '"'),
            ('"' + $cmake + '" -E copy_if_different "' + $releaseExe + '" "' + $packageDir + '\' + $exeName + '"'),
            ('"' + $cmake + '" -E make_directory "' + $packageDir + '\cameras"'),
            ('"' + $cmake + '" -E copy_if_different "' + (Join-Path $repo 'wintun\bin\amd64\wintun.dll') + '" "' + $packageDir + '\wintun.dll"')
        )
        if ($msvcRedist) { $steps += ('"' + $cmake + '" -E copy_directory "' + $msvcRedist + '" "' + $packageDir + '"') }
        $steps += ('"' + (Join-Path $qtBin 'windeployqt.exe') + '" --release --no-translations --dir "' + $packageDir + '" "' + (Join-Path $packageDir $exeName) + '"')
        ($steps -join ' && ')
    }
    'run' { '"' + $runPath + '"' }
}

$env:PATH = $qtBin + ';' + (Split-Path -Parent $ninja) + ';' + (Split-Path -Parent $cmake) + ';' + $env:PATH
if ($Action -eq 'package' -and (Test-Path 'C:\Program Files (x86)\Common Files\MVS\Runtime\Win64_x64')) {
    $env:PATH = 'C:\Program Files (x86)\Common Files\MVS\Runtime\Win64_x64;' + $env:PATH
}
$vcvarsPrefix = if ($vsVars) { 'call "' + $vsVars + '"' + $vcvarsArgs + ' >nul && ' } else { '' }
$cmd = $vcvarsPrefix + $cmakeCommand
Push-Location $repo
try {
    if ($Action -eq 'package') {
        $resolvedPackageDir = [System.IO.Path]::GetFullPath($packageDir)
        $expectedPackageDir = [System.IO.Path]::GetFullPath((Join-Path $repo 'dist\camera_emulator'))
        if ($resolvedPackageDir -ne $expectedPackageDir) { throw "Unexpected package output path: $resolvedPackageDir" }
        if (Test-Path -LiteralPath $resolvedPackageDir) { Remove-Item -LiteralPath $resolvedPackageDir -Recurse -Force }
    }
    & cmd.exe /d /s /c $cmd
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    if ($Action -eq 'package') {
        # Drop Qt modules this Widgets/raster app never loads (no QtNetwork, no SVG, no Quick, no software OpenGL).
        $unused = @(
            'opengl32sw.dll',
            'vc_redist.x64.exe',
            'dxcompiler.dll',
            'dxil.dll',
            'd3dcompiler_47.dll',
            'Qt6Network.dll',
            'Qt6Svg.dll',
            'tls\qschannelbackend.dll',
            'tls\qcertonlybackend.dll',
            'networkinformation\qnetworklistmanager.dll',
            'imageformats\qsvg.dll',
            'imageformats\qjpeg.dll',
            'imageformats\qgif.dll',
            'imageformats\qico.dll',
            'iconengines\qsvgicon.dll',
            'generic\qtuiotouchplugin.dll'
        )
        foreach ($relative in $unused) {
            $target = Join-Path $packageDir $relative
            if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Force }
        }
        $bytes = (Get-ChildItem -LiteralPath $packageDir -Recurse -File | Measure-Object Length -Sum).Sum
        Write-Output ('package size: ' + [math]::Round($bytes / 1MB, 1) + ' MB')

        # Ship a single zip and drop the staging directory so dist only holds the archive.
        $version = (Select-String -Path (Join-Path $repo 'CMakeLists.txt') -Pattern 'project\(CameraEmulator VERSION ([0-9.]+)').Matches[0].Groups[1].Value
        $zipPath = Join-Path (Join-Path $repo 'dist') ('CameraEmulator-' + $version + '-win-x64.zip')
        if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }
        Compress-Archive -Path (Join-Path $packageDir '*') -DestinationPath $zipPath -CompressionLevel Optimal
        Write-Output ('zip: ' + $zipPath + ' ' + [math]::Round((Get-Item -LiteralPath $zipPath).Length / 1MB, 1) + ' MB')
        Remove-Item -LiteralPath $packageDir -Recurse -Force
    }
}
finally {
    Pop-Location
}
