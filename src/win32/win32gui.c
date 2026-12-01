// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

/* Private stdout records used by the Windows desktop companion. */

#include "rsync.h"
#include "win32gui.h"

extern int am_server;
extern int am_sender;

static int gui_output(void)
{
	const char *value = getenv("RSYNC4ALL_GUI");
	return !am_server && value && strcmp(value, "1") == 0;
}

/** Write a listing entry with an exact, hex-encoded filename and UTC timestamp. */
int win32_gui_listing(const struct file_struct *file)
{
	static const char digits[] = "0123456789abcdef";
	const unsigned char *name;
	char hex[2 * MAXPATHLEN + 1], *out = hex;
	char kind;

	if (!gui_output())
		return 0;
	name = (const unsigned char *)f_name(file, NULL);
	while (*name && out < hex + sizeof hex - 2) {
		*out++ = digits[*name >> 4];
		*out++ = digits[*name++ & 15];
	}
	*out = '\0';
	kind = S_ISDIR(file->mode) ? 'd' : S_ISREG(file->mode) ? 'f' : 's';
	rprintf(FINFO, "RSYNC4ALL ITEM %c %lld %lld %s\n", kind,
		(long long)F_LENGTH(file), (long long)file->modtime, hex);
	return 1;
}

/** Report cumulative bytes read from the peer rather than bytes reconstructed on disk. */
int win32_gui_progress(int percent)
{
	if (!gui_output())
		return 0;
	rprintf(FCLIENT, "RSYNC4ALL BYTES %d %lld\n", percent, (long long)stats.total_read);
	return 1;
}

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
		value = gui_output() ? getenv("RSYNC4ALL_CANCEL_HANDLE") : NULL;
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

/** Signal a real daemon challenge before the normal password reader blocks. */
void win32_gui_password_prompt(void)
{
	if (gui_output()) {
		fputs("RSYNC4ALL PASSWORD\n", stderr);
		fflush(stderr);
	}
}
