# Total Velocity
**V1.0.0 RC3 · Developed by VajskiDs Consoles**

The Donate tab opens PayPal in your browser for optional AUD donations to **foxea88@gmail.com**. Total Velocity retains the original Velocity credits and licence.

## New in 1.0.0 RC3

- FATX replacements update the modified time in the verified directory write. The Xbox pane displays the two-second FATX time correctly.
- Xbox transfers use copy-only drag-and-drop. Overwrite prompts name the destination and default to Cancel.
- Check the source size again after the overwrite prompt. A reported PC file truncation has not been reproduced. Keep backups of important files.

## New in 1.0.0 RC2

- Fix PC-to-FATX transfers of Unicode and read-only source files, including accented names shortened by the FATX preview. The source is opened with its original UTF-8 filesystem path, not the Xbox name.
- New uploads now use verified cluster writes and a verified directory commit, just like replacements. A failed new upload may leave a zero-length destination placeholder; retry with Replace.
- Transfer failures identify both the original source and the destination. Planned destination sizes are checked even when optional SHA-256 verification is disabled.
- The filename planner preserves longer extensions where possible. Destination collision suffixes and descriptor rewrites remain destination-only.
- Regression tests use disposable disk images and accented, read-only source paths. Back up physical drives before updating.

## Working with the V1 candidate

Use disposable images or backed-up test disks for evaluation. The Windows candidate workflow builds a portable ZIP, runs disk image and update tests, and uploads a build artifact. RC3 is published only after these checks pass.

- Use Ctrl+T and Ctrl+W for tabs, Ctrl+F to filter a pane, Alt+F7 to search recursively and the star to save a location. Tab changes panes. Space marks and measures a folder. Insert marks without scanning. Right-click column headings to choose columns.
- F3 previews text or binary files. F4 edits UTF-8 text up to 1 MiB and saves a local backup before changing Xbox files. F5 copies across panes. F6 moves within a filesystem. F7 creates a folder and F8 deletes. Ctrl+M previews a batch rename. Ctrl+C and Ctrl+V copy between panes. Ctrl+X and Ctrl+V move within a filesystem.
- PC to Xbox copies preview FATX name changes and rewrite supported GDI, CUE and M3U references in the outgoing data. Include all tracks together. Conversion logs are in the application data folder. Batch Rename is separate and does not rewrite references.
- Use Tools to enable SHA-256 verification. During an upload, add more PC items and drag them into order. Review the next batch after completion. Transfer history can replay the last pending upload into a confirmed destination. Resume skips SHA-256 matches and prompts on differences. A new upload replaces that pending list. The device cursor remains exclusive while transferring.
- Compare checks file names and sizes in the two current folders. It offers one-way copies of missing files. Duplicate candidates need content verification. Save manager mirrors the selected save below the current PC folder and can restore it over an existing save from that same location.
- Xbox transfer copies selected items directly to a second device. It refuses top-level conflicts. Moves within a FATX partition require an available directory record. Avoid interrupting power during writes. A move spans two directory records and is not power-failure atomic.
- Integrity reports allocation and fragmentation without repairing or deleting anything. Unaccounted clusters can include reserved space. Windows health counters depend on the storage driver. On Linux use a smartctl JSON report.


**Total Commander-style file management for Xbox 360 FATX storage.**

![Total Velocity dual-pane storage manager](images/screenshot1.png)

Previous public release: **1.0.0-rc.2**

Total Velocity is a modernized fork of Velocity focused on managing physical Xbox 360 storage. It retains the XboxInternals backend and original Velocity tools while replacing the old Device Viewer workflow with a native Qt 6 dual-pane file manager.

## New in 0.3.3-alpha

- FATX replacements use a separate cluster chain. The app verifies the new data before switching the directory entry and releasing the old clusters. Leave free space for the largest replacement file.
- Existing PC files are replaced only after extraction succeeds. Transfer errors include the relative path.
- Empty removable readers no longer interrupt disk detection on supported devices.
- A replacement protects one file at a time. It cannot recover previously deleted files or guarantee recovery after power loss. Back up save folders before updating an emulator.

