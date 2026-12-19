# Total Velocity — build and hardware test

Build from a clean checkout. Do not overlay old build or release directories onto the repository, because stale Qt or MinGW DLLs can hide deployment problems.

Raw physical-disk writes can corrupt a drive if interrupted or directed at the wrong device. Keep an independent backup and begin with disposable test data.

## Windows build requirements

- Windows 10 or 11 x64
- MSYS2 installed at `C:\msys64` (no Qt account required)
- MSYS2 UCRT64 packages: GCC, Make, Qt 6 Base, and Botan 3

Install the build environment from PowerShell:

```powershell
winget install --exact --id MSYS2.MSYS2 `
  --accept-package-agreements --accept-source-agreements

$msysBash = "C:\msys64\usr\bin\bash.exe"
& $msysBash -lc "pacman -Syu --noconfirm"
& $msysBash -lc "pacman -Syu --noconfirm"
& $msysBash -lc "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-make mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-libbotan"
```

The second update command completes any upgrade that required the first MSYS2 process to exit. If prompted, close and reopen PowerShell before continuing.

## Build

From PowerShell in the source root:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build_windows.ps1
```

This bypass applies only to the new PowerShell process. Administrator rights and `sudo` are not required for compiling. The completed Windows application itself always requests UAC elevation because it enumerates and writes physical FATX disks.

The script performs a clean release build by default, runs `windeployqt`, scans the executable and plugins with `objdump`, and copies the required MSYS2/MinGW runtime DLLs. The deployable application is written to:

```text
Velocity\build\Velocity-Win\release\Total-Velocity.exe
```

Optional examples:

```powershell
# Reuse existing build directories and use six compiler jobs
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build_windows.ps1 `
  -KeepBuild -Jobs 6
```

## Package a release build

After the release build launches successfully from its output directory:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\package-release.ps1
```

This creates `Total-Velocity-v0.3.2-alpha-windows-x64.zip` at the repository root, prints its SHA-256 hash, and refuses to package while Total Velocity is running. The ZIP is ignored by Git and should be uploaded as a GitHub release asset rather than committed to the repository.

## Hardware test order

Total Velocity includes an erase-and-format workflow for eligible disposable Xbox 360 RGH/JTAG disks. Follow [FORMATTER.md](FORMATTER.md) before using it. Continue using FATXplorer for valuable drives, Original Xbox disks, XL layouts larger than 2 TB, signed retail-drive work, and recovery.

1. Connect a backed-up or disposable FATXplorer-formatted Xbox 360 drive.
2. Launch Total Velocity normally. Windows must request UAC elevation before the application opens, then click **Reload Devices** to start the first scan. Verify the workspace opens before scanning. Close and reopen twice and check that no extra process remains.
3. Confirm the expected physical device, partitions, capacity, and free space before writing anything.
4. Open `Drive:\Content\`. This is Hdd1. Do not put `launch.ini` in `System Partition`; that partition is HddX.
5. Change the editable Xbox drive name, apply it, refresh the device, and confirm the new name persists.
6. On the PC, create a small test tree containing:
   - an empty directory;
   - a zero-byte file;
   - nested directories;
   - several ordinary files.
7. Copy PC → Content using the button, F5, and drag/drop in separate runs.
8. Modify one source file and copy the tree again to exercise Replace, Replace All, Skip, and Skip All.
9. During a dense small-file run, confirm the display changes to files-per-second/FATX-entry activity and suppresses a misleading payload-only ETA. During a larger file, confirm rolling byte speed and ETA return.
10. Exercise Pause and Cancel. Cancel intentionally finishes the current file before stopping.
11. Copy the completed test tree FATX → a new empty PC directory.
12. Compare relative paths and SHA-256 hashes. Set both variables to the directories that directly contain the same test-tree contents:

    ```powershell
    $sourceRoot = (Resolve-Path .\source-test).Path
    $extractedRoot = (Resolve-Path .\extracted-test).Path

    $sourceHashes = Get-ChildItem $sourceRoot -File -Recurse | ForEach-Object {
      [pscustomobject]@{
        Path = $_.FullName.Substring($sourceRoot.Length).TrimStart('\')
        Hash = (Get-FileHash $_.FullName -Algorithm SHA256).Hash
      }
    }
    $extractedHashes = Get-ChildItem $extractedRoot -File -Recurse | ForEach-Object {
      [pscustomobject]@{
        Path = $_.FullName.Substring($extractedRoot.Length).TrimStart('\')
        Hash = (Get-FileHash $_.FullName -Algorithm SHA256).Hash
      }
    }

    Compare-Object $sourceHashes $extractedHashes -Property Path, Hash
    ```

    No output means the file paths and hashes match. Confirm empty directories separately because they have no file hash.

13. Reopen the drive with FATXplorer and confirm the filesystem is healthy.
14. Only then test the intended full data set.
15. After a large transfer, extract a representative sample back to PC and hash-compare it.

The 0.2.1 Alpha hardware run sustained write throughput through dense small-file portions of the transfer. The former allocation path had reduced observed speed by roughly half in those sections. Future allocator changes should repeat this workload as a performance regression test as well as completing the integrity checks above. The 0.3.0 telemetry changes do not alter the FATX write path; they use a bounded rolling sample to distinguish payload throughput from per-file metadata work.

## Update-check and auto-install test

The first release containing the updater must be installed manually. After `v0.3.0-alpha` and its Windows x64 ZIP have been published:

1. Confirm **Help → Check for Updates** reports no newer release from an ordinary 0.3.0-alpha build.
2. Confirm the GitHub release asset exposes an exact size and SHA-256 digest. Total Velocity deliberately refuses to auto-install an asset without both.
3. In a disposable local test build only, temporarily set `APP_VERSION` in `Velocity/Velocity.pro` to an older value, rebuild, and launch normally. Never commit that temporary version change.
4. Check for updates again. Confirm the dialog identifies `v0.3.0-alpha`, offers **Download and Install**, and also retains **Download ZIP**, **View Release**, and **Later**.
5. Select **Download and Install**. Confirm the ZIP downloads, passes size and SHA-256 verification, the app closes, the elevated updater replaces the portable application files, and the packaged 0.3.0-alpha build restarts.
6. Check again and confirm the restarted build reports 0.3.0-alpha as current.
7. Restore `APP_VERSION` to `0.3.0-alpha` and verify the source diff before committing anything further.

Automatic checks run at most once per 24 hours and remain silent on network failure. A manual check always bypasses that interval and reports errors to the user.

## Important current boundaries

- Total Velocity 0.3.2 Alpha supports Xbox 360 FATX storage only, not Original Xbox disk layouts or locked drives.
- FATX files must be smaller than 4 GiB; transfer preflight rejects larger files before copying begins.
- FATX filename rules and the 42-character component limit are checked before PC → FATX transfer.
- Copy transfers are threaded. Device backup/restore and large recursive deletion still use legacy synchronous backend paths.
- Cancel is file-boundary-safe, not an unsafe mid-sector abort.
- A permanent normal-user GUI plus privileged raw-disk helper is a later security milestone. This build always runs elevated through its Windows application manifest.
- The formatter is Windows-only and limited to eligible Xbox 360 RGH/JTAG disks with 512-byte logical sectors up to 2 TB. It can erase RAW, disposable MBR/GPT and existing XTAF layouts, blocks detected boot/system disks, and does not produce a signed retail security sector.
