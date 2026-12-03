#!/usr/bin/env python3
# Copyright (C) 2026 by Dyne.org
# SPDX-License-Identifier: GPL-3.0-or-later

"""Exercise the installed desktop share supervisor and its rsync daemon."""

import os
from pathlib import Path
import selectors
import socket
import subprocess
import sys
import tempfile


READY = b"RSYNC4ALL SHARE READY\n"
PASSWORD = "fixture:share password!"


def available_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def start(gui, root, port, access, password):
    child = subprocess.Popen(
        [gui, "--share-supervisor", root, "127.0.0.1", str(port), access],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    child.stdin.write((password + "\n").encode())
    child.stdin.flush()
    return child


def expect_ready(child):
    with selectors.DefaultSelector() as selector:
        selector.register(child.stdout, selectors.EVENT_READ)
        assert selector.select(8), "Share readiness timed out"
        line = child.stdout.readline()
        assert line == READY, line.decode(errors="replace")


def stop(child):
    if child.stdin and not child.stdin.closed:
        child.stdin.close()
    try:
        return child.wait(timeout=8)
    finally:
        child.stdout.close()


def run_share(gui, cli, directory, access, protected):
    root = directory / "shared %HOME%"
    root.mkdir(parents=True)
    (root / "existing.txt").write_text("original\n", encoding="utf-8")
    incoming = directory / "incoming.txt"
    incoming.write_text("test upload\n", encoding="utf-8")
    group = directory / "upload"
    group.mkdir()
    (group / incoming.name).write_bytes(incoming.read_bytes())

    port = available_port()
    env = os.environ.copy()
    env.pop("RSYNC_PASSWORD", None)
    env.pop("RSYNC4ALL_GUI", None)
    password = PASSWORD if protected else ""
    authority = f"{'share@' if protected else ''}127.0.0.1:{port}"
    url = f"rsync://{authority}/share/"

    def run(*args, secret=password, success=True):
        opts = {**env, "RSYNC_PASSWORD": secret}
        result = subprocess.run([cli, *args], env=opts, capture_output=True, timeout=8)
        assert (result.returncode == 0) == success, result.stderr.decode(errors="replace")
        return result

    child = start(gui, root, port, access, password)
    try:
        expect_ready(child)
        if protected:
            wrong = run("--list-only", url, secret="wrong password", success=False)
            assert b"auth failed" in wrong.stderr
        listing = run("--list-only", url, success=access != "w")
        if access != "w":
            assert b"existing.txt" in listing.stdout
        run(url + "existing.txt", str(directory / "download.txt"), success=access != "w")
        run(str(incoming), url, success=access != "r")
        if access != "r":
            assert (root / incoming.name).read_bytes() == incoming.read_bytes()
        if access == "w":
            listing = run("--list-only", f"rsync://127.0.0.1:{port}/")
            assert b"share" not in listing.stdout
            run("-r", "--delete", str(group) + "/", url, success=False)
            assert (root / "existing.txt").exists()
            run(str(incoming), url + "existing.txt")
            assert (root / "existing.txt").read_bytes() == incoming.read_bytes()

        with socket.create_connection(("127.0.0.1", port), timeout=5) as session:
            with session.makefile("rb") as stream:
                assert stream.readline().startswith(b"@RSYNCD:")
                assert stop(child) == 0
                assert stream.read() == b""
        print(f"{access} {'password protected' if protected else 'anonymous'} share passed")
    finally:
        stop(child)


def verify_bind_error(gui, root):
    with socket.socket() as occupied:
        occupied.bind(("127.0.0.1", 0))
        occupied.listen()
        child = start(gui, root, occupied.getsockname()[1], "r", "")
        try:
            assert child.wait(timeout=8) != 0
            assert READY not in child.stdout.read()
        finally:
            stop(child)
    print("Occupied port rejected without reporting readiness")


def main(gui, cli):
    with tempfile.TemporaryDirectory(prefix="rsync4all-share-test-") as directory:
        root = Path(directory)
        for access, protected in (("r", False), ("rw", True), ("w", True)):
            run_share(gui, cli, root / access, access, protected)
        verify_bind_error(gui, root)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
