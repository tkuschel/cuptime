/* SPDX-License-Identifier: MIT */
#ifndef CUPTIME_H
#define CUPTIME_H

#define _DEFAULT_SOURCE
#include <stddef.h>
#include <stdint.h>

static constexpr char CUPTIME_VERSION[] = "1.3.4";

static constexpr char DEFAULT_DB[] = "/var/lib/cuptime/cuptime.db";
static constexpr char BOOT_ID_PATH[] = "/proc/sys/kernel/random/boot_id";
static constexpr char PROC_STAT_PATH[] = "/proc/stat";

static constexpr int DEFAULT_DECIMALS = 2;
static constexpr int MAX_DECIMALS = 12;
static constexpr size_t BOOTID_LEN = 40;
static constexpr size_t KERNEL_LEN = 256;

typedef enum {
	FORMAT_DEFAULT = 0,
	FORMAT_COMPAT,
	FORMAT_TABLE,
	FORMAT_LIST,
	FORMAT_CSV,
} OutputFormat;


typedef struct {
	int64_t startup;
	char bootid[BOOTID_LEN];
	int64_t btime;
	int64_t uptime;
	int64_t rntime;
	int64_t slptime;
	int64_t offbtime;
	int endst;
	int64_t downtime;
	char kernel[KERNEL_LEN];
} BootRecord;

typedef struct {
	OutputFormat format;
	char delimiter;
	bool reverse_mode;
	bool seconds_mode;
	bool power_mode;
	bool kernel_mode;
	bool bootid_mode;
	int decimals;
} DisplayOptions;

int db_sync_and_load(const char *db_path, bool write_mode, bool graceful, bool kernel_mode, BootRecord **out_recs, size_t *out_count);

void display_compact(const BootRecord *recs, size_t count, const DisplayOptions *opts);
void display_compat(const BootRecord *recs, size_t count, const DisplayOptions *opts);
void display_table(const BootRecord *recs, size_t count, const DisplayOptions *opts);
void display_list(const BootRecord *recs, size_t count, const DisplayOptions *opts);
void display_csv(const BootRecord *recs, size_t count, const DisplayOptions *opts);

#endif
