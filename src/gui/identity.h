// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "git-version.h"
#include "version.h"

namespace desktop {

#ifdef _WIN32
inline constexpr wchar_t window_title[] = L"Rsync4All by Plan-B.foundation";
#else
inline constexpr char window_title[] = "Rsync4All by Plan-B.foundation";
#endif
inline constexpr char project_name[] = "Rsync4All";
inline constexpr char copyright_notice[] = "Copyright (C) 2026 by Plan-B Foundation";

// Use the same build version and upstream fallback as rsync4all --version.
#ifdef RSYNC_GITVER
inline constexpr char version_line[] = "Version " RSYNC_GITVER;
#else
inline constexpr char version_line[] = "Version " RSYNC_VERSION;
#endif

} // namespace desktop
