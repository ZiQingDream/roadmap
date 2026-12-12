param(
    [string] $QtDir = $env:QTDIR,
    [switch] $Test
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build\windows"
$output = Join-Path $build "Debug"

if (-not $QtDir) {
    $uninstall = "Software\Microsoft\Windows\CurrentVersion\Uninstall\*"
    $installations = Get-ItemProperty "HKCU:\$uninstall", "HKLM:\$uninstall" -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -like "Qt *" -and $_.InstallLocation }
    $kits = foreach ($installation in $installations) {
        Get-ChildItem -Path "$($installation.InstallLocation)\*\msvc*_64" -Directory |
            Where-Object { Test-Path -LiteralPath "$($_.FullName)\bin\windeployqt.exe" }
    }
    $QtDir = $kits | Sort-Object { [version] $_.Parent.Name }, Name -Descending |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $QtDir -or -not (Test-Path -LiteralPath "$QtDir\bin\windeployqt.exe")) {
    throw "Specify a Qt MSVC x64 kit with -QtDir, e.g. C:\Qt\6.8.3\msvc2022_64"
}

Write-Host "Qt kit: $QtDir"
$oldPath = $env:Path
$oldCL = $env:CL
try {
    $env:Path = "$QtDir\bin;$oldPath"
    $env:CL = "/MP8 $oldCL"
    cmake -S $root -B $build -A x64 "-DCMAKE_PREFIX_PATH=$QtDir" -DROADMAP_FETCH_YAML_CPP=ON -DBUILD_TESTING=ON
    if ($LASTEXITCODE) { throw "CMake configuration failed" }
    cmake --build $build --config Debug --parallel
    if ($LASTEXITCODE) { throw "Debug build failed" }

    & "$QtDir\bin\windeployqt.exe" --debug --no-compiler-runtime --no-translations --no-opengl-sw "$output\roadmap-workbench.exe"
    if ($LASTEXITCODE) { throw "Qt deployment failed" }
    Copy-Item -Path "$QtDir\bin\Qt?Testd.dll" -Destination $output
    Copy-Item -LiteralPath "$QtDir\plugins\platforms\qoffscreend.dll" -Destination "$output\platforms"
} finally {
    $env:Path = $oldPath
    $env:CL = $oldCL
}

if ($Test) {
    ctest --test-dir $build -C Debug --output-on-failure
    if ($LASTEXITCODE) { throw "Windows tests failed" }
}
