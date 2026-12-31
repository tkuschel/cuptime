// SPDX-License-Identifier: MIT
#include "cuptime.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sqlite3.h>

static constexpr int SQLITE_TIMEOUT_MS = 5000;
static constexpr size_t INITIAL_CAP = 16;
static constexpr size_t PROC_LINE_LEN = 256;

struct live_state {
	int64_t btime;
	int64_t uptime;
	int64_t rntime;
	int64_t slptime;
	char bootid[BOOTID_LEN];
};

static int64_t round_timespec(const struct timespec *ts)
{
	return (int64_t)ts->tv_sec + (ts->tv_nsec >= 500000000L ? 1 : 0);
}

static void read_boot_id(char *buf, size_t len)
{
	FILE *f = fopen(BOOT_ID_PATH, "r");

	if (f == nullptr) {
		snprintf(buf, len, "unknown");
		return;
	}
	if (fgets(buf, (int)len, f) != nullptr)
		buf[strcspn(buf, "\r\n")] = '\0';
	else
		snprintf(buf, len, "unknown");

	fclose(f);
}

static int64_t read_proc_btime(void)
{
	FILE *f = fopen(PROC_STAT_PATH, "r");

	if (f == nullptr)
		return 0;

	char line[PROC_LINE_LEN];
	int64_t btime = 0;

	while (fgets(line, sizeof(line), f) != nullptr) {
		if (strncmp(line, "btime ", 6) == 0) {
			btime = strtoll(line + 6, nullptr, 10);
			break;
		}
	}
	fclose(f);
	return btime;
}

static void read_kernel_info(char *buf, size_t len)
{
	struct utsname uts;

	if (uname(&uts) == 0)
		snprintf(buf, len, "%s-%s-%s", uts.sysname, uts.release, uts.machine);
	else
		snprintf(buf, len, "unknown");
}

static struct live_state collect_live_state(void)
{
	struct live_state s = {0};

	read_boot_id(s.bootid, sizeof(s.bootid));

	struct timespec ts_boot = {0}, ts_mono = {0};

	clock_gettime(CLOCK_BOOTTIME, &ts_boot);
	clock_gettime(CLOCK_MONOTONIC, &ts_mono);

	s.uptime = round_timespec(&ts_boot);
	s.rntime = round_timespec(&ts_mono);
	s.slptime = (s.uptime > s.rntime) ? (s.uptime - s.rntime) : 0;

	int64_t proc_bt = read_proc_btime();

	if (proc_bt > 0)
		s.btime = proc_bt;
	else
		s.btime = (int64_t)time(nullptr) - s.uptime;

	return s;
}

static int ensure_parent_dir(const char *filepath)
{
	static constexpr mode_t DIR_MODE = 0755;

	char path[PATH_MAX];
	int len = snprintf(path, sizeof(path), "%s", filepath);

	if (len < 0 || (size_t)len >= sizeof(path)) {
		errno = ENAMETOOLONG;
		return -1;
	}

	char *parent_end = strrchr(path, '/');

	if (parent_end == nullptr || parent_end == path)
		return 0;

	/* Fast path: try creating the immediate parent directory directly (only one sys call) */
	*parent_end = '\0';
	if (mkdir(path, DIR_MODE) == 0 || errno == EEXIST)
		return 0;

	if (errno != ENOENT)
		return -1;

	*parent_end = '/';

	/* Slow path: create missing intermediate parent directories */
	for (char *cursor = path + 1; cursor <= parent_end; cursor++) {
		if (*cursor == '/') {
			*cursor = '\0';
			if (mkdir(path, DIR_MODE) != 0 && errno != EEXIST)
				return -1;

			if (cursor < parent_end)
				*cursor = '/';
		}
	}

	return 0;
}

