<!--
Copyright (C) 2026 by Dyne.org
SPDX-License-Identifier: GPL-3.0-or-later
-->

# rsync4all

rsync4all is a Dyne.org project that builds upstream rsync 3.5.2 for Windows,
Linux, and macOS. It uses the same transfer protocol. The default remote shell
is `ssh`, and the command on the remote host is `rsync`.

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

## Desktop app

Open `bin/rsync4all-gui.exe` from the Windows release ZIP or
`bin/rsync4all-gui` from a Linux or macOS release tarball. Keep the companion
`rsync4all` executable in the same `bin` directory. CMake fetches the pinned
Dear ImGui, Clay, and ImKit sources when you enable the desktop target.

For a local MSVC build:
```powershell
cmake -S . -B build-gui -G Ninja -DCMAKE_BUILD_TYPE=Release -DRSYNC4ALL_BUILD_GUI=ON
cmake --build build-gui
.\build-gui\src\rsync4all-gui.exe
```

Enter `ssh://user@host` to open the SSH user's home directory, add `/path` for
an absolute remote path, or enter `rsync://user@host/` to list daemon modules.
Both forms accept an optional `:port` after the host. SSH uses the system
OpenSSH client and its host key store. After a successful operation, the app
reuses the SSH account or rsync daemon password for the same connection
settings until the app closes. Passwords stay in memory. The app asks again
if the server rejects a remembered password.

Open **Settings** to change the font size or choose **System**, **Light**, or
**Dark**. System follows the desktop theme when the platform exposes it.
Appearance changes take effect immediately and are saved when the app closes.

Double-click a directory or module to open it. Select a regular file and use the
arrow between the panes to transfer it. **Matches** means the name, byte size
and modification time agree. **Compare** shows the selected files' names,
exact modification times, and byte sizes side by side. You can also select
one file when the other pane has an exact-name counterpart. Hover over a
relative modification time to see the full timestamp.

Select an interrupted file again to resume from
the partial data retained by rsync. The download graph shows bytes read from
the peer over the last minute. Uploads require write access on the remote host.

### Share a folder

On Linux and macOS, click **Share folder** in the Local files pane. Enter an
absolute path or use the current local folder. Choose **Read only** for
downloads, **Read/write** for transfers in both directions, or **Blind upload**
to accept uploads while blocking listing, downloads, and `--delete`. An
upload can replace a file with the same name.

The share listens on this computer by default on port `8873`. Select a
network address to allow other machines to connect. Rsync daemon traffic
is unencrypted. **Protect with a password** lets you set the password for
the `share` account. The share URL includes the username and the daemon asks
for the password on connection.

Click **Start sharing** and **Copy URL** once the server is listening.
To send a file to a blind share, select a local file, click **Upload to URL**
in the Remote files pane, and paste the URL. The daemon runs in the foreground
with the current user's permissions. **Stop sharing** or quitting Rsync4All
ends the share. You can minimize the app while it is running.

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

For the GUI, install the Dyne musl v2.14.0 SDK and use its SDL3 CMake package.
With the SDK under `/opt/dyne`:

```sh
cmake -S . -B build-gui -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/opt/dyne/gcc-musl/settings.cmake \
  -DARCH=x86_64-linux-musl -DFORCE_STATIC=ON -DCCACHE=OFF \
  -DRSYNC4ALL_BUILD_GUI=ON
cmake --build build-gui
cmake --install build-gui --prefix out-gui
SDL_VIDEO_DRIVER=x11 ./out-gui/bin/rsync4all-gui
```

The X11 driver works with X.Org or XWayland. On a dedicated console with
access to `/dev/fb0`, select direct framebuffer output with
`SDL_VIDEO_DRIVER=fbdev ./out-gui/bin/rsync4all-gui`. The app needs read access
to the console's keyboard and pointer devices under `/dev/input/`. Press
**Ctrl+Q** to exit the fullscreen app.

## Build on macOS

Use the Xcode command line tools, CMake, Ninja, and Python 3.8 or later. The
desktop build downloads and statically links SDL3. CI targets macOS 15 or
later on Apple Silicon and Intel.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRSYNC4ALL_BUILD_GUI=ON
cmake --build build
cmake --install build --prefix out
./out/bin/rsync4all --version
./out/bin/rsync4all-gui
```

## CI versions and releases

GitHub Actions builds Windows x64, macOS arm64 and x86_64, and the four Dyne musl
targets (`x86_64`, `arm_64`, `arm_hf`, and `riscv_64`). The Linux jobs check
that both executables are fully static. Linux x86_64 runs a native transfer and
renders the GUI under Xvfb. Both macOS runners test a native transfer and render
through Cocoa. Each build uploads its packages as workflow artifacts.

On `main`, `ietf-tools/semver-action` derives the project version from
Conventional Commits since the previous `vMAJOR.MINOR.PATCH` tag. CMake embeds
that version in the binaries. After all platform builds pass, the workflow
pushes the new tag and publishes the Windows ZIP and one tarball per Linux or
macOS architecture. Each tarball contains both the CLI and GUI. Pushed version
tags also trigger the build and release when their commits are in `main` history.

Local builds report the upstream version by default and accept a project
version through `-DRSYNC4ALL_VERSION=MAJOR.MINOR.PATCH`.

## Source layout

- `src/` contains the upstream transfer engine and its bundled popt and zlib.
- `src/win32/` contains the Windows filesystem, pipe, and process adapters.
- `src/gui/` contains the desktop UI and the platform process adapters.
- `cmake/` contains the platform configuration and build-time header generators.
- `docs/upstream/` contains the imported upstream manuals and protocol notes.
- `tests/` contains the native smoke tests and upstream header parity check.

The [upstream guide](docs/UPSTREAM.md) records the source baseline and the
backport procedure. The Windows adapters and Python header generator are
based on the `rsync-windows` checkout at
`d978e1a253236f812e0b6b4e6f839bacff9ed80f`, with attribution retained in the
source. The Windows process adapter relaunches the same executable for local
copies and runs the receiver half on a thread. The upstream file identity
check protects local files when `--remove-source-files` is used.

## License

Copyright (C) 2026 by Dyne.org

Rsync4All's original code and contributions are licensed under the
[GNU General Public License version 3 or later](COPYING). Upstream rsync,
the imported Windows port, and bundled dependencies retain their copyright
and license notices.

`REUSE.toml` records licensing for the imported files. CI checks the whole
tree with `reuse lint`. Add an SPDX license notice to new project files.
