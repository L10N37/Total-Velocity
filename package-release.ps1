$ErrorActionPreference = "Stop"

$releaseDirectory = Join-Path $PSScriptRoot "Velocity\build\Velocity-Win\release"
$executable = Join-Path $releaseDirectory "Total-Velocity.exe"
$archive = Join-Path $PSScriptRoot "Total-Velocity-v0.2.1-alpha-windows-x64.zip"

if (-not (Test-Path $executable)) {
    throw "Final release build was not found: $executable"
}

Compress-Archive `
    -Path (Join-Path $releaseDirectory "*") `
    -DestinationPath $archive `
    -Force

Write-Host "Created $archive" -ForegroundColor Green
