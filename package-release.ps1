param(
    [ValidatePattern('^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?$')]
    [string]$Version = "0.3.1-alpha"
)

$ErrorActionPreference = "Stop"

$releaseDirectory = Join-Path $PSScriptRoot "Velocity\build\Velocity-Win\release"
$executable = Join-Path $releaseDirectory "Total-Velocity.exe"
$archive = Join-Path $PSScriptRoot "Total-Velocity-v$Version-windows-x64.zip"

if (-not (Test-Path $executable)) {
    throw "Final release build was not found: $executable"
}

if (Get-Process -Name "Total-Velocity" -ErrorAction SilentlyContinue) {
    throw "Total Velocity is still running. Close it before packaging the release."
}

Compress-Archive `
    -Path (Join-Path $releaseDirectory "*") `
    -DestinationPath $archive `
    -Force

Write-Host "Created $archive" -ForegroundColor Green
Write-Host "SHA-256: $((Get-FileHash $archive -Algorithm SHA256).Hash)" -ForegroundColor Green
