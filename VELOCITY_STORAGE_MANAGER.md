# Total Velocity 0.2.0 Alpha

Total Velocity transforms Velocity's Device Viewer into a dual-pane Xbox 360 storage manager while retaining XboxInternals and the existing FATX parser/writer.

This alpha release is based on Velocity master commit [`cf0b84c`](https://github.com/hetelek/Velocity/commit/cf0b84cc8bbfad09c655476c6a3c762836ce1246) (`build_windows cleanup`).

## Included in Total Velocity 0.2.0 Alpha

- Qt 6 / C++20 desktop UI; no ImGui rewrite.
- PC pane backed by `QFileSystemModel`.
- Xbox pane backed by the existing `FatxDrive` / `FatxFileEntry` structures.
- Device selector plus editable Xbox drive name.
- Back, Forward, Up, editable paths, Refresh, sortable columns, Ctrl/Shift multi-selection, and Ctrl+A.
- PC → FATX and FATX → PC recursive transfers.
- Multiple files and multiple folders in one operation.
- Empty-directory and zero-byte-file support.
- Copy buttons, F5, context menus, and drag/drop between panes.
- New Folder, Rename, Delete, Properties, partition, security/configuration, backup, and restore entry points.
- Dedicated transfer worker thread; the copy loop no longer calls `QApplication::processEvents()`.
- Files, bytes, current item, speed, ETA, current-file progress, and overall progress.
- Pause plus file-boundary-safe Cancel.
- Replace, Replace All, Skip, Skip All, and Cancel overwrite policies.
- Automatic UAC relaunch when raw physical-disk access is unavailable.
- Explicit `Content = Hdd1` and `System Partition = HddX` guidance, plus a hard block against copying `launch.ini` to System Partition.
- Compact free-cluster ranges in place of one `DWORD` per free cluster.
- FATX allocator bookkeeping now returns freed and truncated clusters to the compact range map.
- Windows-only erase-and-format workflow for eligible RAW, disposable MBR/GPT, and existing or partial XTAF disks.
- Physical-disk identity revalidation, Windows system/boot disk protection, mounted-volume locking and dismounting, typed destructive confirmation, progress reporting, and metadata read-back verification.
- Standard two-volume formatter output matching the minimal FATXplorer layout: `Content` (Hdd1) plus `System Partition` (HddX). Optional Auxiliary/Extended regions remain unformatted.

## Large-drive support

Total Velocity 0.1.0 Alpha successfully completed a full 43,615-file / approximately 135.9 GB transfer to a FATXplorer-formatted 2 TB internal SSD.

The 0.2.0 Alpha formatter successfully erased and formatted a completely RAW 1 TB WDC SATA SSD connected through a USB NGFF/SATA adapter. Total Velocity subsequently recognized only the expected `Content` and `System Partition` volumes.

The follow-up content transfer also sustained its write rate when it reached directories containing large numbers of small files. With the former per-cluster allocation path, observed throughput in those sections had fallen by roughly half. This hardware result validates the compact free-range allocator under the workload it was designed to improve.

The backend uses 64-bit raw-disk offsets and is expected to support FATXplorer-formatted Xbox 360 XL internal drives larger than 2 TB, up to the Xbox 360 XL limit of 16 TB. Drives larger than 2 TB have not been tested with Total Velocity and should therefore be considered experimental.

Xbox 360 XL HDD patches and FATXplorer XL formatting are required. Never connect an XL-formatted drive to an unpatched console.

## Planned for later releases

- Original Xbox partition maps, XL formatting larger than 2 TB, filesystem repair and signed retail-drive workflows. Continue using FATXplorer for these cases.
- Creation or cloning of Microsoft-signed retail security sectors.
- An installed privileged raw-disk helper and restricted IPC protocol.
- Crash-resumable transfer journals.
- Optional post-copy hash verification.
- Parallel writes. XboxInternals' raw device object remains single-operation by design.
- Asynchronous backup/restore and recursive delete.

## Current boundaries

- Xbox 360 FATX storage only; Original Xbox disk layouts and locked drives are not supported.
- FATX files must be smaller than 4 GiB.
- FATX file and folder names are limited to 42 characters and must use valid FATX characters.
- The GUI currently relaunches with UAC elevation when raw physical-disk access is unavailable.
- The 0.2.0-alpha formatter is Windows-only, destructive, limited to 512-byte logical sectors and the standard Xbox 360 RGH/JTAG layout up to 2 TB.
- Formatting produces only `Content` and `System Partition`; optional System Auxiliary/Extended update regions and cache areas are not exposed as XTAF volumes.

## Source layout

- `Velocity/deviceviewer.*` — dual-pane UI and selection/navigation operations.
- `Velocity/transferworker.*` — FATX/local copy execution and overwrite coordination.
- `Velocity/transferqueuedialog.*` — progress, pause, cancel, and conflict UI.
- `Velocity/windowselevation.*` — Windows UAC detection and relaunch.
- `XboxInternals/IO/FatxIO.*` — compact range allocation and zero-byte extraction/replacement fixes.
- `XboxInternals/Fatx/FatxDrive.*` — compact free-space scan and zero-byte injection fixes.
- `XboxInternals/Fatx/FatxFormatter.*` — physical-disk safety checks, standard layout creation and read-back verification.
- `Velocity/fatxformatdialog.*` — disk identity review, typed destructive confirmation and threaded format progress.

See [BUILD_AND_TEST.md](BUILD_AND_TEST.md) before connecting or modifying a physical Xbox 360 FATX drive, and [FORMATTER.md](FORMATTER.md) before erasing one.
