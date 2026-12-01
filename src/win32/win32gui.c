// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

/* Cancellation event shared with the Windows desktop companion. */

#include "rsync.h"
#include "win32gui.h"

extern int am_sender;
extern int am_server;

/** Let the active transfer half run normal rsync cleanup to retain partial files. */
int win32_gui_cancelled(int *poll_timeout)
{
	static RSYNC_TLS int initialized;
	static RSYNC_TLS HANDLE event;
	int cancelled;

	if (!initialized) {
		const char *value;
		if (!am_sender && !am_receiver)
			return 0;
		value = getenv("RSYNC4ALL_GUI");
		value = !am_server && value && strcmp(value, "1") == 0
			? getenv("RSYNC4ALL_CANCEL_HANDLE") : NULL;
		event = value ? (HANDLE)(uintptr_t)strtoull(value, NULL, 10) : NULL;
		initialized = 1;
	}
	if (!event)
		return 0;
	cancelled = WaitForSingleObject(event, 0) == WAIT_OBJECT_0;
	if (cancelled)
		event = NULL;
	else if (*poll_timeout > 200 || *poll_timeout < 0)
		*poll_timeout = 200;
	return cancelled;
}
