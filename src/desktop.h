// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RSYNC_DESKTOP_H
#define RSYNC_DESKTOP_H

struct file_struct;

int desktop_listing(const struct file_struct *file);
int desktop_progress(int percent);
char *desktop_password(void);

#endif
