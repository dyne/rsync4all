# rsync4all

rsync4all is a native Windows build of upstream rsync 3.5.2. It uses the same
transfer protocol and produces a standalone `rsync4all.exe`. The default remote
shell is `ssh`, and the command on the remote host is `rsync`.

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

## Source layout

- `src/` contains the upstream transfer engine and its bundled popt and zlib.
- `src/win32/` contains the Windows filesystem, pipe, and process adapters.
- `cmake/` contains the Windows configuration and build-time header generators.
- `docs/upstream/` contains the imported upstream manuals and protocol notes.
- `tests/` contains the native Windows smoke test.

The source baseline is the rsync `v3.5.2` tag at
`41bbd895668767e155b2eb6da64f37afa9cb8724`. The Windows adapters and Python
header generator are based on the `rsync-windows` checkout at
`d978e1a253236f812e0b6b4e6f839bacff9ed80f`, with attribution retained in the
source. The Windows process adapter relaunches the same executable for local
copies and runs the receiver half on a thread. The upstream file identity
check protects local files when `--remove-source-files` is used.

See [COPYING](COPYING) for the license.
