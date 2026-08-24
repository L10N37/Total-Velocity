# Total Velocity Xbox 360 formatter

Total Velocity includes a deliberately guarded formatter for standard Xbox 360 internal-drive layouts up to 2 TB. It can erase completely RAW disks, disposable MBR/GPT layouts, and existing or partial XTAF metadata. The formatter was introduced in 0.2.1 Alpha and remains part of 0.3.0 Alpha.

It does **not** create or clone a Microsoft-signed security sector. Formatting an arbitrary disk with this tool does not make it compatible with an unmodified retail console. Use it only for RGH/JTAG consoles and never select a disk containing wanted data.

## Hardware validation

The formatter has completed a physical-disk test on a completely RAW 1 TB WDC SATA SSD connected through a USB NGFF/SATA adapter. It wrote and verified the layout, then Total Velocity detected only the expected `Content` and `System Partition` XTAF volumes.

During the subsequent content transfer, write throughput remained sustained when the workload reached large numbers of small files. The former free-cluster allocation path had reduced observed speed by roughly half in those sections.

This remains alpha software. The tested result does not remove the need to verify each newly formatted disk in the intended console before trusting it with important data.

## Eligible disks

A disk is eligible only when every check passes:

- Capacity is between 8 GiB and the standard 512-byte-sector 2 TB ceiling.
- Logical sector size is exactly 512 bytes. A 512e disk with 4 KiB physical sectors is accepted; a native 4Kn disk is refused.
- The device is not write-protected.
- The device is not reported as Virtual, File-backed Virtual, or Storage Spaces.
- The disk does not contain the running Windows installation.
- The partition table does not contain an active MBR partition, EFI System Partition, or platform-required GPT partition.
- For a partitioned disk, Total Velocity must be able to identify the running Windows system disk reliably.

Eligible MBR/GPT volumes are locked and dismounted before their partition layout is removed. Existing and partial XTAF layouts may be deliberately reformatted. The tool never automatically selects a disk.

Immediately before its first destructive write, Total Velocity re-queries the selected `PHYSICALDRIVE` and requires its disk number, model, serial when reported, capacity, sector sizes, partition state, system-disk safety state, and existing XTAF signature count to match the confirmed values.

## Before formatting

Confirm the target from an Administrator PowerShell window:

```powershell
Get-Disk | Sort-Object Number | Select-Object `
  Number,FriendlyName,SerialNumber,
  @{Name='SizeGB';Expression={[math]::Round($_.Size/1GB,2)}},
  PartitionStyle,NumberOfPartitions,BusType |
  Format-Table -AutoSize
```

The disk may be completely RAW, an ordinary disposable MBR/GPT disk, or an existing Total Velocity/XTAF test disk. Total Velocity performs the destructive erase itself; Windows Disk Management does not need to initialize it first.

An M.2 SATA drive in a selectable adapter requires **NGFF/SATA** mode. `mSATA` is a different electrical interface. The adapter mode does not change the on-disk Xbox format.

## Format procedure

1. Build and launch `Total-Velocity.exe` using [BUILD_AND_TEST.md](BUILD_AND_TEST.md).
2. Accept UAC elevation and open **Device Viewer → Erase / Format Drive**.
3. Select only the row whose model, serial, capacity, and disk number all match the disposable target.
4. Read the proposed fixed-offset layout and both destructive warnings.
5. Type the exact confirmation displayed by the dialog, such as `ERASE PHYSICALDRIVE5`.
6. Do not disconnect the drive, close Total Velocity, suspend Windows, or power off the adapter while metadata is being written and verified.

The operation quick-formats two FATXplorer-style user-visible XTAF volumes using 16 KiB clusters:

- `Content` (Hdd1)
- `System Partition` (HddX / original Xbox backward-compatibility data)

It clears stale Windows partition signatures and old System Auxiliary/Extended XTAF headers, writes the complete FAT for each created volume, initializes the root directories, flushes the device, and reads critical metadata back for verification. System Auxiliary and System Extended are optional system-update/avatar-data regions and are deliberately left unformatted. Cache areas are not exposed as FATX volumes.

On a 1 TB disk the Content FAT is approximately 232 MiB, so this is not an instant header-only operation. A healthy SSD and USB bridge should normally finish in seconds to a couple of minutes while the progress bar continues moving.

## Expected result

Windows Disk Management and `Get-Disk` may continue to show the drive as RAW with zero Windows partitions. That is expected: Xbox 360 internal drives use fixed byte offsets rather than an MBR or GPT partition table.

After a successful format, Total Velocity should reload the disk and show only:

- `Content`
- `System Partition`

The formatter may display `Existing XTAF volumes: 2/4` after the operation. That is correct: it scans four historically recognized fixed locations, but only the two intended volumes are formatted.

Before copying a large library:

1. Disconnect the drive safely and install it in the RGH/JTAG console.
2. Confirm the console detects the internal hard drive and can create and delete a small item.
3. Reconnect it to Windows and confirm Total Velocity can browse the new item.
4. Run a small PC → Content → PC round trip and compare SHA-256 hashes.
5. Reconnect it to the console and repeat a read/write test.

Stop immediately and retain screenshots and exact error text if the console asks to format the disk, reports it unformatted, shows the wrong capacity, or Total Velocity reports a read-back failure. Do not place important data on the drive until those checks pass.

## Interrupted or failed formatting

If formatting is interrupted, preserve the exact error and confirm the same physical-disk identity before retrying. The formatter permits an explicit retry over partial XTAF metadata, but it does not attempt filesystem repair or preserve existing files.

## Implementation references

- [FATXplorer content-transfer guide](https://fatxplorer.eaton-works.com/content-transfer-tutorial/)
- [Free60 FATX filesystem and Xbox 360 fixed offsets](https://free60.org/System-Software/Systems/FATX/)
- [patatetom/xtaf Xbox 360 big-endian XTAF parser](https://github.com/patatetom/xtaf)
- [mborgerson/fatx generic FATX formatter](https://github.com/mborgerson/fatx)

The standard Xbox 360 partition map is not copied from the Original Xbox formatter. Total Velocity uses its existing Xbox 360 offsets, emits big-endian `XTAF` metadata, and performs its own Windows disk-identity and read-back checks.
