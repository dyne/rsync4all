// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

/* Private stdout records used by the Windows desktop companion. */
#ifndef RSYNC_WIN32_GUI_H
#define RSYNC_WIN32_GUI_H

struct file_struct;

int win32_gui_listing(const struct file_struct *file);
int win32_gui_progress(int percent);
int win32_gui_cancelled(int *poll_timeout);
void win32_gui_password_prompt(void);

#endif
