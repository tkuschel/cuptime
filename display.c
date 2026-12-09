#include "cuptime.h"
#include <inttypes.h>
#include <stdio.h>
#include <time.h>

static constexpr int64_t SEC_PER_MIN = 60;
static constexpr int64_t SEC_PER_HOUR = 3600;
static constexpr int64_t SEC_PER_DAY = 86400;
static constexpr int64_t SEC_PER_YEAR = 365 * SEC_PER_DAY;

static void fmt_dur_human(int64_t sec, bool compat_pad, bool use_years, char *buf, size_t len)
{
	if (sec < 0) {
		sec = 0;
	}
	int64_t y = 0;
	if (use_years) {
		y = sec / SEC_PER_YEAR;
		sec %= SEC_PER_YEAR;
	}
	int64_t d = sec / SEC_PER_DAY;
	int64_t h = (sec % SEC_PER_DAY) / SEC_PER_HOUR;
	int64_t m = (sec % SEC_PER_HOUR) / SEC_PER_MIN;
	int64_t s = sec % SEC_PER_MIN;

	if (compat_pad) {
		if (y > 0) {
			snprintf(buf, len, "%" PRId64 "yr %03" PRId64 "d %02" PRId64 "h %02" PRId64 "m %02" PRId64 "s",
				 y, d, h, m, s);
		} else if (d > 0) {
			snprintf(buf, len, "%" PRId64 "d %02" PRId64 "h %02" PRId64 "m %02" PRId64 "s",
				 d, h, m, s);
		} else if (h > 0) {
			snprintf(buf, len, "%" PRId64 "h %02" PRId64 "m %02" PRId64 "s", h, m, s);
		} else if (m > 0) {
			snprintf(buf, len, "%" PRId64 "m %02" PRId64 "s", m, s);
		} else {
			snprintf(buf, len, "%" PRId64 "s", s);
		}
	} else {
		if (y > 0) {
			snprintf(buf, len, "%" PRId64 "yr %" PRId64 "d %" PRId64 "h %" PRId64 "m %" PRId64 "s",
				 y, d, h, m, s);
		} else if (d > 0) {
			snprintf(buf, len, "%" PRId64 "d %" PRId64 "h %" PRId64 "m %" PRId64 "s",
				 d, h, m, s);
		} else if (h > 0) {
			snprintf(buf, len, "%" PRId64 "h %" PRId64 "m %" PRId64 "s", h, m, s);
		} else if (m > 0) {
			snprintf(buf, len, "%" PRId64 "m %" PRId64 "s", m, s);
		} else {
			snprintf(buf, len, "%" PRId64 "s", s);
		}
	}
}

static void fmt_dur(int64_t sec, const DisplayOptions *opts, bool use_years, char *buf, size_t len)
{
	if (opts->seconds_mode) {
		snprintf(buf, len, "%" PRId64 "s", sec < 0 ? 0 : sec);
	} else {
		fmt_dur_human(sec, opts->compat_mode, use_years, buf, len);
	}
}

static void fmt_ts(int64_t ts, const DisplayOptions *opts, char *buf, size_t len)
{
	if (ts <= 0) {
		snprintf(buf, len, "None");
		return;
	}
	if (opts->seconds_mode) {
		snprintf(buf, len, "%" PRId64, ts);
		return;
	}
	time_t t = (time_t)ts;
	struct tm tm_info;
	localtime_r(&t, &tm_info);
	strftime(buf, len, "%Y-%m-%d %H:%M:%S", &tm_info);
}

