---
name: rsync4all
description: A Windows workspace for comparing and transferring files.
colors:
  primary: "#4f97e9"
  sky-hover: "#78b8f4"
  sky-pressed: "#3791db"
  gold: "#ffb604"
  match-green: "#8bdeb2"
  conflict-pink: "#ffa0aa"
  difference-lilac: "#c1b8ff"
  midnight-ink: "#030b20"
  panel-navy: "#071833"
  header-navy: "#082952"
  row-navy: "#0b1d39"
  raised-navy: "#11294a"
  border-blue: "#2a476c"
  divider-blue: "#162945"
  warm-white: "#fffefa"
  muted-sky: "#b0d3f1"
  tonal-button: "#182841"
  row-selection: "#132c50"
  light-canvas: "#f1f4f8"
  light-surface: "#fffefa"
  light-header: "#e7eff8"
  light-row: "#f3f7fc"
  light-raised: "#eaf1f8"
  light-border: "#9fb0c5"
  light-divider: "#cfdaea"
  light-ink: "#102542"
  light-muted: "#405d7a"
  light-accent: "#2365a6"
  light-accent-hover: "#19578e"
  light-accent-pressed: "#12416e"
  light-transfer: "#815000"
  light-progress: "#b77600"
  light-match: "#1c6848"
  light-difference: "#594b9a"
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
    textColor: "{colors.warm-white}"
    typography: "{typography.control}"
    rounded: "{rounded.frame}"
    padding: "7px 10px"
  button-direction:
    backgroundColor: "{colors.primary}"
    textColor: "{colors.midnight-ink}"
    rounded: "{rounded.frame}"
    typography: "{typography.control}"
    size: "35px"
  button-direction-hover:
    backgroundColor: "{colors.sky-hover}"
  button-direction-pressed:
    backgroundColor: "{colors.sky-pressed}"
  address-field:
    backgroundColor: "{colors.raised-navy}"
    textColor: "{colors.warm-white}"
    typography: "{typography.body}"
    rounded: "{rounded.frame}"
    padding: "7px 10px"
  workspace-panel:
    backgroundColor: "{colors.panel-navy}"
    rounded: "{rounded.frame}"
    padding: "10px 14px"
  selected-file-row:
    backgroundColor: "{colors.row-selection}"
    textColor: "{colors.warm-white}"
    typography: "{typography.body}"
  throughput-plot:
    backgroundColor: "{colors.raised-navy}"
    textColor: "{colors.warm-white}"
    rounded: "{rounded.frame}"
    height: "29px"
  transfer-progress:
    backgroundColor: "{colors.raised-navy}"
    textColor: "{colors.warm-white}"
    typography: "{typography.body}"
    rounded: "{rounded.frame}"
  modal:
    backgroundColor: "{colors.panel-navy}"
    textColor: "{colors.warm-white}"
    rounded: "{rounded.dialog}"
---

# Design System: rsync4all

## Overview

**Creative North Star: "The file transfer console"**

