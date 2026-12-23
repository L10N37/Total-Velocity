# Total Velocity

A dual-pane file manager for Xbox 360 FATX drives. Browse your PC and Xbox drive side by side, transfer files, back up saves and inspect disk usage.

**[Download 1.0.0 RC3 for Windows x64](https://github.com/L10N37/Total-Velocity/releases/download/v1.0.0-rc.3/Total-Velocity-v1.0.0-rc.3-windows-x64.zip)** · [Release notes and older versions](https://github.com/L10N37/Total-Velocity/releases)

![Total Velocity showing the PC and Xbox drive side by side](images/screenshot1.png)

## Quick start

1. Extract the ZIP and run `Total-Velocity.exe` from the `release` folder. Windows requires administrator access to read physical drives.
2. Click **Reload Devices** and check the drive model and capacity before selecting it.
3. Open the destination folder, then select the files in the source pane. Press **F5** or drag them across to copy. Check the destination before confirming an overwrite.

For updates, use **Help → Check for Updates**. To update manually, close Total Velocity and copy the **contents** of the extracted `release` folder into your existing installation folder.

## Xbox drive layout

| Total Velocity | Xbox 360 | Common uses |
| --- | --- | --- |
| `Drive:\Content\` | `Hdd1:\` | Games, apps, emulators and `launch.ini` |
| `Drive:\System Partition\` | `HddX:\` | Original Xbox backwards compatibility files under `Compatibility\` |

## Keyboard shortcuts in RC3

| Action | Shortcut |
| --- | --- |
| Switch panes | Tab |
| Open or close a tab | Ctrl+T / Ctrl+W |
| Filter the current folder or search subfolders | Ctrl+F / Alt+F7 |
| Mark an item and measure folder size | Space |
| Mark an item without scanning | Insert |
| Preview or edit a file | F3 / F4 |
| Copy across panes | F5 |
| Move within the same filesystem | F6 |
| Create a folder or delete selected items | F7 / F8 |
| Preview a batch rename | Ctrl+M |

## Transfers and backups

- FATX names are limited to 42 characters and each file must be smaller than 4 GiB. Review proposed filename changes before copying. Include all tracks with GDI, CUE and M3U files so RC3 can update references in the Xbox copy.
- Enable **SHA-256 verification** under **Tools** to compare file contents. Resume skips matching files and prompts when contents differ.
- Leave enough free space for the largest file being replaced. Total Velocity verifies the replacement before releasing the old file’s space.
- Back up saves and important PC files first. A user reported a shortened PC file during an overwrite. Tests have yet to reproduce it. If a new upload fails, check for a zero-byte destination before retrying.

## Formatting

**Formatting permanently erases the selected disk.** Check its number, model, serial and capacity. Read the [formatting guide](FORMATTER.md) before proceeding.

The Windows formatter supports Xbox 360 RGH/JTAG drives with 512-byte logical sectors up to 2 TB. It cannot prepare retail-console security sectors or format Original Xbox drives. Larger XL drives remain unverified.

## Development and credits

[Build and test](BUILD_AND_TEST.md) · [Storage manager internals](VELOCITY_STORAGE_MANAGER.md) · [RC3 source](https://github.com/L10N37/Total-Velocity/tree/v1.0.0-rc.3)

Total Velocity is developed by **VajskiDs Consoles**. It builds on [Velocity](https://github.com/hetelek/Velocity) by Stevie Hetelekides (Hetelek), Adam Spindler (Experiment5X) and [contributors](https://github.com/hetelek/Velocity/graphs/contributors). The original package and profile tools use XboxInternals for FATX, STFS, XDBF, YTGR, SVOD and GDFX.

The **Donate** tab in RC3 opens PayPal for optional donations in AUD.

Licensed under the [GNU General Public License, version 3 or later](COPYING).
