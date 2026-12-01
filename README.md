# rsync4all

rsync4all builds upstream rsync 3.5.2 for native Windows and static Linux. It uses
the same transfer protocol. The default remote shell is `ssh`, and the command
on the remote host is `rsync`.

## Build on Windows

Use an **x64 Native Tools PowerShell or Command Prompt** with MSVC, the Windows
SDK, CMake 3.21 or later, Ninja, and Python 3.8 or later. Python generates the
same headers the upstream build derives from its C sources and manual.

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
.\build\src\rsync4all.exe --version
```

The executable uses the Windows API and a statically linked MSVC runtime.
Cygwin, MSYS, and Python are unnecessary at runtime. The executable uses the
UTF-8 application code page available on Windows 10 version 1903 and later.

```powershell
.\build\src\rsync4all.exe -rt 'C:\source\' 'D:\backup\'
.\build\src\rsync4all.exe -rt 'C:\source\' 'user@host:/srv/backup/'
cmake --install build --prefix out
```

The Windows build supports regular files and directories. It rejects symbolic
links and junctions encountered during file scanning and copies hard-linked
files independently. Unix ownership, ACLs, extended attributes, and serving
daemon modules are unavailable. The build is configured for MSVC on x64.

## Windows desktop app

Open `bin/rsync4all-gui.exe` from the Windows release ZIP. For a local MSVC build,
enable the desktop target. CMake fetches the pinned Dear ImGui, Clay and ImKit
sources on first configure.

```powershell
cmake -S . -B build-gui -G Ninja -DCMAKE_BUILD_TYPE=Release -DRSYNC4ALL_BUILD_GUI=ON
cmake --build build-gui
.\build-gui\src\rsync4all-gui.exe
```

Enter `ssh://user@host` to open the SSH user's home directory, add `/path` for
an absolute remote path, or enter `rsync://user@host/` to list daemon modules.
Both forms accept an optional `:port` after the host. SSH uses the Windows
OpenSSH Client and its host key store. After a successful operation, the app
reuses the SSH account or rsync daemon password for the same connection
settings until the app closes. Passwords stay in memory. The app asks again
if the server rejects a remembered password.

Open **Settings** to change the font size or choose **System**, **Light**, or
**Dark**. System follows the Windows app theme. Appearance changes take effect
immediately and are saved to `%LOCALAPPDATA%\rsync4all\settings.ini` when the
app closes.

Double-click a directory or module to open it. Select a regular file and use the
arrow between the panes to transfer it. **Matches** means the name, byte size
and modification time agree. **Compare** shows the selected files' names,
exact modification times, and byte sizes side by side. You can also select
one file when the other pane has an exact-name counterpart. Hover over a
relative modification time to see the full timestamp.

Select an interrupted file again to resume from
the partial data retained by rsync. The download graph shows bytes read from
the peer over the last minute. Uploads require write access on the remote host.

## Build on Linux with musl

Use CMake, Ninja, Python, and a musl C toolchain. Pass the compiler and the CPU
it targets. For example, with the Dyne x86-64 toolchain on `PATH`:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/LinuxStatic.cmake \
  -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-linux-musl-gcc
cmake --build build
./build/src/rsync4all --version
```

## CI versions and releases

GitHub Actions builds Windows x64 and all four Dyne musl targets (`x86_64`,
`arm_64`, `arm_hf`, and `riscv_64`). The Linux jobs verify that their binaries
have no ELF interpreter or shared-library requirements. Each build uploads an
artifact with its executable and license.

On `main`, `ietf-tools/semver-action` derives the project version from
Conventional Commits since the previous `vMAJOR.MINOR.PATCH` tag. CMake embeds
that version in the binaries. After all platform builds pass, the workflow
pushes the new tag and publishes a GitHub Release with the Windows ZIP and
four Linux tarballs. Pushed version tags also trigger the build and release
when their commits are in `main` history.

Local builds report the upstream version by default and accept a project
version through `-DRSYNC4ALL_VERSION=MAJOR.MINOR.PATCH`.

## Source layout

- `src/` contains the upstream transfer engine and its bundled popt and zlib.
- `src/win32/` contains the Windows filesystem, pipe, and process adapters.
- `src/gui/` contains the optional Windows desktop app and the rsync process adapter.
- `cmake/` contains the platform configuration and build-time header generators.
- `docs/upstream/` contains the imported upstream manuals and protocol notes.
- `tests/` contains the native Windows smoke test and upstream header parity check.

The [upstream guide](docs/UPSTREAM.md) records the source baseline and the
backport procedure. The Windows adapters and Python header generator are
based on the `rsync-windows` checkout at
`d978e1a253236f812e0b6b4e6f839bacff9ed80f`, with attribution retained in the
source. The Windows process adapter relaunches the same executable for local
copies and runs the receiver half on a thread. The upstream file identity
check protects local files when `--remove-source-files` is used.

## License

Copyright (C) 2026 by Plan-B Foundation

Rsync4All's original code and contributions are licensed under the
[GNU General Public License version 3 or later](COPYING). Upstream rsync,
the imported Windows port, and bundled dependencies retain their copyright
and license notices.
