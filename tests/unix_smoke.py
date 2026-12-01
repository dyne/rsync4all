# Copyright (C) 2026 by Dyne.org
# SPDX-License-Identifier: GPL-3.0-or-later

"""Smoke-test the installed Unix CLI and its companion's listing format."""

import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time


def main(binary, version):
    env = os.environ.copy()
    env.pop("RSYNC4ALL_GUI", None)

    def run(*args, environment=env):
        return subprocess.check_output([binary, *args], env=environment, timeout=30)

    expected = f"rsync4all  version {version or '3.5.2'}  protocol version"
    version_text = run("--version")
    assert expected.encode() in version_text
    assert b"Copyright (C) 2026 by Dyne.org" in version_text
    version_info = json.loads(run("--version", "--version"))
    assert version_info["project_copyright"] == "Copyright (C) 2026 by Dyne.org"
    assert version_info["project_url"] == "https://github.com/dyne/rsync4all"
    assert "Andrew Tridgell" in version_info["copyright"]
    with tempfile.TemporaryDirectory(prefix="rsync4all-smoke-") as directory:
        source = Path(directory, "source")
        destination = Path(directory, "destination")
        source.mkdir()
        destination.mkdir()
        name = "report [1] café.txt"
        data = b"rsync4all native transfer\n" * 2048
        sample = source / name
        sample.write_bytes(data)
        timestamp = 1_700_000_000
        os.utime(sample, (timestamp, timestamp))
        (source / "link").symlink_to(name)
        run("-rltz", f"{source}/", f"{destination}/")
        assert (destination / name).read_bytes() == data
        assert (destination / name).stat().st_mtime == timestamp
        assert os.readlink(destination / "link") == name
        normal = run("--list-only", f"{source}/")
        assert b"report [1]" in normal and b"RSYNC4ALL ITEM" not in normal
        # A local copy forks a sender. Use the same daemon connection as the GUI.
        with socket.socket() as reserved:
            reserved.bind(("127.0.0.1", 0))
            port = reserved.getsockname()[1]
        config = Path(directory, "rsyncd.conf")
        config.write_text(f"[smoke]\npath = {source}\nuse chroot = no\n", encoding="utf-8")
        daemon = subprocess.Popen(
            [binary, "--daemon", "--no-detach", f"--config={config}",
             "--address=127.0.0.1", f"--port={port}"], env=env)
        try:
            deadline = time.monotonic() + 10
            while True:
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=1):
                        break
                except OSError:
                    if daemon.poll() is not None or time.monotonic() >= deadline:
                        raise
                    time.sleep(0.05)
            listing = run("--list-only", f"rsync://127.0.0.1:{port}/smoke/",
                          environment={**env, "RSYNC4ALL_GUI": "1"})
            raw_name = next(path.name for path in source.iterdir() if path.name.startswith("report"))
            record = f"RSYNC4ALL ITEM f {len(data)} {timestamp} {os.fsencode(raw_name).hex()}"
            assert record.encode() in listing.splitlines(), listing
        finally:
            daemon.terminate()
            daemon.wait(timeout=10)
    print("Native transfer and desktop listing passed")


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), sys.argv[2])