void display_compact(const BootRecord *recs, size_t count, const DisplayOptions *opts)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return;
	}

	int64_t total_up = 0, total_rn = 0, total_slp = 0, total_down = 0;
	int64_t ok_shut = 0, bad_shut = 0;
	int64_t max_up = 0, max_down = 0;

	for (size_t i = 0; i < count; i++) {
		const BootRecord *r = &recs[i];
		total_up += r->uptime;
		total_rn += r->rntime;
		total_slp += r->slptime;
		if (r->endst == 1) {
			ok_shut++;
		} else if (r->endst == 0) {
			bad_shut++;
		}
		if (r->uptime > max_up) {
			max_up = r->uptime;
		}
		if (i > 0) {
			total_down += r->downtime;
			if (r->downtime > max_down) {
				max_down = r->downtime;
			}
		}
	}

	int64_t life = total_up + total_down;
	double up_pct = (life > 0) ? (100.0 * (double)total_up / (double)life) : 100.0;
	double down_pct = (life > 0) ? (100.0 * (double)total_down / (double)life) : 0.0;

	const BootRecord *cur = &recs[count - 1];
	char b1[64], b2[64], b3[64], b4[64];

	fmt_ts(recs[0].btime, opts, b1, sizeof(b1));
	printf("Startups:  %zu (%" PRId64 " ok, %" PRId64 " bad) since %s\n", count, ok_shut, bad_shut, b1);

	fmt_dur(cur->uptime, opts, false, b1, sizeof(b1));
	fmt_dur(cur->rntime, opts, false, b2, sizeof(b2));
	fmt_dur(cur->slptime, opts, false, b3, sizeof(b3));
	fmt_ts(cur->btime, opts, b4, sizeof(b4));
	printf("Current:   %s (%s run, %s sleep) since %s\n", b1, b2, b3, b4);

	fmt_dur(total_up, opts, false, b1, sizeof(b1));
	fmt_dur(total_up / (int64_t)count, opts, false, b2, sizeof(b2));
	fmt_dur(max_up, opts, false, b3, sizeof(b3));
	printf("Uptime:    %.*f%% (%s) | avg %s | max %s\n",
	       opts->decimals, up_pct, b1, b2, b3);

	fmt_dur(total_down, opts, false, b1, sizeof(b1));
	fmt_dur(count > 1 ? total_down / (int64_t)(count - 1) : 0, opts, false, b2, sizeof(b2));
	fmt_dur(max_down, opts, false, b3, sizeof(b3));
	printf("Downtime:  %.*f%% (%s) | avg %s | max %s\n",
	       opts->decimals, down_pct, b1, b2, b3);

	if (opts->power_mode) {
		double rn_pct = (life > 0) ? (100.0 * (double)total_rn / (double)life) : 100.0;
		double slp_pct = (life > 0) ? (100.0 * (double)total_slp / (double)life) : 0.0;
		fmt_dur(total_rn, opts, false, b1, sizeof(b1));
		fmt_dur(total_slp, opts, false, b2, sizeof(b2));
		printf("Power:     %.*f%% running (%s) | %.*f%% sleeping (%s)\n",
		       opts->decimals, rn_pct, b1, opts->decimals, slp_pct, b2);
	}
	if (opts->kernel_mode) {
		printf("Kernel:    %s\n", cur->kernel);
	}
	if (opts->bootid_mode) {
		printf("Boot ID:   %s\n", cur->bootid);
	}
}

void display_compat(const BootRecord *recs, size_t count, const DisplayOptions *opts)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return;
	}

	int64_t total_up = 0, total_rn = 0, total_slp = 0, total_down = 0;
	int64_t ok_shut = 0, bad_shut = 0;
	int64_t max_up = 0, max_up_ts = 0;
	int64_t max_down = 0, max_down_ts = 0;

	for (size_t i = 0; i < count; i++) {
		const BootRecord *r = &recs[i];
		total_up += r->uptime;
		total_rn += r->rntime;
		total_slp += r->slptime;

		if (r->endst == 1) {
			ok_shut++;
		} else if (r->endst == 0) {
			bad_shut++;
		}

		if (r->uptime >= max_up) {
			max_up = r->uptime;
			max_up_ts = r->btime;
		}

		if (i > 0) {
			total_down += r->downtime;
			if (r->downtime >= max_down) {
				max_down = r->downtime;
				const BootRecord *prev = &recs[i - 1];
				max_down_ts = (prev->endst == 1 && prev->offbtime > 0) ? prev->offbtime : r->btime;
			}
		}
	}

	const BootRecord *cur = &recs[count - 1];
	int64_t life = (cur->btime + cur->uptime) - recs[0].btime;
	if (life < total_up + total_down) {
		life = total_up + total_down;
	}

	double up_pct = (life > 0) ? (100.0 * (double)total_up / (double)life) : 100.0;
	double down_pct = (life > 0) ? (100.0 * (double)total_down / (double)life) : 0.0;

	char b1[64], b2[64];

	fmt_ts(recs[0].btime, opts, b1, sizeof(b1));
	printf("System startups:      %zu  since  %s\n", count, b1);
	printf("System shutdowns:     %" PRId64 " ok  +  %" PRId64 " bad\n", ok_shut, bad_shut);
	fmt_dur(life, opts, true, b1, sizeof(b1));
	printf("System life:          %s\n\n", b1);

	fmt_dur(max_up, opts, false, b1, sizeof(b1));
	fmt_ts(max_up_ts, opts, b2, sizeof(b2));
	printf("Longest uptime:       %s  from  %s\n", b1, b2);
	fmt_dur(total_up / (int64_t)count, opts, false, b1, sizeof(b1));
	printf("Average uptime:       %s\n", b1);
	fmt_dur(total_up, opts, false, b1, sizeof(b1));
	printf("System uptime:        %.*f%%  =  %s\n\n", opts->decimals, up_pct, b1);

	fmt_dur(max_down, opts, false, b1, sizeof(b1));
	fmt_ts(max_down_ts, opts, b2, sizeof(b2));
	printf("Longest downtime:     %s  from  %s\n", b1, b2);
	fmt_dur(count > 1 ? total_down / (int64_t)(count - 1) : 0, opts, false, b1, sizeof(b1));
	printf("Average downtime:     %s\n", b1);
	fmt_dur(total_down, opts, false, b1, sizeof(b1));
	printf("System downtime:      %.*f%%  =  %s\n\n", opts->decimals, down_pct, b1);

	fmt_dur(cur->uptime, opts, false, b1, sizeof(b1));
	fmt_ts(cur->btime, opts, b2, sizeof(b2));
	printf("Current uptime:       %s  since  %s\n", b1, b2);

	if (opts->power_mode) {
		double rn_pct = (life > 0) ? (100.0 * (double)total_rn / (double)life) : 100.0;
		double slp_pct = (life > 0) ? (100.0 * (double)total_slp / (double)life) : 0.0;
		fmt_dur(total_rn, opts, false, b1, sizeof(b1));
		printf("Total running:        %.*f%%  =  %s\n", opts->decimals, rn_pct, b1);
		fmt_dur(total_slp, opts, false, b1, sizeof(b1));
		printf("Total sleeping:       %.*f%%  =  %s\n", opts->decimals, slp_pct, b1);
	}
	if (opts->kernel_mode) {
		printf("Current kernel:       %s\n", cur->kernel);
	}
	if (opts->bootid_mode) {
		printf("Current bootid:       %s\n", cur->bootid);
	}
}

