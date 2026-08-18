# Compiling Total Velocity

The supported Windows release build uses MSYS2 UCRT64, Qt 6, MinGW, and Botan 3. It does not require a Qt account or Qt Creator.

For the complete installation command, build procedure, release output, DLL deployment, and hardware-test order, use [BUILD_AND_TEST.md](BUILD_AND_TEST.md).

## Windows quick build

Install the required UCRT64 packages from an MSYS2 installation at `C:\msys64`:

```powershell
$msysBash = "C:\msys64\usr\bin\bash.exe"
& $msysBash -lc "pacman -Syu --noconfirm"
& $msysBash -lc "pacman -Syu --noconfirm"
& $msysBash -lc "pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-make mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-libbotan"
```

Build from the repository root:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build_windows.ps1
```

The script locates the MSYS2 toolchain, builds XboxInternals and Total Velocity, runs `windeployqt`, recursively resolves non-Windows DLL dependencies with `objdump`, and writes the deployable application to:

```text
Velocity\build\Velocity-Win\release\Total-Velocity.exe
```

To preserve the existing build directories and set the compiler job count:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build_windows.ps1 `
  -KeepBuild -Jobs 6
```

## Qt Creator

Qt Creator remains optional for interactive editing and debugging. Configure it to use the same MSYS2 UCRT64 Qt 6 and MinGW toolchain so its libraries and generated objects match the command-line release build. Botan headers and libraries must come from the same UCRT64 environment.

Do not mix official Qt-online-installer binaries, MSYS2 Qt DLLs, another MinGW runtime, or old files copied from a previous release directory. A mixed runtime can compile successfully and then fail at launch with missing-DLL or entry-point errors.

## macOS and Linux

The original qmake/Makefile paths remain in the source tree, and XboxInternals retains non-Windows code paths. They are not release-validated for Total Velocity 0.2.1 Alpha. Physical-disk formatting is currently compiled as a Windows-only feature.