static sqlite3 *open_database(const char *db_path, bool write_mode)
{
	if (write_mode && ensure_parent_dir(db_path) != 0) {
		fprintf(stderr, "Error creating directory for %s: %s\n",
			db_path, strerror(errno));
		return nullptr;
	}

	int flags = write_mode ? (SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE) : SQLITE_OPEN_READONLY;
	sqlite3 *db = nullptr;

	if (sqlite3_open_v2(db_path, &db, flags, nullptr) != SQLITE_OK) {
		fprintf(stderr, "Error opening database %s: %s\n",
			db_path, db != nullptr ? sqlite3_errmsg(db) : "out of memory");
		if (db != nullptr)
			sqlite3_close(db);

		return nullptr;
	}

	sqlite3_busy_timeout(db, SQLITE_TIMEOUT_MS);
	sqlite3_exec(db, "PRAGMA temp_store=MEMORY;", nullptr, nullptr, nullptr);
	if (write_mode)
		sqlite3_exec(db, "PRAGMA journal_mode=DELETE; PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);

	return db;
}

static int init_schema(sqlite3 *db)
{
	static constexpr char schema_sql[] =
		"CREATE TABLE IF NOT EXISTS tuptime (bootid TEXT,btime INTEGER,uptime INTEGER,rntime INTEGER,slptime INTEGER,offbtime INTEGER,endst INTEGER,downtime INTEGER,kernel TEXT);";

	return sqlite3_exec(db, schema_sql, nullptr, nullptr, nullptr);
}

static int perform_write_sync(sqlite3 *db, bool graceful, const struct live_state *live)
{
	if (sqlite3_exec(db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK)
		return -1;

	if (init_schema(db) != SQLITE_OK) {
		sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
		return -1;
	}

	static constexpr char last_sql[] = "SELECT rowid,bootid,btime,uptime,offbtime,endst FROM tuptime ORDER BY rowid DESC LIMIT 1;";
	sqlite3_stmt *stmt = nullptr;

	if (sqlite3_prepare_v2(db, last_sql, -1, &stmt, nullptr) != SQLITE_OK) {
		sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
		return -1;
	}

	bool has_last = false;
	int64_t last_rowid = 0, last_btime = 0, last_uptime = 0, last_offbtime = 0;
	int last_endst = -1;
	char last_bootid[BOOTID_LEN] = {0};

	if (sqlite3_step(stmt) == SQLITE_ROW) {
		has_last = true;
		last_rowid = sqlite3_column_int64(stmt, 0);
		const char *bid = (const char *)sqlite3_column_text(stmt, 1);

		snprintf(last_bootid, sizeof(last_bootid), "%s", bid != nullptr ? bid : "");
		last_btime = sqlite3_column_int64(stmt, 2);
		last_uptime = sqlite3_column_int64(stmt, 3);
		last_offbtime = sqlite3_column_int64(stmt, 4);
		last_endst = sqlite3_column_int(stmt, 5);
	}
	sqlite3_finalize(stmt);
	stmt = nullptr;

	int64_t cur_offbtime = live->btime + live->uptime;
	int new_endst = graceful ? 1 : -1;

	if (has_last && strcmp(last_bootid, live->bootid) == 0) {
		static constexpr char upd_sql[] =
			"UPDATE tuptime SET btime=?,uptime=?,rntime=?,slptime=?,offbtime=?,endst=? WHERE rowid=?;";
		if (sqlite3_prepare_v2(db, upd_sql, -1, &stmt, nullptr) != SQLITE_OK) {
			sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
			return -1;
		}
		sqlite3_bind_int64(stmt, 1, live->btime);
		sqlite3_bind_int64(stmt, 2, live->uptime);
		sqlite3_bind_int64(stmt, 3, live->rntime);
		sqlite3_bind_int64(stmt, 4, live->slptime);
		sqlite3_bind_int64(stmt, 5, cur_offbtime);
		sqlite3_bind_int(stmt, 6, new_endst);
		sqlite3_bind_int64(stmt, 7, last_rowid);

		int rc = sqlite3_step(stmt);

		sqlite3_finalize(stmt);
		if (rc != SQLITE_DONE) {
			sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
			return -1;
		}
	} else {
		int64_t downtime = 0;

		if (has_last) {
			if (sqlite3_exec(db, "UPDATE tuptime SET downtime = 0 WHERE downtime IS NULL;", nullptr, nullptr, nullptr) != SQLITE_OK) {
				sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
				return -1;
			}

			if (last_offbtime <= 0 && last_btime > 0)
				last_offbtime = last_btime + last_uptime;

			if (last_endst == -1) {
				static constexpr char fix_sql[] =
					"UPDATE tuptime SET endst=0,offbtime=? WHERE rowid=?;";
				if (sqlite3_prepare_v2(db, fix_sql, -1, &stmt, nullptr) == SQLITE_OK) {
					sqlite3_bind_int64(stmt, 1, last_offbtime);
					sqlite3_bind_int64(stmt, 2, last_rowid);
					sqlite3_step(stmt);
					sqlite3_finalize(stmt);
					stmt = nullptr;
				}
			}
			if (last_offbtime > 0 && live->btime > last_offbtime)
				downtime = live->btime - last_offbtime;
		}

		char kernel_str[KERNEL_LEN];

		read_kernel_info(kernel_str, sizeof(kernel_str));
		static constexpr char ins_sql[] =
			"INSERT INTO tuptime(bootid,btime,uptime,rntime,slptime,offbtime,endst,downtime,kernel) VALUES(?,?,?,?,?,?,?,?,?);";
		if (sqlite3_prepare_v2(db, ins_sql, -1, &stmt, nullptr) != SQLITE_OK) {
			sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
			return -1;
		}
		sqlite3_bind_text(stmt, 1, live->bootid, -1, SQLITE_STATIC);
		sqlite3_bind_int64(stmt, 2, live->btime);
		sqlite3_bind_int64(stmt, 3, live->uptime);
		sqlite3_bind_int64(stmt, 4, live->rntime);
		sqlite3_bind_int64(stmt, 5, live->slptime);
		sqlite3_bind_int64(stmt, 6, cur_offbtime);
		sqlite3_bind_int(stmt, 7, new_endst);
		sqlite3_bind_int64(stmt, 8, downtime);
		sqlite3_bind_text(stmt, 9, kernel_str, -1, SQLITE_STATIC);

		int rc = sqlite3_step(stmt);

		sqlite3_finalize(stmt);
		if (rc != SQLITE_DONE) {
			sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
			return -1;
		}
	}

	if (sqlite3_exec(db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
		sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
		return -1;
	}
	return 0;
}

static int load_records(sqlite3 *db, bool kernel_mode, struct boot_record **out_recs, size_t *out_count, size_t *out_cap)
{
	const char *sel_sql = kernel_mode
		? "SELECT rowid,bootid,btime,uptime,rntime,slptime,offbtime,endst,COALESCE(downtime,0),kernel FROM tuptime ORDER BY rowid ASC;"
		: "SELECT rowid,bootid,btime,uptime,rntime,slptime,offbtime,endst,COALESCE(downtime,0) FROM tuptime ORDER BY rowid ASC;";

	sqlite3_stmt *cnt_stmt = nullptr;
	size_t cap = INITIAL_CAP;

	if (sqlite3_prepare_v2(db, "SELECT count(*) FROM tuptime;", -1, &cnt_stmt, nullptr) == SQLITE_OK) {
		if (sqlite3_step(cnt_stmt) == SQLITE_ROW) {
			int64_t rows = sqlite3_column_int64(cnt_stmt, 0);

			if (rows > 0)
				cap = (size_t)rows + 1; /* +1 spare slot for live boot reconciliation */
		}
		sqlite3_finalize(cnt_stmt);
	}

	sqlite3_stmt *stmt = nullptr;

	if (sqlite3_prepare_v2(db, sel_sql, -1, &stmt, nullptr) != SQLITE_OK) {
		fprintf(stderr, "SQL query error: %s\n", sqlite3_errmsg(db));
		return -1;
	}

	size_t count = 0;
	struct boot_record *recs = malloc(cap * sizeof(*recs));

	if (recs == nullptr) {
		sqlite3_finalize(stmt);
		return -1;
	}

	while (sqlite3_step(stmt) == SQLITE_ROW) {
		if (count >= cap) {
			cap *= 2;
			struct boot_record *tmp = realloc(recs, cap * sizeof(*tmp));

			if (tmp == nullptr) {
				free(recs);
				sqlite3_finalize(stmt);
				return -1;
			}
			recs = tmp;
		}
		struct boot_record *r = &recs[count++];

		r->startup = sqlite3_column_int64(stmt, 0);
		const char *bid = (const char *)sqlite3_column_text(stmt, 1);

		snprintf(r->bootid, sizeof(r->bootid), "%s", bid != nullptr ? bid : "");
		r->btime = sqlite3_column_int64(stmt, 2);
		r->uptime = sqlite3_column_int64(stmt, 3);
		r->rntime = sqlite3_column_int64(stmt, 4);
		r->slptime = sqlite3_column_int64(stmt, 5);
		r->offbtime = sqlite3_column_int64(stmt, 6);
		r->endst = sqlite3_column_int(stmt, 7);
		r->downtime = sqlite3_column_int64(stmt, 8);
		if (kernel_mode) {
			const char *krn = (const char *)sqlite3_column_text(stmt, 9);

			snprintf(r->kernel, sizeof(r->kernel), "%s", krn != nullptr ? krn : "");
		} else {
			r->kernel[0] = '\0';
		}
	}

	sqlite3_finalize(stmt);
	*out_recs = recs;
	*out_count = count;
	*out_cap = cap;
	return 0;
}

static void apply_live_metrics(struct boot_record *rec, const struct live_state *live)
{
	rec->uptime = live->uptime;
	rec->rntime = live->rntime;
	rec->slptime = live->slptime;
	rec->offbtime = live->btime + live->uptime;
	rec->endst = -1;
}

static int reconcile_live_boot(struct boot_record **recs_ptr, size_t *count_ptr, size_t cap, const struct live_state *live, bool kernel_mode)
{
	struct boot_record *recs = *recs_ptr;
	size_t count = *count_ptr;

	if (count > 0 && strcmp(recs[count - 1].bootid, live->bootid) == 0) {
		struct boot_record *last = &recs[count - 1];

		apply_live_metrics(last, live);
		return 0;
	}

	if (count >= cap) {
		struct boot_record *tmp = realloc(recs, (cap + 1) * sizeof(*recs));

		if (tmp == nullptr)
			return -1;

		recs = tmp;
		*recs_ptr = recs;
	}

	struct boot_record *cur = &recs[count];

	cur->startup = (count > 0) ? (recs[count - 1].startup + 1) : 1;
	snprintf(cur->bootid, sizeof(cur->bootid), "%s", live->bootid);
	cur->btime = live->btime;
	apply_live_metrics(cur, live);
	cur->downtime = 0;

	if (count > 0) {
		struct boot_record *prev = &recs[count - 1];

		if (prev->endst == -1)
			prev->endst = 0;

		int64_t prev_off = (prev->offbtime > 0) ? prev->offbtime : (prev->btime + prev->uptime);

		if (prev_off > 0 && live->btime > prev_off)
			cur->downtime = live->btime - prev_off;

	}

	if (kernel_mode)
		read_kernel_info(cur->kernel, sizeof(cur->kernel));
	else
		cur->kernel[0] = '\0';

	*count_ptr = count + 1;
	return 0;
}

int db_sync_and_load(const char *db_path, bool write_mode, bool graceful, bool kernel_mode, struct boot_record **out_recs, size_t *out_count)
{
	struct live_state live = collect_live_state();
	sqlite3 *db = open_database(db_path, write_mode);

	if (db == nullptr)
		return 1;

	if (write_mode && perform_write_sync(db, graceful, &live) != 0) {
		sqlite3_close(db);
		return 1;
	}

	if (out_recs == nullptr || out_count == nullptr) {
		sqlite3_close(db);
		return 0;
	}

	struct boot_record *recs = nullptr;
	size_t count = 0, cap = 0;
	int rc = load_records(db, kernel_mode, &recs, &count, &cap);

	sqlite3_close(db);
	if (rc != 0)
		return 1;

	if (!write_mode && reconcile_live_boot(&recs, &count, cap, &live, kernel_mode) != 0) {
		free(recs);
		return 1;
	}

	*out_recs = recs;
	*out_count = count;
	return 0;
}
