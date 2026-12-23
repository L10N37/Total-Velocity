param(
    [ValidatePattern('^\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?$')]
    [string]$Version = "0.3.4-alpha"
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

# A single enclosing directory makes 0.3.0/0.3.1 resolve the actual
# executable directory before calculating relative paths (8.3 TEMP aliases).
Compress-Archive `
    -LiteralPath $releaseDirectory `
    -DestinationPath $archive `
    -Force

Write-Host "Created $archive" -ForegroundColor Green
Write-Host "SHA-256: $((Get-FileHash $archive -Algorithm SHA256).Hash)" -ForegroundColor Green
