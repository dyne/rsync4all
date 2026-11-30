"""Exercise the native executable and its local sender/receiver processes."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


def smoke_test(executable, work_dir, version):
    """Check transfers, delta updates, batch replay and same-file protection."""
    def run(*args, expected=0):
        result = subprocess.run(
            [str(executable), *args], cwd=work_dir, capture_output=True, timeout=20
        )
        if result.returncode != expected:
            raise AssertionError(
                f"{args}: expected exit {expected}, got {result.returncode}\n"
                f"{result.stdout.decode('utf-8', 'replace')}"
                f"{result.stderr.decode('utf-8', 'replace')}"
            )
        return result.stdout

    assert f"rsync4all  version {version}  protocol version".encode() in run("--version")
    assert b"Usage: rsync4all" in run("--help")
    run("--daemon", expected=4)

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
