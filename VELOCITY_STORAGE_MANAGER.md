# Total Velocity 0.1.0 Alpha

Total Velocity transforms Velocity's Device Viewer into a dual-pane Xbox 360 storage manager while retaining XboxInternals and the existing FATX parser/writer.

This alpha release is based on Velocity master commit [`cf0b84c`](https://github.com/hetelek/Velocity/commit/cf0b84cc8bbfad09c655476c6a3c762836ce1246) (`build_windows cleanup`).

## Included in Total Velocity 0.1.0 Alpha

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

## Large-drive support

Total Velocity 0.1.0 Alpha successfully completed a full 43,615-file / approximately 135.9 GB transfer to a FATXplorer-formatted 2 TB internal SSD.

The backend uses 64-bit raw-disk offsets and is expected to support FATXplorer-formatted Xbox 360 XL internal drives larger than 2 TB, up to the Xbox 360 XL limit of 16 TB. Drives larger than 2 TB have not been tested with Total Velocity and should therefore be considered experimental.

Xbox 360 XL HDD patches and FATXplorer XL formatting are required. Never connect an XL-formatted drive to an unpatched console.

## Planned for later releases

- FATX formatting. Continue using FATXplorer for this.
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
- FATX formatting is not included.

## Source layout

- `Velocity/deviceviewer.*` — dual-pane UI and selection/navigation operations.
- `Velocity/transferworker.*` — FATX/local copy execution and overwrite coordination.
- `Velocity/transferqueuedialog.*` — progress, pause, cancel, and conflict UI.
- `Velocity/windowselevation.*` — Windows UAC detection and relaunch.
- `XboxInternals/IO/FatxIO.*` — compact range allocation and zero-byte extraction/replacement fixes.
- `XboxInternals/Fatx/FatxDrive.*` — compact free-space scan and zero-byte injection fixes.

See [BUILD_AND_TEST.md](BUILD_AND_TEST.md) before connecting or modifying a physical Xbox 360 FATX drive.
