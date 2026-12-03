---
# Copyright (C) 2026 by Dyne.org
# SPDX-License-Identifier: GPL-3.0-or-later

name: rsync4all
description: A desktop workspace for comparing and transferring files.
colors:
  primary: "#b6b3e5"
  violet-hover: "#dad9f2"
  violet-pressed: "#918dd8"
  transfer-orange: "#e6aa7f"
  match-green: "#8fd6cf"
  conflict-pink: "#ffa0aa"
  difference-lilac: "#ebc8f4"
  canvas-dark: "#0f0f0f"
  panel-dark: "#211e24"
  header-dark: "#322f37"
  row-dark: "#26232a"
  raised-dark: "#2d2a32"
  border: "#857e91"
  divider-dark: "#3e3946"
  text-dark: "#f5f4f6"
  muted-dark: "#c8c5ce"
  tonal-button: "#151416"
  row-selection: "#393642"
  light-canvas: "#ffeedd"
  light-surface: "#fffcf8"
  light-header: "#f6e6d5"
  light-row: "#fff7ef"
  light-raised: "#fbf1ea"
  light-border: "#857e91"
  light-divider: "#dfcfc4"
  light-ink: "#211e24"
  light-muted: "#645e6e"
  light-accent: "#393498"
  light-accent-hover: "#2b2772"
  light-accent-pressed: "#1d1a4c"
  light-transfer: "#6a3915"
  light-progress: "#aa5b22"
  light-match: "#23615b"
  light-difference: "#71427c"
  light-error: "#a52643"
typography:
  display:
    fontFamily: Inter
    fontSize: "23px"
    fontWeight: 600
  title:
    fontFamily: Inter
    fontSize: "19px"
    fontWeight: 600
  body:
    fontFamily: Inter
    fontSize: "15px"
    fontWeight: 400
  control:
    fontFamily: Inter
    fontSize: "15px"
    fontWeight: 600
rounded:
  frame: "8px"
  dialog: "12px"
spacing:
  pane-gap: "5px"
  region-gap: "8px"
  panel-inline: "14px"
  panel-block: "10px"
  item-inline: "8px"
  item-block: "7px"
  cell-inline: "6px"
  cell-block: "5px"
components:
  button-tonal:
    backgroundColor: "{colors.tonal-button}"
    textColor: "{colors.text-dark}"
    typography: "{typography.control}"
    rounded: "{rounded.frame}"
    padding: "7px 10px"
  button-direction:
    backgroundColor: "{colors.primary}"
    textColor: "{colors.panel-dark}"
    rounded: "{rounded.frame}"
    typography: "{typography.control}"
    size: "35px"
  button-direction-hover:
    backgroundColor: "{colors.violet-hover}"
  button-direction-pressed:
    backgroundColor: "{colors.violet-pressed}"
  address-field:
    backgroundColor: "{colors.raised-dark}"
    textColor: "{colors.text-dark}"
    typography: "{typography.body}"
    rounded: "{rounded.frame}"
    padding: "7px 10px"
  workspace-panel:
    backgroundColor: "{colors.panel-dark}"
    rounded: "{rounded.frame}"
    padding: "10px 14px"
  selected-file-row:
    backgroundColor: "{colors.row-selection}"
    textColor: "{colors.text-dark}"
    typography: "{typography.body}"
  throughput-plot:
    backgroundColor: "{colors.raised-dark}"
    textColor: "{colors.text-dark}"
    rounded: "{rounded.frame}"
    height: "29px"
  transfer-progress:
    backgroundColor: "{colors.raised-dark}"
    textColor: "{colors.text-dark}"
    typography: "{typography.body}"
    rounded: "{rounded.frame}"
  modal:
    backgroundColor: "{colors.panel-dark}"
    textColor: "{colors.text-dark}"
    rounded: "{rounded.dialog}"
---

# Design System: rsync4all

## Overview

**Creative North Star: "The file transfer console"**

The desktop workspace uses Dyne.org's charcoal and warm neutrals. Dark mode uses charcoal surfaces and light text. Light mode uses cream around white file panes. Violet marks focus and available transfer directions. Orange marks active transfers. [Dyne.org branding guide](https://dyne.org/branding/)

Compact controls and flat surfaces put the file lists first. Matching local and remote table layouts make the two sides easy to scan. A narrow direction rail connects them and a persistent strip keeps transfer status in view.

**Key Characteristics**

- Flat surfaces with thin borders and softly rounded frames.
- Matching file tables with plain-language comparison labels.
- Drawn direction arrows and a live download-rate plot.

## Colors

### Primary

- **Focus Violet** marks available transfer arrows, keyboard focus, and folder outlines. Direction buttons use lighter violet on hover and deeper violet when pressed.

### Secondary

- **Transfer Orange** marks active transfer progress and the current download filename, speed, and throughput trace. The progress fill returns to Focus Violet after the transfer, and the speed and trace use Muted Text when idle.
- **Match Green** marks `Matches`.
- **Difference Lilac** marks `Different`.
- **Conflict Pink** marks `Conflict` and error messages.

### Neutral

- **Charcoal Canvas** surrounds the workspace.
- **Panel Charcoal**, **Header Charcoal**, and **Row Charcoal** distinguish containers, table headers, and alternating rows.
- **Raised Charcoal** fills address fields, the progress track, and the throughput plot. **Tonal Button** is the neutral fill for routine actions.
- **Border** outlines panels and controls. **Divider** separates table cells. **Row Selection** tints the full width of the selected row.
- **Light Text** carries headings, controls, file names, and metadata. **Muted Text** carries secondary labels, empty states, and `Only here`.

