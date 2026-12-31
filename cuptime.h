/* SPDX-License-Identifier: MIT */
#ifndef CUPTIME_H
#define CUPTIME_H

#define _DEFAULT_SOURCE
#include <stddef.h>
#include <stdint.h>

static constexpr char CUPTIME_VERSION[] = "1.6.0";

#ifdef CUPTIME_BUILD_INFO
static constexpr char CUPTIME_BUILD[] = CUPTIME_BUILD_INFO;
#else
static constexpr char CUPTIME_BUILD[] = "";
#endif

static constexpr char DEFAULT_DB[] = "/var/lib/cuptime/cuptime.db";
static constexpr char BOOT_ID_PATH[] = "/proc/sys/kernel/random/boot_id";
static constexpr char PROC_STAT_PATH[] = "/proc/stat";

static constexpr int DEFAULT_DECIMALS = 3;
static constexpr int COMPAT_DECIMALS = 2;
static constexpr int MAX_DECIMALS = 12;
static constexpr size_t BOOTID_LEN = 40;
static constexpr size_t KERNEL_LEN = 256;

enum output_format {
	FORMAT_DEFAULT = 0,
	FORMAT_COMPAT,
	FORMAT_TABLE,
	FORMAT_LIST,
	FORMAT_CSV,
	FORMAT_JSON,
	FORMAT_ONELINE,
};

enum end_filter {
	END_FILTER_ALL = 0,
	END_FILTER_OK,
	END_FILTER_BAD,
	END_FILTER_RUN,
};

enum color_mode {
	COLOR_AUTO = 0,
	COLOR_ALWAYS,
	COLOR_NEVER,
};

enum sort_order {
	ORDER_STARTUP = 0,
	ORDER_UPTIME,
	ORDER_DOWNTIME,
	ORDER_END,
};

struct boot_record {
	int64_t startup;
	int64_t btime;
	int64_t uptime;
	int64_t rntime;
	int64_t slptime;
	int64_t offbtime;
	int64_t downtime;
	int endst;
	char bootid[BOOTID_LEN];
	char kernel[KERNEL_LEN];
};

struct display_options {
	enum output_format format;
	int decimals;
	char delimiter;
	bool reverse_mode : 1;
	bool seconds_mode : 1;
	bool power_mode : 1;
	bool kernel_mode : 1;
	bool bootid_mode : 1;
	bool color_mode : 1;
};

int db_sync_and_load(const char *db_path, bool write_mode, bool graceful, bool kernel_mode, struct boot_record **out_recs, size_t *out_count);
void display_compact(const struct boot_record *recs, size_t count, const struct display_options *opts);
void display_compat(const struct boot_record *recs, size_t count, const struct display_options *opts);
void display_table(const struct boot_record *recs, size_t count, const struct display_options *opts);
void display_list(const struct boot_record *recs, size_t count, const struct display_options *opts);
void display_csv(const struct boot_record *recs, size_t count, const struct display_options *opts);
void display_json(const struct boot_record *recs, size_t count, const struct display_options *opts);
void display_oneline(const struct boot_record *recs, size_t count, const struct display_options *opts);

#endif