## New in 0.3.2-alpha

- Updates replace files in the folder containing the running executable. Each file is verified before restart. If copying fails, the updater attempts to restore the previous files.
- The ZIP contains one enclosing `release` folder for compatibility with older installers. For manual installation copy its **contents** into the app directory.

## New in 0.3.1-alpha

- On Windows, open the workspace first and click **Reload Devices** to scan. Slow Windows device requests can still delay a manual scan.
- A failed physical disk probe now reports the disk number and skips that disk. Failed length queries include both Windows error codes.
- Reopening an existing Windows workspace attempts to bring it forward. Startup and shutdown stages are logged in the app's local data folder.

## New in 0.3.0-alpha

- Commander-style flat directory panes. Double-click a directory to enter it instead of expanding a recursive tree.
- Persistent mark-based transfers: right-click an item to toggle its red transfer mark, use Space/Insert from the keyboard, or retain standard Ctrl/Shift selection when preferred.
- System, Light and Dark appearance modes under **Settings → Appearance**.
- The storage manager opens maximized as the main workspace while the original Velocity tools remain available from the menus.
- Rolling transfer telemetry with bytes per second and files per second.
- Small-file workloads now report FATX-entry activity instead of misleading near-zero speeds and multi-hour ETAs.
- Built-in GitHub release checks at startup and through **Help → Check for Updates**.
- Optional Windows auto-install for matching release ZIPs whose exact size and SHA-256 digest are published by GitHub; unverified assets remain download-only.
- The Windows executable now always requests Administrator access before its first physical-drive scan. Updated builds are also relaunched elevated.

The transfer telemetry is observational only. FATX allocation, write, flush and file-boundary-safe cancellation behaviour are unchanged.

## Formatter and allocator work from 0.2.1-alpha

- Guarded Windows erase-and-format workflow for eligible Xbox 360 RGH/JTAG disks.
- Accepts completely RAW disks, disposable MBR/GPT disks, and existing or partial XTAF layouts.
- Re-checks physical-disk identity and safety state immediately before the first write.
- Blocks the detected Windows system disk, active/EFI/platform-required boot layouts, read-only disks, virtual disks, Storage Spaces, native 4Kn media, disks below 8 GiB, and disks above the standard 2 TB limit.
- Locks and dismounts mounted volumes before removing an eligible Windows partition layout.
- Creates the FATXplorer-style two-volume layout: `Content` (Hdd1) and `System Partition` (HddX).
- Leaves optional System Auxiliary and System Extended regions unformatted and clears stale XTAF headers from them.
- Writes the complete FAT and root directory, flushes the physical disk, and reads critical metadata back for verification.
- Dedicated formatter worker thread with stage and byte progress.
- Exact disk identity display, multiple destructive warnings, and typed `ERASE PHYSICALDRIVE#` confirmation.
- Account-free MSYS2 release build now produces `Total-Velocity.exe` and deploys its recursive runtime DLL dependencies.
- Editable Xbox FATX drive name with refresh persistence.

The formatter was hardware-tested on a completely RAW 1 TB WDC SATA SSD through a USB NGFF/SATA adapter. It completed successfully and Total Velocity detected only the expected `Content` and `System Partition` XTAF volumes afterward. During the subsequent content transfer, throughput remained sustained through dense runs of small files; the former allocation path had reduced observed write speed by roughly half in those sections. See [FORMATTER.md](FORMATTER.md) before using it.

## Storage manager foundation from 0.1.0-alpha

