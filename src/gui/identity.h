// Copyright (C) 2026 by Dyne.org
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "git-version.h"
#include "project.h"
#include "version.h"

namespace desktop {

#ifdef _WIN32
inline constexpr wchar_t window_title[] = L"Rsync4All by " RSYNC4ALL_PUBLISHER;
#else
inline constexpr char window_title[] = "Rsync4All by " RSYNC4ALL_PUBLISHER;
#endif
inline constexpr char project_name[] = "Rsync4All";
inline constexpr char copyright_notice[] = RSYNC4ALL_COPYRIGHT;

// Use the same build version and upstream fallback as rsync4all --version.
#ifdef RSYNC_GITVER
inline constexpr char version_line[] = "Version " RSYNC_GITVER;
#else
inline constexpr char version_line[] = "Version " RSYNC_VERSION;
#endif

} // namespace desktop
