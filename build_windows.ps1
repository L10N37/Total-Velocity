param(
    [string]$QtBinPath = "C:\msys64\ucrt64\bin",
    [string]$MinGwBinPath = "C:\msys64\ucrt64\bin",
    [string]$BotanRoot = "C:\msys64\ucrt64",
    [ValidateSet("release", "debug")]
    [string]$Configuration = "release",
    [ValidateRange(1, 64)]
    [int]$Jobs = 10,
    [switch]$KeepBuild
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$ScriptRoot = Split-Path -Parent -Path $MyInvocation.MyCommand.Definition

function Resolve-QtTool {
    param(
        [Parameter(Mandatory)]
        [string]$Directory,
        [Parameter(Mandatory)]
        [string[]]$CandidateNames
    )

    foreach ($CandidateName in $CandidateNames) {
        $CandidatePath = Join-Path $Directory $CandidateName
        if (Test-Path $CandidatePath) {
            return $CandidatePath
        }
    }

    return (Join-Path $Directory $CandidateNames[0])
}

$QMake = Resolve-QtTool $QtBinPath @("qmake.exe", "qmake6.exe")
$DeployQt = Resolve-QtTool $QtBinPath @("windeployqt.exe", "windeployqt6.exe")
$Make = Join-Path $MinGwBinPath "mingw32-make.exe"
$ObjDump = Join-Path $MinGwBinPath "objdump.exe"
$MsysRoot = Split-Path -Parent (Split-Path -Parent $MinGwBinPath)
$MsysShell = Join-Path $MsysRoot "usr\bin\sh.exe"
$MsysShellDirectory = Split-Path -Parent $MsysShell
$BotanLibrary = Join-Path $BotanRoot "lib\libbotan-3.a"
$BotanHeaders = Join-Path $BotanRoot "include\botan-3"

foreach ($RequiredPath in @(
    $QMake,
    $DeployQt,
    $Make,
    $ObjDump,
    $MsysShell,
    $BotanLibrary,
    $BotanHeaders
)) {
    if (-not (Test-Path $RequiredPath)) {
        throw "Required build dependency was not found: $RequiredPath"
    }
}

$env:Path = "$QtBinPath;$MinGwBinPath;$MsysShellDirectory;$env:Path"
$env:SHELL = $MsysShell.Replace("\", "/")
$env:MAKESHELL = $env:SHELL
Set-Location $ScriptRoot

if (-not $KeepBuild) {
    foreach ($BuildPath in @(
        "vel_build",
        "Velocity\build",
        "XboxInternals\build"
    )) {
        if (Test-Path $BuildPath) {
            Remove-Item -Recurse -Force $BuildPath
        }
    }
}

$InternalsBuild = Join-Path $ScriptRoot "vel_build\internals"
$VelocityBuild = Join-Path $ScriptRoot "vel_build\velocity"
New-Item -ItemType Directory -Force -Path $InternalsBuild, $VelocityBuild | Out-Null

Push-Location $InternalsBuild
try {
    & $QMake -config $Configuration "..\..\XboxInternals\XboxInternals.pro"
    if ($LASTEXITCODE -ne 0) {
        throw "qmake failed for XboxInternals."
    }

    & $Make "-j$Jobs"
    if ($LASTEXITCODE -ne 0) {
        throw "XboxInternals build failed."
    }
}
finally {
    Pop-Location
}

Push-Location $VelocityBuild
try {
    & $QMake -config $Configuration "..\..\Velocity\Velocity.pro"
    if ($LASTEXITCODE -ne 0) {
        throw "qmake failed for Total Velocity."
    }

    & $Make "-j$Jobs"
    if ($LASTEXITCODE -ne 0) {
        throw "Total Velocity build failed."
    }
}
finally {
    Pop-Location
}

$OutputDirectory = Join-Path $ScriptRoot "Velocity\build\Velocity-Win\$Configuration"
$VelocityExe = Join-Path $OutputDirectory "Total-Velocity.exe"
$LegacyExe = Join-Path $OutputDirectory "Velocity.exe"
$InternalsDll = Join-Path $ScriptRoot "XboxInternals\build\XboxInternals-Win\$Configuration\XboxInternals.dll"

if (-not (Test-Path $VelocityExe)) {
    throw "Total-Velocity.exe was not produced at the expected path: $VelocityExe"
}

if (-not (Test-Path $InternalsDll)) {
    throw "XboxInternals.dll was not produced at the expected path: $InternalsDll"
}

if (Test-Path $LegacyExe) {
    Remove-Item -Force $LegacyExe
}

& $DeployQt $VelocityExe
if ($LASTEXITCODE -ne 0) {
    throw "windeployqt failed."
}

Copy-Item -Force $InternalsDll $OutputDirectory

# windeployqt deploys Qt, but MSYS2 Qt DLLs have additional MinGW/UCRT
# dependencies. Walk every PE import table and copy those dependencies beside
# the executable, recursively, so the release works on a clean Windows system.
$RuntimeRoots = @(
    $QtBinPath,
    $MinGwBinPath,
    (Join-Path $BotanRoot "bin")
) | Select-Object -Unique

$Queue = [System.Collections.Generic.Queue[string]]::new()
$Seen = [System.Collections.Generic.HashSet[string]]::new(
    [System.StringComparer]::OrdinalIgnoreCase
)
$CopiedDlls = [System.Collections.Generic.HashSet[string]]::new(
    [System.StringComparer]::OrdinalIgnoreCase
)

Get-ChildItem $OutputDirectory -Recurse -File |
    Where-Object { $_.Extension -in ".exe", ".dll" } |
    ForEach-Object { $Queue.Enqueue($_.FullName) }

while ($Queue.Count -gt 0) {
    $Binary = $Queue.Dequeue()

    if (-not $Seen.Add($Binary)) {
        continue
    }

    foreach ($Line in (& $ObjDump -p $Binary 2>$null)) {
        if ($Line -notmatch 'DLL Name:\s*(.+?\.dll)\s*$') {
            continue
        }

        $DependencyName = $Matches[1].Trim()
        $Destination = Join-Path $OutputDirectory $DependencyName

        if (Test-Path $Destination) {
            $Queue.Enqueue($Destination)
            continue
        }

        $IsWindowsDll =
            (Test-Path "$env:WINDIR\System32\$DependencyName") -or
            (Test-Path "$env:WINDIR\SysWOW64\$DependencyName") -or
            $DependencyName.StartsWith(
                "api-ms-win-",
                [System.StringComparison]::OrdinalIgnoreCase
            ) -or
            $DependencyName.StartsWith(
                "ext-ms-win-",
                [System.StringComparison]::OrdinalIgnoreCase
            )

        if ($IsWindowsDll) {
            continue
        }

        $Source = $RuntimeRoots |
            ForEach-Object { Join-Path $_ $DependencyName } |
            Where-Object { Test-Path $_ } |
            Select-Object -First 1

        if (-not $Source) {
            throw "Unresolved DLL dependency: $DependencyName required by $(Split-Path $Binary -Leaf)"
        }

        Copy-Item -Force $Source $Destination
        $Queue.Enqueue($Destination)
        [void]$CopiedDlls.Add($DependencyName)
    }
}

Write-Host ""
Write-Host "Total Velocity build completed successfully." -ForegroundColor Green
Write-Host "Deployed $($CopiedDlls.Count) recursive MSYS2/MinGW DLLs." -ForegroundColor Green
Write-Host $VelocityExe
Start-Process explorer.exe $OutputDirectory
