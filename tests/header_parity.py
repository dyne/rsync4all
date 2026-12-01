#!/usr/bin/env python3
# Copyright (C) 2026 by Plan-B Foundation
# SPDX-License-Identifier: GPL-3.0-or-later

"""Compare the portable generator with the AWK scripts from upstream rsync."""

from difflib import unified_diff
from pathlib import Path
import subprocess
import sys
import tempfile


PROJECT = Path(__file__).resolve().parents[1]
GENERATOR = PROJECT / "cmake" / "gen-headers.py"
REFERENCE = PROJECT / "tests" / "fixtures" / "upstream-generators"


def copy_lf(files, root, destination):
    """Stage inputs with Unix line endings for both generators."""
    copied = []
    for source in files:
        target = destination / source.relative_to(root)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(source.read_bytes().replace(b"\r\n", b"\n"))
        copied.append(target)
    return copied


def check_headers(work):
    """Compare generated headers and print a diff for each mismatch."""
    awk_dir = work / "awk"
    python_dir = work / "python"
    awk_dir.mkdir()
    python_dir.mkdir()

    source = PROJECT / "src"
    c_files = copy_lf(
        [*sorted(source.glob("*.c")), source / "lib" / "compat.c"], source, work / "src"
    )
    (daemon_parameters,) = copy_lf([source / "daemon-parm.txt"], source, work / "src")
    docs = PROJECT / "docs" / "upstream"
    (manual,) = copy_lf([docs / "rsync.1.md"], docs, work / "docs")
    scripts = work / "scripts"
    copy_lf(sorted(REFERENCE.glob("*.awk")), REFERENCE, scripts)

    headers = [
        ("daemon-parm.h", "daemon-parm", "daemon-parm.awk", [daemon_parameters]),
        ("help-rsync.h", "help", "help-from-md.awk", [manual]),
        ("help-rsyncd.h", "help", "help-from-md.awk", [manual]),
        ("default-cvsignore.h", "define", "define-from-md.awk", [manual]),
        ("default-dont-compress.h", "define", "define-from-md.awk", [manual]),
        ("proto.h", "proto", "mkproto.awk", [*c_files, "daemon-parm.h"]),
    ]
    mismatches = 0
    for header, kind, script, inputs in headers:
        command = ["awk", "-f", scripts / script]
        if kind in ("help", "define"):
            command.extend(["-v", f"hfile={header}"])
        subprocess.run([*command, *inputs], cwd=awk_dir, check=True)
        subprocess.run(
            [sys.executable, GENERATOR, kind, "-o", header, *inputs], cwd=python_dir, check=True
        )

        expected = (awk_dir / header).read_bytes()
        actual = (python_dir / header).read_bytes()
        if expected != actual:
            mismatches += 1
            print("".join(unified_diff(
                expected.decode("utf-8").splitlines(keepends=True),
                actual.decode("utf-8").splitlines(keepends=True),
                f"upstream/{header}", f"python/{header}",
            )), end="")

    if mismatches:
        raise SystemExit(f"{mismatches} generated header(s) differ from upstream")
    print(f"All {len(headers)} generated headers match upstream.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="rsync4all-headers-") as directory:
        check_headers(Path(directory))
