# Run from repository root in Windows PowerShell 5.1 after packaging.
$ErrorActionPreference = 'Stop'
$zip = (Resolve-Path '.\Total-Velocity-v0.3.2-alpha-windows-x64.zip').Path
$legacy = (git show v0.3.1-alpha:Velocity/updatemanager.cpp) -join "`n"
$legacy = ($legacy -split 'const QString scriptText = QString\(')[1]
$legacy = ($legacy -split '\.arg\(powershellLiteral')[0]
$legacy = ([regex]::Matches($legacy, '"(.*?)\\r\\n"') | ForEach-Object { $_.Groups[1].Value }) -join "`n"
$current = [IO.File]::ReadAllText((Resolve-Path 'Velocity/updatemanager.cpp').Path)
$current = [regex]::Match($current, '(?s)R"TVPS\((.*?)\)TVPS"').Groups[1].Value
$originalTemp = $env:TEMP
$root = Join-Path $originalTemp ("Test User " + [guid]::NewGuid())
$null = New-Item -Type Directory -Path "$root\alias"
try {
    # The stage string differs in length from the filesystem's normalized FullName.
    $env:TEMP = "$root\alias\.."
    foreach ($kind in 'legacy','current','rollback') {
        $target = "$root\$kind\Total Velocity"
        $null = New-Item -Type Directory -Path $target -Force
        $exe = "$target\Total-Velocity.exe"
        [IO.File]::WriteAllText($exe,'old')
        [IO.File]::WriteAllText("$target\keep.txt",'keep')
        $copy = "$root\$kind.zip"
        Copy-Item -LiteralPath $zip -Destination $copy
        $script = if ($kind -eq 'legacy') { $legacy } else { $current }
        if ($script.Length -lt 500) { throw 'Missing installer script' }
        $script = $script.Replace('%1',"'$copy'").Replace('%2',"'$target'").Replace('%3',"'$exe'").Replace('%4',"'stage-$kind'")
        if ($kind -eq 'legacy') { $script = $script.Replace('%5','0') }
        else { $script = $script.Replace('%5',"'$((Get-FileHash $copy).Hash)'").Replace('%6','0') }
        $script = $script.Replace('Get-Process -Id 0','Get-Process -Id 2147483647')
        $script = $script.Replace('Add-Type -AssemblyName PresentationFramework','throw')
        $file = "$root\$kind.ps1"
        Set-Content -LiteralPath $file -Value $script -Encoding UTF8
        function Start-Process($FilePath,$WorkingDirectory,$Verb) {
            if ($FilePath -ne $exe) { throw 'Wrong relaunch path' }
            if ($kind -ne 'legacy' -and $WorkingDirectory -ne $target) { throw 'Wrong working directory' }
            if ($kind -eq 'rollback') { throw 'Mock launch failure' }
            [IO.File]::WriteAllText("$target\launched.txt",$FilePath)
        }
        try { & $file } catch {
            if ($kind -ne 'rollback' -or $_.Exception.Message -ne 'Mock launch failure') { throw }
        }
        if ([IO.File]::ReadAllText("$target\keep.txt") -ne 'keep') { throw 'Unrelated file changed' }
        if ($kind -eq 'rollback') {
            if ([IO.File]::ReadAllText($exe) -ne 'old' -or (Test-Path "$target\Qt6Core.dll")) { throw 'Rollback failed' }
        } else {
            if (!(Test-Path "$target\launched.txt")) { throw 'No relaunch' }
            foreach ($item in Get-ChildItem 'verify\release' -Recurse -File) {
                $relative = $item.FullName.Substring((Resolve-Path 'verify\release').Path.Length + 1)
                if ((Get-FileHash -LiteralPath $item.FullName).Hash -ne (Get-FileHash -LiteralPath (Join-Path $target $relative)).Hash) { throw "Mismatch $relative" }
            }
            if (@(Get-ChildItem $target -Recurse -Filter Total-Velocity.exe).Count -ne 1) { throw 'Nested executable' }
        }
        Write-Host "PASS $kind"
    }
} finally {
    $env:TEMP = $originalTemp
    Remove-Item -LiteralPath $root -Recurse -Force
}