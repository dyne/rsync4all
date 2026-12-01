<!--
Copyright (C) 2026 by Dyne.org
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Backporting upstream rsync

The source baseline is [`v3.5.2`](https://github.com/RsyncProject/rsync/tree/v3.5.2)
at `41bbd895668767e155b2eb6da64f37afa9cb8724`. Update this pin when importing a
full upstream baseline. Individual backports record their own source commits.

Run these commands once per clone. The remote tracks upstream branch history.
The tags in the local `refs/tags` namespace mark rsync4all versions.

```sh
git remote add --no-tags upstream https://github.com/RsyncProject/rsync.git
git fetch upstream
```

| Upstream paths | rsync4all paths |
| --- | --- |
| Engine source, headers, `daemon-parm.txt`, `lib/`, `popt/`, `zlib/` | `src/`, retaining the relative paths |
| Manuals, `NEWS.md`, protocol and security notes | `docs/upstream/` |
| Upstream AWK header generators | `tests/fixtures/upstream-generators/`, copied byte for byte |
| Upstream regression tests and their fixtures | `testsuite/`, retaining the upstream paths |
| Autoconf and Make build changes | Review the corresponding feature checks in `cmake/` and source list in `src/CMakeLists.txt` |

Start from `main`, inspect the upstream commit and its prerequisites, and work
on a backport branch. For a source patch, use Git Bash or another shell that
passes the patch bytes through unchanged. Replace the example path with the
upstream paths touched by the commit and `FULL_UPSTREAM_SHA` with its commit ID.

```sh
git switch -c backport/short-name main
upstream_commit=FULL_UPSTREAM_SHA
git show --stat "$upstream_commit"
git format-patch -1 --stdout --full-index "$upstream_commit" -- file.c |
    git am --3way --directory=src
```

Apply companion manual and test changes to their own paths in the same commit.
For example, use these mappings when a change touches the main manual or adds
an upstream test:

```sh
git diff --binary "$upstream_commit^" "$upstream_commit" -- rsync.1.md |
    git apply --3way --directory=docs/upstream
git diff --binary "$upstream_commit^" "$upstream_commit" -- testsuite/path/to/test.py |
    git apply --3way
git commit --amend
```

Resolve and stage any conflicts before continuing. For a stopped `git am`, use
`git am --continue`. For conflicts from `git apply --3way`, continue with the
amend after staging the resolution.

Preserve the upstream author and record the full SHA in an `Upstream-Commit`
trailer. Use a Conventional Commit subject such as `fix(upstream): …` for a
fix that should trigger a patch release. Put Windows-specific adaptations in a
separate commit so the upstream change can be reviewed and replayed on its own.

When a change touches header generation, update the AWK fixture and its Python
counterpart together and run `python3 tests/header_parity.py` on Linux. Check
new C files against the CMake source list. For generator or receiver changes,
review the shared declarations in `src/receiver-state.h` and the Windows
receiver's state copy in `src/win32/win32fork.c`. Run the Windows smoke test
and the Linux builds before merging.