void display_table(const BootRecord *recs, size_t count, const DisplayOptions *opts)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return;
	}

	printf("%-5s %-20s %-18s %-20s %-6s %-18s",
	       "No.", "Startup Date", "Uptime", "Shutdown Date", "End", "Downtime");
	if (opts->power_mode) {
		printf(" %-18s %-18s", "Running", "Sleeping");
	}
	if (opts->bootid_mode) {
		printf(" %-37s", "Boot ID");
	}
	if (opts->kernel_mode) {
		printf(" %s", "Kernel");
	}
	printf("\n");

	char btime_s[64], up_s[64], off_s[64], down_s[64], rn_s[64], slp_s[64];
	for (size_t i = 0; i < count; i++) {
		const BootRecord *r = &recs[i];
		fmt_ts(r->btime, opts, btime_s, sizeof(btime_s));
		fmt_dur(r->uptime, opts, false, up_s, sizeof(up_s));

		if (r->endst == -1) {
			snprintf(off_s, sizeof(off_s), "Running");
		} else {
			fmt_ts(r->offbtime, opts, off_s, sizeof(off_s));
		}

		if (i == 0) {
			snprintf(down_s, sizeof(down_s), "-");
		} else {
			fmt_dur(r->downtime, opts, false, down_s, sizeof(down_s));
		}

		const char *end_str = (r->endst == 1) ? "OK" : (r->endst == 0 ? "BAD" : "RUN");
		printf("%-5" PRId64 " %-20s %-18s %-20s %-6s %-18s",
		       r->startup, btime_s, up_s, off_s, end_str, down_s);

		if (opts->power_mode) {
			fmt_dur(r->rntime, opts, false, rn_s, sizeof(rn_s));
			fmt_dur(r->slptime, opts, false, slp_s, sizeof(slp_s));
			printf(" %-18s %-18s", rn_s, slp_s);
		}
		if (opts->bootid_mode) {
			printf(" %-37s", r->bootid);
		}
		if (opts->kernel_mode) {
			printf(" %s", r->kernel);
		}
		printf("\n");
	}
}

void display_list(const BootRecord *recs, size_t count, const DisplayOptions *opts)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return;
	}

	char b1[64], b2[64];
	for (size_t i = 0; i < count; i++) {
		const BootRecord *r = &recs[i];
		fmt_ts(r->btime, opts, b1, sizeof(b1));
		printf("Startup:   %" PRId64 "  at  %s\n", r->startup, b1);

		fmt_dur(r->uptime, opts, false, b1, sizeof(b1));
		printf("Uptime:    %s\n", b1);

		if (opts->power_mode) {
			fmt_dur(r->rntime, opts, false, b1, sizeof(b1));
			fmt_dur(r->slptime, opts, false, b2, sizeof(b2));
			printf("Power:     %s running  +  %s sleeping\n", b1, b2);
		}

		if (r->endst == -1) {
			printf("Shutdown:  Running\n");
		} else {
			fmt_ts(r->offbtime, opts, b1, sizeof(b1));
			printf("Shutdown:  %s  at  %s\n", r->endst == 1 ? "OK" : "BAD", b1);
		}

		if (i > 0) {
			fmt_dur(r->downtime, opts, false, b1, sizeof(b1));
			printf("Downtime:  %s\n", b1);
		}

		if (opts->bootid_mode) {
			printf("Boot ID:   %s\n", r->bootid);
		}
		if (opts->kernel_mode) {
			printf("Kernel:    %s\n", r->kernel);
		}
		if (i + 1 < count) {
			printf("\n");
		}
	}
}
