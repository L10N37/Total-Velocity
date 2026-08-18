# Total Velocity

**Total Commander-style file management for Xbox 360 FATX storage.**

![Total Velocity dual-pane storage manager](images/screenshot1.png)

Current release: **0.1.0-alpha**

Total Velocity is a modernized fork of Velocity focused on managing physical Xbox 360 storage. It retains the XboxInternals backend and original Velocity tools while replacing the old Device Viewer workflow with a native Qt 6 dual-pane file manager.

## What changed in 0.1.0-alpha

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
- Automatic Windows UAC relaunch when raw physical-disk access is unavailable.
- Protection against copying `launch.ini` to System Partition/HddX.
- Compact FATX free-cluster tracking suitable for large drives.
- Correct cluster release when files are deleted or truncated.
- Account-free Windows builds using MSYS2 UCRT64, Qt 6, MinGW and Botan 3.
- Automatic deployment of required Qt, MinGW and MSYS2 runtime DLLs.
- Fixed the legacy `MultiFileIO`/`SvodMultiFileIO` include-guard collision exposed by modern compilers.

## Existing Velocity features retained

The original package, profile and Xbox file-format tools remain available. Total Velocity continues to use XboxInternals for FATX, STFS, XDBF, YTGR, SVOD, GDFX and Xbox-specific cryptography.

This release modernizes storage management without replacing the existing parsers and Xbox file-format tools.

## Important safety notes

- `launch.ini` belongs at `Drive:\Content\` (Hdd1), not `System Partition` (HddX).
- FATX formatting is not included; continue using FATXplorer.
- Total Velocity 0.1.0 Alpha is intended for Xbox 360 storage only.
- Successfully tested with a FATXplorer-formatted 2 TB internal SSD using a complete 43,615-file / approximately 135.9 GB transfer.
- Xbox 360 XL drives larger than 2 TB remain experimental and unverified.
- FATX files must be smaller than 4 GiB.
- FATX file and folder names are limited to 42 characters.
- Begin with disposable test data before transferring an important drive.

See [BUILD_AND_TEST.md](BUILD_AND_TEST.md) for the account-free Windows build and staged hardware-testing procedure.

See [VELOCITY_STORAGE_MANAGER.md](VELOCITY_STORAGE_MANAGER.md) for implementation details and current limitations.

## Release naming

- Application: **Total Velocity**
- Repository: **Total-Velocity**
- Version: **0.1.0-alpha**
- Git tag: **v0.1.0-alpha**
- Release title: **Total Velocity 0.1.0 Alpha**
- Windows package: **Total-Velocity-v0.1.0-alpha-windows-x64.zip**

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
