param(
    [string]$Program = "$PSScriptRoot\..\build\windows\Release\roadmap-benchmark.exe",
    [ValidateRange(1, 1000)][int]$Runs = 3
)

$ErrorActionPreference = "Stop"
$platform, $fonts, $rules = $env:QT_QPA_PLATFORM, $env:QT_QPA_FONTDIR, $env:QT_LOGGING_RULES
try {
    $env:QT_QPA_PLATFORM = "offscreen"
    $env:QT_QPA_FONTDIR = "$env:SystemRoot\Fonts"
    $env:QT_LOGGING_RULES = "roadmap.*=false"
    foreach ($iteration in 1..$Runs) {
        foreach ($sample in "daily", "graph", "large", "deep", "history") {
            $line = & $Program $sample
            if ($LASTEXITCODE) { throw "$sample failed" }
            $row = $line | ConvertFrom-Json
            if ($row.sample -ne $sample -or $row.list_rows -ne $row.tasks -or $row.done -ne 1) {
                throw "Unexpected $sample result"
            }
            $line
        }
    }
} finally {
    $env:QT_QPA_PLATFORM, $env:QT_QPA_FONTDIR, $env:QT_LOGGING_RULES = $platform, $fonts, $rules
}