**The Labeled Status Rule.** Pair comparison color with the visible text `Matches`, `Different`, `Only here`, or `Conflict`.

Light mode uses deep violet for active controls and burnt orange for transfer text and the rate trace. The orange progress fill has the percentage beside it. Green, lilac, and pink keep their comparison meanings with darker tones on pale surfaces.

## Typography

Inter is embedded in the desktop app in Regular and SemiBold. Sizes here and in the layout describe the base at 100% display scaling.

- **Display** (23 px, 600) gives the `rsync4all` name a clear place in the connection bar.
- **Title** (19 px, 600) identifies the Local files and Remote files panes.
- **Body** (15 px, 400) serves table headers and rows, paths, status and dialog copy.
- **Control** (15 px, 600) serves button labels and the text below directional arrows.

Font size can range from 12 to 20 px before display scaling. Headings and controls scale with the body so the hierarchy stays intact.

## Layout

The connection controls occupy one row above two equal-width panes. A fixed direction rail separates the panes (102 px, reduced to 94 px when the available workspace width falls below 1000 px). The gaps beside the rail are 5 px. The single-row transfer strip fills the width below the panes with an 8 px gap above it.

Panels use 14 px horizontal and 10 px vertical padding. Controls use 10 px horizontal and 7 px vertical frame padding, with 8 px horizontal and 7 px vertical item spacing. Table cells use 6 px horizontal and 5 px vertical padding. Tables scroll independently under fixed headers. Name stretches while Size, Modified, and Sync status use measured or fixed starting widths that the user can resize.

Below 470 px of available pane content width, the metadata columns narrow and `Sync status` becomes `Sync`. Modified shows relative ages such as `5m ago`. Long filenames end in an ellipsis. Hovering or focusing a row with the keyboard reveals its full name and modification timestamp where available. Both panes and directions stay visible at the 860 × 540 px minimum outer window size.

With larger fonts, narrow file panes scroll horizontally to keep the filename and metadata columns readable. The Name column stays visible while scrolling.

## Elevation & Depth

The workspace uses flat fills and thin outlines to define its levels. Raised Charcoal distinguishes interactive fields and chart frames within the panels. A dimmed backdrop separates modal prompts from the workspace.

**The Flat Panels Rule.** Use surface fills and thin outlines to define panels. Keep shadows off workspace panels.

## Shapes

Controls and panels share soft corners (8 px). Modal frames use a slightly larger radius (12 px). File rows, headers and cell boundaries are square. Thin outlines and simple geometry carry the icons, with outlined files and folders and filled directional triangles.

## Components

### Buttons

Routine actions such as Connect, Up, Refresh, and Stop use a neutral fill with a thin border, soft corners, and a text label. Hover lightens the fill and the pressed state adds a violet tint. Keyboard navigation uses a Focus Violet focus indicator. Disabled controls and their labels are subdued.

### Inputs and folder navigation

The Host field and pane path controls use a raised surface with a thin outline. The local path accepts a full folder path. The remote path displays the current location read-only. Long inactive paths elide from the left and reveal the full path on hover. Each pane groups its Up and Refresh buttons beside the path. Editable inputs show a Focus Violet caret.

### File table and workspace panel

Pane content sits inside a panel with a thin outline. Tables use a shaded header, subdued cell dividers, and alternating rows. Selection spans the full row. Every row starts with a drawn file or folder icon. Folder or module rows open on double-click or keyboard confirmation. The remote module list uses a single `Module` column.

### Transfer direction

The rail centers two labeled square buttons (35 px at the default font size) and places Compare between them. Download points left, toward Local files. Upload points right, toward Remote files. An eligible selection gives its direction a violet fill and a contrasting triangle. An unavailable direction keeps its label and appears subdued. Available directional buttons show a tooltip naming the source and destination.

### File comparison

The Compare files dialog aligns names, full local timestamps, and exact byte sizes in Local and Remote columns. It labels the newer timestamp and larger file. When names differ, both use Difference Lilac and remain fully readable in the scrolling table.

### Transfer strip

The status, progress, percentage, current download rate, and plot share a single row. The strip reserves space for the progress bar while idle, so it keeps the same height during a transfer. Long status text truncates with a tooltip. The fill eases forward on new samples when Windows animations are enabled. The plot shows the last 60 seconds, with downloaded bytes in its tooltip. Stop or Cancel appears near the bottom of the direction rail while work is in progress.

### Modal prompts

Authentication, file comparison, file replacement confirmation, and rsync details use the panel color on a dimmed workspace. A password request opens at a stable size and focuses the masked input. Long authentication messages scroll above the controls. Escape cancels authentication or replacement and closes comparison or details.

### Folder sharing

Share Folder opens beside the file workspace. Group the folder, access,
network address, and password in reading order. While sharing is active,
show the folder and copyable URL with a Stop Sharing action. The local pane
keeps the active sharing state visible when the panel is closed.

Upload to URL starts from a selected local file and asks for the destination
module. It uses the same upload progress and authentication prompts as other
transfers.

### Appearance settings

Settings opens from the connection bar with the project name, copyright notice, and build version above the Appearance controls. The Theme and Font size controls preview changes immediately while the dialog stays open. System is the default and follows the OS theme when available. Light and Dark override it. The dialog keeps Close reachable at the largest font size.

## Do's and Don'ts

- **Do** keep the metadata columns and comparison labels aligned across the two file tables.
- **Do** pair each direction arrow with its action label and make unavailable actions visibly subdued.
- **Don't** use the Focus Violet fill for routine toolbar actions.
- **Don't** use comparison color as the sole state indicator.
