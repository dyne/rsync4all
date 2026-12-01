<!--
Copyright (C) 2026 by Dyne.org
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Product

<!-- impeccable:product-schema 1 -->

## Users

People who need to upload or download files, often large ones, on an existing rsync host. They need to resume interrupted transfers and update existing copies efficiently.

## Product Purpose

rsync4all's planned desktop app gives users manual control of rsync transfers. Users browse local and remote files side by side, see which copies need syncing, and choose the direction of each transfer. rsync can reuse data already at the destination when resuming an interrupted transfer or updating an existing file.

## Stack

C++ with Dear ImGui, Clay for pane layouts, and imgui-modern-kit (ImKit) for controls and themes, following the modern-imgui skill.

## Operating Context

Windows x64 is the first release target for the native desktop app. The existing CLI ships for Windows x64 and Linux.

## Capabilities and Constraints

- Connect to existing hosts over SSH or the native rsync daemon protocol.
- Prompt for a password when the SSH connection or rsync daemon requests one.
- Remember successful account and daemon passwords for the app session and keep them in runtime memory.
- Browse the local filesystem in the left pane and the remote host in the right pane. For native rsync connections, list the modules the daemon advertises.
- Show each file's size and last-modified date, with a clear visual indication of whether local and remote copies match or need syncing.
- Compare two files side by side by exact name, modification time, and byte size.
- Use arrows between the panes to download from right to left and upload from left to right. Uploads require write access at the destination.
- Resume interrupted downloads and uploads when the destination retains partial data and allows the transfer to continue.
- Use rsync's delta transfer for eligible updates so that existing destination data can be reused and only the differences need to be sent.
- Show the current download speed and a moving graph of the recent rate while a download is in progress.
- Let users change the desktop font size and choose Light, Dark, or the Windows app theme.
- Open decisions include how to determine when two files match, how the GUI integrates with the rsync4all engine, and which windowing and rendering backends it uses.

## Brand Commitments

Use Dyne.org's charcoal and warm neutrals, violet for focus and available actions, and orange for active transfers. [Dyne.org branding guide](https://dyne.org/branding/)

## Evidence on Hand

- The [CLI README](README.md) documents the shipped Windows and Linux builds and the current Windows file support.
- The [upstream maintenance guide](docs/UPSTREAM.md) documents how rsync4all tracks upstream rsync and backports changes.

## Product Principles

- Keep existing rsync hosts usable through the transport they already offer.
- Let users compare both sides and choose what to transfer and in which direction.
- Reuse data already at the destination where possible, particularly for large files.
- Honor the server's authentication and permissions throughout browsing and transfers.
- Show the actual download rate so users can see how throughput changes during a transfer.