- Dual-pane PC and Xbox 360 file manager inspired by Total Commander.
- Ctrl/Shift multi-selection and Ctrl+A.
- Recursive multi-file and multi-folder transfers in both directions.
- Copy buttons, F5, drag and drop, and context-menu operations.
- Back, Forward, Up, editable paths, Refresh and sortable columns.
- New Folder, Rename and Delete on both panes, plus FATX Properties.
- Threaded transfer queue with current-file and overall progress.
- Transferred bytes, speed and ETA reporting.
- Pause and file-boundary-safe Cancel.
- Replace, Replace All, Skip, Skip All and Cancel conflict handling.
- Empty-directory and zero-byte-file support.
- Administrator-elevated Windows raw-disk access.
- Protection against copying `launch.ini` to System Partition/HddX.
- Compact FATX free-cluster tracking suitable for large drives.
- Correct cluster release when files are deleted or truncated.
- Sustained large-drive write throughput during high-count small-file workloads, avoiding the pronounced slowdown seen with the former free-cluster allocation path.
- Account-free Windows builds using MSYS2 UCRT64, Qt 6, MinGW and Botan 3.
- Fixed the legacy `MultiFileIO`/`SvodMultiFileIO` include-guard collision exposed by modern compilers.

## Existing Velocity features retained

The original package, profile and Xbox file-format tools remain available. Total Velocity continues to use XboxInternals for FATX, STFS, XDBF, YTGR, SVOD, GDFX and Xbox-specific cryptography.

This release modernizes storage management without replacing the existing parsers and Xbox file-format tools.

## Important safety notes

- `launch.ini` belongs at `Drive:\Content\` (Hdd1), not `System Partition` (HddX).
- Formatting permanently erases the selected physical disk. Verify its model, serial, capacity and disk number before confirming.
- The formatter is restricted to Xbox 360 RGH/JTAG use, 512-byte logical sectors and the standard layout up to 2 TB. It does not create a Microsoft-signed security sector and cannot turn an arbitrary disk into a retail-console drive.
- Total Velocity 0.3.3 Alpha is intended for Xbox 360 storage only. It does not format Original Xbox disks.
- Successfully tested with a FATXplorer-formatted 2 TB internal SSD using a complete 43,615-file / approximately 135.9 GB transfer.
- The new two-volume formatter was tested on a completely RAW 1 TB physical SSD.
- Xbox 360 XL drives larger than 2 TB remain experimental and unverified.
- FATX files must be smaller than 4 GiB.
- FATX file and folder names are limited to 42 characters.
- Begin with disposable test data before transferring an important drive.

See [BUILD_AND_TEST.md](BUILD_AND_TEST.md) for the account-free Windows build and staged hardware-testing procedure.

See [VELOCITY_STORAGE_MANAGER.md](VELOCITY_STORAGE_MANAGER.md) for implementation details and current limitations.

## Release naming

- Application: **Total Velocity**
- Repository: **Total-Velocity**
- Version: **1.0.0-rc.3**
- Git tag: **v1.0.0-rc.3**
- Release title: **Total Velocity 1.0.0 RC3**
- Windows package: **Total-Velocity-v1.0.0-rc.3-windows-x64.zip**

---

# Original Velocity README

The original project README is preserved below for history, attribution and licensing context.

About
-----
Developed mainly by Stevie Hetelekides(Hetelek) and Adam Spindler(Experiment5X). For a full list of the contributors of Velocity, view the [contributors graph](https://github.com/hetelek/Velocity/graphs/contributors).

Velocity is a cross-platform application built using the Qt framework, that allows you to browse and edit Xbox 360 files. Velocity's backend is handled by the XboxInternals library, which currently supports the following Xbox file formats:

- Xbox-specific cryptography
- XDBF
- YTGR
- FATX
- STFS
- Xbox disc formats
  - SVOD
  - GDFX

Other individual files specific to the Xbox 360 are supported, including the Account file and other minor ones.

Licensing Information
---------------------
Velocity is licensed and distributed under the GNU General Public License (v3).

Velocity is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

If no copy of the GNU General Public License was recieved with this program (FILE: COPYING), it is available at <http://www.gnu.org/licenses/>.

