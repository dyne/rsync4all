// Copyright (C) 2026 by Plan-B Foundation
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RSYNC_RECEIVER_STATE_H
#define RSYNC_RECEIVER_STATE_H

/* Transfer state used across source files. On Windows the generator and
 * receiver are threads, so every declaration must retain RSYNC_TLS. POSIX
 * gets separate copies through fork(). The definitions stay in their owning
 * source files. Include this through rsync.h after the rsync types. */

/* batch.c */
extern RSYNC_TLS int batch_fd;

/* checksum.c */
extern RSYNC_TLS int cur_sum_len;

/* cleanup.c */
extern RSYNC_TLS int cleanup_got_literal;
extern RSYNC_TLS pid_t cleanup_child_pid;
extern RSYNC_TLS BOOL shutting_down;

/* io.c */
extern RSYNC_TLS int allowed_lull;
extern RSYNC_TLS int csum_length;
extern RSYNC_TLS BOOL flist_receiving_enabled;
extern RSYNC_TLS int forward_flist_data;
extern RSYNC_TLS int got_kill_signal;
extern RSYNC_TLS int kluge_around_eof;
extern RSYNC_TLS int msgdone_cnt;
extern RSYNC_TLS char num_dev_ino_buf[4 + 8 + 8];
extern RSYNC_TLS int sock_f_in, sock_f_out;
extern RSYNC_TLS int64 total_data_read, total_data_written;

/* log.c */
extern RSYNC_TLS int got_xfer_error;
extern RSYNC_TLS int output_needs_newline;
extern RSYNC_TLS int send_msgs_to_gen;
extern RSYNC_TLS struct stats stats;
/* The generator temporarily suppresses reporting while the receiver runs. */
extern RSYNC_TLS short info_levels[];

/* main.c */
extern RSYNC_TLS int am_generator, am_receiver;

/* options.c */
extern RSYNC_TLS int append_mode;
extern RSYNC_TLS size_t bwlimit_writemax;
extern RSYNC_TLS int make_backups;

#endif /* RSYNC_RECEIVER_STATE_H */
