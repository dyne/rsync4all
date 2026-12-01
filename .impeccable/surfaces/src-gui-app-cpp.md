---
# Copyright (C) 2026 by Dyne.org
# SPDX-License-Identifier: GPL-3.0-or-later

version: 1
slug: "src-gui-app-cpp"
primary_target: "src/gui/app.cpp"
related_targets: []
---

## Scope

Operate. The desktop workspace for browsing and transferring files against existing rsync peers.

## Direction contract

THESIS — File comparison and transfer direction live in the same workspace.

OWN-WORLD — Dyne.org's charcoal and warm neutrals, violet for focus, and orange for the current transfer. Flat tables carry the information.

STORY — Open a host, find and compare files, send one across, and follow the result.

FIRST VIEWPORT — A single connection bar above equal Local and Remote file tables. Directional controls sit between the panes. The bottom strip shows transfer progress and recent throughput. Selecting a file lights up the direction available for that file.

FORM — Two file panes with transfer arrows between them. [Dyne.org branding guide](https://dyne.org/branding/)

FINISH — unreviewed and undocumented is unfinished; this build ends with the finish review, the verdict, DESIGN.md, and every shipping raster carrying its provenance