The Windows desktop workspace carries the Plan B Foundation reference into a two-pane file manager. The dark theme uses midnight navy and warm white. The light theme uses warm-white file panes, pale blue headers, and navy text. Blue marks focus and available transfer directions. Gold draws the eye to active transfers. [Plan B Foundation branding guide](https://plan-b.foundation/branding/)

Compact controls and flat surfaces put the file lists first. Matching local and remote table layouts make the two sides easy to scan. A narrow direction rail connects them and a persistent strip keeps transfer status in view.

**Key Characteristics**

- Flat surfaces with thin borders and softly rounded frames.
- Matching file tables with plain-language comparison labels.
- Drawn direction arrows and a live download-rate plot.

## Colors

### Primary

- **Civic Sky** marks available transfer arrows, keyboard focus, and folder outlines. Direction buttons use lighter sky on hover and deeper blue when pressed.

### Secondary

- **Gold** marks active transfer progress and the current download filename, speed, and throughput trace. The progress fill returns to Civic Sky after the transfer, and the speed and trace use Muted Sky when idle.
- **Match Green** marks `Matches`.
- **Difference Lilac** marks `Different`.
- **Conflict Pink** marks `Conflict` and error messages.

### Neutral

- **Midnight Ink** surrounds the workspace and colors the arrow glyph on an enabled direction button.
- **Panel Navy**, **Header Navy**, and **Row Navy** distinguish containers, table headers, and alternating rows.
- **Raised Navy** fills address fields, the progress track, and the throughput plot. **Tonal Button** is the neutral fill for routine actions.
- **Border Blue** outlines panels and controls. **Divider Blue** separates table cells. **Row Selection** tints the full width of the selected row.
- **Warm White** carries headings, controls, file names, and metadata. **Muted Sky** carries secondary labels, empty states, and `Only here`.

**The Labeled Status Rule.** Pair comparison color with the visible text `Matches`, `Different`, `Only here`, or `Conflict`.

Light mode uses deeper blue for active controls and dark amber for transfer text and the rate trace. The amber progress fill has the percentage beside it. Green, lilac, and pink keep their comparison meanings with darker tones on pale surfaces.

## Typography

Inter is embedded in the Windows application in Regular and SemiBold. Sizes here and in the layout describe the base at 100% Windows scaling.

- **Display** (23 px, 600) gives the `rsync4all` name a clear place in the connection bar.
- **Title** (19 px, 600) identifies the Local files and Remote files panes.
- **Body** (15 px, 400) serves table headers and rows, paths, status and dialog copy.
- **Control** (15 px, 600) serves button labels and the text below directional arrows.

Font size can range from 12 to 20 px before Windows display scaling. Headings and controls scale with the body so the hierarchy stays intact.

## Layout

The connection controls occupy one row above two equal-width panes. A fixed direction rail separates the panes (102 px, reduced to 94 px when the available workspace width falls below 1000 px). The gaps beside the rail are 5 px. The single-row transfer strip fills the width below the panes with an 8 px gap above it.

Panels use 14 px horizontal and 10 px vertical padding. Controls use 10 px horizontal and 7 px vertical frame padding, with 8 px horizontal and 7 px vertical item spacing. Table cells use 6 px horizontal and 5 px vertical padding. Tables scroll independently under fixed headers. Name stretches while Size, Modified, and Sync status use measured or fixed starting widths that the user can resize.

Below 470 px of available pane content width, the metadata columns narrow and `Sync status` becomes `Sync`. Modified shows relative ages such as `5m ago`. Long filenames end in an ellipsis. Hovering or focusing a row with the keyboard reveals its full name and modification timestamp where available. Both panes and directions stay visible at the 860 × 540 px minimum outer window size.

With larger fonts, narrow file panes scroll horizontally to keep the filename and metadata columns readable. The Name column stays visible while scrolling.

## Elevation & Depth

The workspace uses flat fills and thin outlines to define its levels. Raised Navy distinguishes interactive fields and chart frames within the panels. A dimmed backdrop separates modal prompts from the workspace.

**The Flat Panels Rule.** Use surface fills and thin outlines to define panels. Keep shadows off workspace panels.

## Shapes

Controls and panels share soft corners (8 px). Modal frames use a slightly larger radius (12 px). File rows, headers and cell boundaries are square. Thin outlines and simple geometry carry the icons, with outlined files and folders and filled directional triangles.

## Components

### Buttons

Routine actions such as Connect, Up, Refresh, and Stop use a neutral fill with a thin blue border, soft corners, and a warm-white text label. Hover lightens the fill and the pressed state brings in blue. Keyboard navigation uses a Civic Sky focus indicator. Disabled controls and their labels are subdued.

### Inputs and folder navigation

The Host field and pane path controls use Raised Navy with a blue outline. The local path accepts a full folder path. The remote path displays the current location read-only. Long inactive paths elide from the left and reveal the full path on hover. Each pane groups its Up and Refresh buttons beside the path. Editable inputs show a Civic Sky caret.

### File table and workspace panel

Pane content sits inside a thin outlined navy panel. Tables use a navy header, subdued cell dividers, and alternating rows. Selection spans the full row. Every row starts with a drawn file or folder icon. Folder or module rows open on double-click or keyboard confirmation. The remote module list uses a single `Module` column.

### Transfer direction

The rail centers two labeled square buttons (35 px at the default font size) and places Compare between them. Download points left, toward Local files. Upload points right, toward Remote files. An eligible selection gives its direction a blue fill and a contrasting triangle. An unavailable direction keeps its label and appears subdued. Available directional buttons show a tooltip naming the source and destination.

### File comparison

The Compare files dialog aligns names, full local timestamps, and exact byte sizes in Local and Remote columns. It labels the newer timestamp and larger file. When names differ, both use Difference Lilac and remain fully readable in the scrolling table.

### Transfer strip

The status, progress, percentage, current download rate, and plot share a single row. The strip reserves space for the progress bar while idle, so it keeps the same height during a transfer. Long status text truncates with a tooltip. The fill eases forward on new samples when Windows animations are enabled. The plot shows the last 60 seconds, with downloaded bytes in its tooltip. Stop or Cancel appears near the bottom of the direction rail while work is in progress.

### Modal prompts

Authentication, file comparison, file replacement confirmation, and rsync details use Panel Navy on a dimmed workspace. A password request opens at a stable size and focuses the masked input. Long authentication messages scroll above the controls. Escape cancels authentication or replacement and closes comparison or details.

### Appearance settings

Settings opens from the connection bar with the project name, copyright notice, and build version above the Appearance controls. The Theme and Font size controls preview changes immediately while the dialog stays open. System is the default and follows the Windows app theme. Light and Dark override it. The dialog keeps Close reachable at the largest font size.

## Do's and Don'ts

- **Do** keep the metadata columns and comparison labels aligned across the two file tables.
- **Do** pair each direction arrow with its action label and make unavailable actions visibly subdued.
- **Don't** use the Civic Sky fill for routine toolbar actions.
- **Don't** use comparison color as the sole state indicator.
