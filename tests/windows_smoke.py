# Copyright (C) 2026 by Dyne.org
# SPDX-License-Identifier: GPL-3.0-or-later

"""Exercise the native executable and its local sender/receiver processes."""

from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile


def daemon_list_test(run):
    """Exercise refused and successful nonblocking TCP connects on loopback."""
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.settimeout(8)
        url = f"rsync://reader@127.0.0.1:{listener.getsockname()[1]}/"
        args = ("--contimeout=5", "--list-only", url)
        run(*args, expected=10)
        listener.listen(1)

        def serve_module_list():
            connection, _ = listener.accept()
            with connection, connection.makefile("rb") as stream:
                connection.settimeout(8)
                connection.sendall(b"@RSYNCD: 31.0 md5\n")
                assert stream.readline().startswith(b"@RSYNCD: ")
                assert stream.readline() == b"\n"
                connection.sendall(b"loopback-module\n@RSYNCD: EXIT\n")

        with ThreadPoolExecutor(max_workers=1) as pool:
            peer = pool.submit(serve_module_list)
            assert run(*args).split() == [b"loopback-module"]
            peer.result()


def desktop_password_prompt_test(executable, env):
    """The companion gets an explicit marker before rsync reads its password."""
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        listener.settimeout(8)
        listener.listen(1)
        url = f"rsync://reader@127.0.0.1:{listener.getsockname()[1]}/files/"

        def request_password():
            connection, _ = listener.accept()
            with connection, connection.makefile("rb") as stream:
                connection.settimeout(8)
                connection.sendall(b"@RSYNCD: 31.0 md5\n")
                assert stream.readline().startswith(b"@RSYNCD: ")
                assert stream.readline() == b"files\n"
                connection.sendall(b"@RSYNCD: AUTHREQD rwTfH2MNCA1dujn1pAp3+g\n")
                assert stream.readline().startswith(b"reader ")
                connection.sendall(b"@ERROR: test fixture stopped after authentication\n")

        with ThreadPoolExecutor(max_workers=1) as pool:
            peer = pool.submit(request_password)
            result = subprocess.run(
                [str(executable), "--contimeout=5", "--list-only", url],
                input=b"fixture-password\n", env=dict(env, RSYNC4ALL_GUI="1"),
                capture_output=True, timeout=12,
            )
            peer.result()
        assert result.returncode == 5, result.stderr
        assert b"RSYNC4ALL PASSWORD" in result.stderr, result.stderr


def smoke_test(executable, work_dir, version):
    """Check transfers, delta updates, batch replay and same-file protection."""
    env = os.environ.copy()
    env.pop("RSYNC_PROXY", None)
    env.pop("RSYNC_CONNECT_PROG", None)
    env.pop("RSYNC4ALL_GUI", None)
    env.pop("RSYNC_PASSWORD", None)

    def run(*args, expected=0):
        result = subprocess.run(
            [str(executable), *args], cwd=work_dir, env=env, capture_output=True, timeout=20
        )
        if result.returncode != expected:
            raise AssertionError(
                f"{args}: expected exit {expected}, got {result.returncode}\n"
                f"{result.stdout.decode('utf-8', 'replace')}"
                f"{result.stderr.decode('utf-8', 'replace')}"
            )
        return result.stdout

    version_text = run("--version")
    assert f"rsync4all  version {version}  protocol version".encode() in version_text
    assert b"Copyright (C) 2026 by Dyne.org" in version_text
    version_info = json.loads(run("--version", "--version"))
    assert version_info["project_copyright"] == "Copyright (C) 2026 by Dyne.org"
    assert version_info["project_url"] == "https://github.com/dyne/rsync4all"
    assert "Andrew Tridgell" in version_info["copyright"]
    assert b"Usage: rsync4all" in run("--help")
    run("--daemon", expected=4)
    daemon_list_test(run)
    desktop_password_prompt_test(executable, env)

    source = work_dir / "source with spaces"
    destination = work_dir / "destination"
    (source / "subdir").mkdir(parents=True)
    destination.mkdir()
    binary = source / "caf\u00e9-\u65e5\u672c\u8a9e.bin"
    data = os.urandom(512 * 1024)
    binary.write_bytes(data)
    (source / "subdir" / "line.txt").write_bytes(b"line\r\n")
    src, dst = str(source) + "\\", str(destination) + "\\"

    run("-rtz", "--stats", "--stderr=all", "--outbuf=L", src, dst)
    assert (destination / binary.name).read_bytes() == data
    assert (destination / "subdir" / "line.txt").read_bytes() == b"line\r\n"
    assert not run("-rti", src, dst).strip()

    progress_copy = work_dir / "progress-copy.bin"
    progress = run("--info=progress2", str(binary), str(progress_copy))
    assert b"100%" in progress
    assert progress_copy.read_bytes() == data

    stale = destination / "stale.txt"
    stale.touch()
    changed = data[:4093] + b"changed" + data[4100:]
    modified = binary.stat().st_mtime + 4
    binary.write_bytes(changed)
    os.utime(binary, (modified, modified))

    run("-rtin", "--delete", src, dst)
    assert stale.exists()
    assert (destination / binary.name).read_bytes() == data
    run("-rtz", "--delete", "--backup", "--no-whole-file", src, dst)
    assert not stale.exists()
    assert (destination / "stale.txt~").exists()
    assert (destination / binary.name).read_bytes() == changed

    run("-rt", "--only-write-batch=changes", src, "batch-copy/")
    run("--read-batch=changes", "batch-copy/")
    assert (work_dir / "batch-copy" / binary.name).read_bytes() == changed

    same = work_dir / "same.txt"
    same.write_bytes(b"keep me")
    run("--remove-source-files", "same.txt", "same.txt", expected=23)
    assert same.read_bytes() == b"keep me"
    os.link(same, work_dir / "alias.txt")
    run("--remove-source-files", "same.txt", "alias.txt", expected=23)
    assert same.read_bytes() == b"keep me"

    moving = work_dir / "moving.txt"
    moving.write_bytes(b"move me")
    run("--remove-source-files", "moving.txt", "moved.txt")
    assert not moving.exists()
    assert (work_dir / "moved.txt").read_bytes() == b"move me"

    outside = work_dir / "outside"
    outside.mkdir()
    (outside / "keep.txt").write_bytes(b"outside the transfer")
    junction_target = work_dir / "junction-target"
    junction_target.mkdir()
    for junction in (junction_target / "subdir", source / "junction"):
        subprocess.run(
            ["cmd.exe", "/d", "/c", "mklink", "/j", str(junction), str(outside)],
            check=True, capture_output=True, timeout=10,
        )
    run("-rt", "--delete", src, "junction-target/", expected=23)
    assert list(outside.iterdir()) == [outside / "keep.txt"]
    assert not (junction_target / "junction").exists()


if __name__ == "__main__":
    version = sys.argv[2] if len(sys.argv) > 2 else ""
    with tempfile.TemporaryDirectory(prefix="rsync4all-") as directory:
        smoke_test(Path(sys.argv[1]).resolve(), Path(directory), version or "3.5.2")
