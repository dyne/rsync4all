// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

/* Private records exchanged with the desktop companion. */
#include "rsync.h"
#include "desktop.h"

extern int am_server;

static int desktop_output(void)
{
	const char *value = getenv("RSYNC4ALL_GUI");
	return !am_server && value && strcmp(value, "1") == 0;
}

int desktop_listing(const struct file_struct *file)
{
	static const char digits[] = "0123456789abcdef";
	const unsigned char *name;
	char hex[2 * MAXPATHLEN + 1], *out = hex;
	char kind;

	if (!desktop_output())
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

int desktop_progress(int percent)
{
	if (!desktop_output())
		return 0;
	rprintf(FCLIENT, "RSYNC4ALL BYTES %d %lld\n", percent, (long long)stats.total_read);
	return 1;
}

char *desktop_password(void)
{
	if (!desktop_output())
		return getpass("Password: ");
	fputs("RSYNC4ALL PASSWORD\n", stderr);
	fflush(stderr);
#ifdef _WIN32
	return getpass("Password: ");
#else
	static char password[16384];
	if (!fgets(password, sizeof password, stdin))
		return NULL;
	password[strcspn(password, "\r\n")] = '\0';
	return password;
#endif
}
