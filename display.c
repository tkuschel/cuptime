// SPDX-License-Identifier: MIT
#include "cuptime.h"
#include <inttypes.h>
#include <stdio.h>
#include <time.h>

struct formatted_row {
	const char *end;
	char no[32];
	char btime[64];
	char uptime[64];
	char offbtime[64];
	char downtime[64];
	char rntime[64];
	char slptime[64];
};

struct summary_stats {
	int64_t total_up;
	int64_t total_rn;
	int64_t total_slp;
	int64_t total_down;
	int64_t ok_shut;
	int64_t bad_shut;
	int64_t max_up;
	int64_t max_up_ts;
	int64_t max_down;
	int64_t max_down_ts;
	double up_pct;
	double down_pct;
	double rn_pct;
	double slp_pct;
};

struct summary_view {
	const struct boot_record *first;
	const struct boot_record *cur;
	const char *cb;
	const char *cr;
	const char *c_ok;
	const char *c_bad;
	struct summary_stats st;
};

static constexpr char ANSI_RESET[] = "\033[0m";
static constexpr char ANSI_BOLD[]  = "\033[1m";
static constexpr char ANSI_GREEN[] = "\033[32m";
static constexpr char ANSI_RED[]   = "\033[1;31m";
static constexpr char ANSI_CYAN[]  = "\033[36m";

static const char *status_color(int endst)
{
	if (endst == 1)
		return ANSI_GREEN;
	if (endst == 0)
		return ANSI_RED;
	return ANSI_CYAN;
}

static constexpr int64_t SEC_PER_MIN = 60;
static constexpr int64_t SEC_PER_HOUR = 3600;
static constexpr int64_t SEC_PER_DAY = 86400;
static constexpr int64_t SEC_PER_YEAR = 365 * SEC_PER_DAY;

static int digits_i64(int64_t n)
{
	int d = 1;

	for (int64_t t = 10; n >= t && d < 19; t *= 10)
		d++;
	return d;
}

static void find_chrono_bounds(const struct boot_record *recs, size_t count,
			       const struct boot_record **out_first,
			       const struct boot_record **out_last)
{
	const struct boot_record *first = &recs[0];
	const struct boot_record *last = &recs[0];

	for (size_t i = 1; i < count; i++) {
		if (recs[i].startup < first->startup)
			first = &recs[i];
		if (recs[i].startup > last->startup)
			last = &recs[i];
	}
	if (out_first)
		*out_first = first;
	if (out_last)
		*out_last = last;
}

static void fmt_dur_human(int64_t sec, bool compat_pad, bool use_years, char *buf, size_t len)
{
	if (sec < 0)
		sec = 0;

	int64_t y = 0;

	if (use_years) {
		y = sec / SEC_PER_YEAR;
		sec %= SEC_PER_YEAR;
	}
	int64_t d = sec / SEC_PER_DAY;
	int64_t h = (sec % SEC_PER_DAY) / SEC_PER_HOUR;
	int64_t m = (sec % SEC_PER_HOUR) / SEC_PER_MIN;
	int64_t s = sec % SEC_PER_MIN;

	if (y > 0)
		snprintf(buf, len, compat_pad
			 ? "%" PRId64 "yr %03" PRId64 "d %02" PRId64 "h %02" PRId64 "m %02" PRId64 "s"
			 : "%" PRId64 "yr %" PRId64 "d %02" PRId64 "h %02" PRId64 "m %02" PRId64 "s",
			 y, d, h, m, s);
	else if (d > 0)
		snprintf(buf, len, "%" PRId64 "d %02" PRId64 "h %02" PRId64 "m %02" PRId64 "s",
			 d, h, m, s);
	else if (h > 0)
		snprintf(buf, len, "%" PRId64 "h %02" PRId64 "m %02" PRId64 "s", h, m, s);
	else if (m > 0)
		snprintf(buf, len, "%" PRId64 "m %02" PRId64 "s", m, s);
	else
		snprintf(buf, len, "%" PRId64 "s", s);
}

static void fmt_dur(int64_t sec, const struct display_options *opts, bool use_years, char *buf, size_t len)
{
	if (opts->seconds_mode)
		snprintf(buf, len, "%" PRId64 "s", sec < 0 ? 0 : sec);
	else
		fmt_dur_human(sec, opts->format == FORMAT_COMPAT, use_years, buf, len);
}

static int dur_len(int64_t sec, const struct display_options *opts)
{
	if (sec < 0)
		sec = 0;
	if (opts->seconds_mode)
		return digits_i64(sec) + 1;
	if (sec >= SEC_PER_DAY)
		return digits_i64(sec / SEC_PER_DAY) + 13;
	if (sec >= SEC_PER_HOUR)
		return digits_i64(sec / SEC_PER_HOUR) + 10;
	if (sec >= SEC_PER_MIN)
		return digits_i64(sec / SEC_PER_MIN) + 6;
	return digits_i64(sec) + 1;
}

static void fmt_ts(int64_t ts, const struct display_options *opts, char *buf, size_t len)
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

static void format_row(const struct boot_record *r, int64_t first_startup, const struct display_options *opts, struct formatted_row *out)
{
	snprintf(out->no, sizeof(out->no), "%" PRId64, r->startup);
	fmt_ts(r->btime, opts, out->btime, sizeof(out->btime));
	fmt_dur(r->uptime, opts, false, out->uptime, sizeof(out->uptime));

	if (r->endst == -1)
		snprintf(out->offbtime, sizeof(out->offbtime), "Running");
	else
		fmt_ts(r->offbtime, opts, out->offbtime, sizeof(out->offbtime));

	if (r->startup == first_startup)
		snprintf(out->downtime, sizeof(out->downtime), "-");
	else
		fmt_dur(r->downtime, opts, false, out->downtime, sizeof(out->downtime));

	out->end = (r->endst == 1) ? "OK" : (r->endst == 0 ? "BAD" : "RUN");

	if (opts->power_mode) {
		fmt_dur(r->rntime, opts, false, out->rntime, sizeof(out->rntime));
		fmt_dur(r->slptime, opts, false, out->slptime, sizeof(out->slptime));
	}
}

static void print_csv_field(const char *str, char delim, bool is_last)
{
	bool needs_quotes = false;

	if (!str)
		str = "";

	for (const char *p = str; *p; p++) {
		if (*p == delim || *p == '"' || *p == '\n' || *p == '\r') {
			needs_quotes = true;
			break;
		}
	}

	if (needs_quotes) {
		putchar('"');
		for (const char *p = str; *p; p++) {
			if (*p == '"')
				putchar('"');
			putchar(*p);
		}
		putchar('"');
	} else {
		fputs(str, stdout);
	}

	putchar(is_last ? '\n' : delim);
}

static void print_json_str(const char *str)
{
	putchar('"');
	if (str) {
		for (const char *p = str; *p; p++) {
			unsigned char c = (unsigned char)*p;

			if (c == '"' || c == '\\') {
				putchar('\\');
				putchar(c);
			} else if (c == '\b') {
				fputs("\\b", stdout);
			} else if (c == '\f') {
				fputs("\\f", stdout);
			} else if (c == '\n') {
				fputs("\\n", stdout);
			} else if (c == '\r') {
				fputs("\\r", stdout);
			} else if (c == '\t') {
				fputs("\\t", stdout);
			} else if (c < 0x20) {
				printf("\\u%04x", c);
			} else {
				putchar(c);
			}
		}
	}
	putchar('"');
}

static void calc_summary(const struct boot_record *recs, size_t count, int64_t first_startup, struct summary_stats *st)
{
	*st = (struct summary_stats){0};

	for (size_t i = 0; i < count; i++) {
		const struct boot_record *r = &recs[i];

		st->total_up += r->uptime;
		st->total_rn += r->rntime;
		st->total_slp += r->slptime;
		if (r->endst == 1)
			st->ok_shut++;
		else if (r->endst == 0)
			st->bad_shut++;
		if (r->uptime >= st->max_up) {
			st->max_up = r->uptime;
			st->max_up_ts = r->btime;
		}
		if (r->startup != first_startup) {
			st->total_down += r->downtime;
			if (r->downtime >= st->max_down) {
				st->max_down = r->downtime;
				st->max_down_ts = (r->btime > r->downtime)
					   ? (r->btime - r->downtime) : r->btime;
			}
		}
	}

	int64_t life = st->total_up + st->total_down;

	st->up_pct = (life > 0) ? (100.0 * (double)st->total_up / (double)life) : 100.0;
	st->down_pct = (life > 0) ? (100.0 * (double)st->total_down / (double)life) : 0.0;
	st->rn_pct = (life > 0) ? (100.0 * (double)st->total_rn / (double)life) : 100.0;
	st->slp_pct = (life > 0) ? (100.0 * (double)st->total_slp / (double)life) : 0.0;
}

static bool prepare_summary_view(const struct boot_record *recs, size_t count,
				 const struct display_options *opts, struct summary_view *v)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return false;
	}

	find_chrono_bounds(recs, count, &v->first, &v->cur);
	calc_summary(recs, count, v->first->startup, &v->st);
	v->cb = opts->color_mode ? ANSI_BOLD : "";
	v->cr = opts->color_mode ? ANSI_RESET : "";
	v->c_ok = opts->color_mode ? ANSI_GREEN : "";
	v->c_bad = (opts->color_mode && v->st.bad_shut > 0) ? ANSI_RED : "";
	return true;
}

void display_compact(const struct boot_record *recs, size_t count, const struct display_options *opts)
{
	struct summary_view v;

	if (!prepare_summary_view(recs, count, opts, &v))
		return;

	char b1[64], b2[64], b3[64], b4[64];

	fmt_ts(v.first->btime, opts, b1, sizeof(b1));
	printf("%sStartups:%s  %s%zu%s (%s%" PRId64 " ok%s, %s%" PRId64 " bad%s) since %s\n",
	       v.cb, v.cr, v.cb, count, v.cr, v.c_ok, v.st.ok_shut, v.cr, v.c_bad, v.st.bad_shut, v.cr, b1);

	fmt_dur(v.cur->uptime, opts, false, b1, sizeof(b1));
	fmt_dur(v.cur->rntime, opts, false, b2, sizeof(b2));
	fmt_dur(v.cur->slptime, opts, false, b3, sizeof(b3));
	fmt_ts(v.cur->btime, opts, b4, sizeof(b4));
	printf("%sCurrent:%s   %s%s%s (%s run, %s sleep) since %s\n", v.cb, v.cr, v.cb, b1, v.cr, b2, b3, b4);

	fmt_dur(v.st.total_up, opts, false, b1, sizeof(b1));
	fmt_dur(v.st.total_up / (int64_t)count, opts, false, b2, sizeof(b2));
	fmt_dur(v.st.max_up, opts, false, b3, sizeof(b3));
	printf("%sUptime:%s    %s%.*f%%%s (%s) | avg %s | max %s\n",
	       v.cb, v.cr, v.cb, opts->decimals, v.st.up_pct, v.cr, b1, b2, b3);

	fmt_dur(v.st.total_down, opts, false, b1, sizeof(b1));
	fmt_dur(count > 1 ? v.st.total_down / (int64_t)(count - 1) : 0, opts, false, b2, sizeof(b2));
	fmt_dur(v.st.max_down, opts, false, b3, sizeof(b3));
	printf("%sDowntime:%s  %s%.*f%%%s (%s) | avg %s | max %s\n",
	       v.cb, v.cr, v.cb, opts->decimals, v.st.down_pct, v.cr, b1, b2, b3);

	if (opts->power_mode) {
		fmt_dur(v.st.total_rn, opts, false, b1, sizeof(b1));
		fmt_dur(v.st.total_slp, opts, false, b2, sizeof(b2));
		printf("%sPower:%s     %s%.*f%%%s running (%s) | %s%.*f%%%s sleeping (%s)\n",
		       v.cb, v.cr, v.cb, opts->decimals, v.st.rn_pct, v.cr, b1,
		       v.cb, opts->decimals, v.st.slp_pct, v.cr, b2);
	}

	if (opts->kernel_mode)
		printf("%sKernel:%s    %s\n", v.cb, v.cr, v.cur->kernel);

	if (opts->bootid_mode)
		printf("%sBoot ID:%s   %s\n", v.cb, v.cr, v.cur->bootid);
}

void display_oneline(const struct boot_record *recs, size_t count, const struct display_options *opts)
{
	struct summary_view v;

	if (!prepare_summary_view(recs, count, opts, &v))
		return;

	char b1[64], b2[64], b3[64];

	fmt_dur(v.cur->uptime, opts, false, b1, sizeof(b1));
	if (opts->power_mode) {
		fmt_dur(v.cur->rntime, opts, false, b2, sizeof(b2));
		fmt_dur(v.cur->slptime, opts, false, b3, sizeof(b3));
		printf("%sup%s %s (%s run, %s sleep)", v.cb, v.cr, b1, b2, b3);
	} else {
		printf("%sup%s %s", v.cb, v.cr, b1);
	}

	fmt_dur(v.st.total_up, opts, false, b1, sizeof(b1));
	printf(" | %stotal%s %s%.*f%%%s (%s) | %s%zu%s boots (%s%" PRId64 " ok%s, %s%" PRId64 " bad%s)\n",
	       v.cb, v.cr, v.cb, opts->decimals, v.st.up_pct, v.cr, b1,
	       v.cb, count, v.cr, v.c_ok, v.st.ok_shut, v.cr, v.c_bad, v.st.bad_shut, v.cr);
}

void display_compat(const struct boot_record *recs, size_t count, const struct display_options *opts)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return;
	}

	const struct boot_record *first = nullptr;
	const struct boot_record *cur = nullptr;

	find_chrono_bounds(recs, count, &first, &cur);

	struct summary_stats st;

	calc_summary(recs, count, first->startup, &st);

	int64_t life = (cur->btime + cur->uptime) - first->btime;

	if (life < st.total_up + st.total_down)
		life = st.total_up + st.total_down;

	double up_pct = (life > 0) ? (100.0 * (double)st.total_up / (double)life) : 100.0;
	double down_pct = (life > 0) ? (100.0 * (double)st.total_down / (double)life) : 0.0;
	const char *cr = opts->color_mode ? ANSI_RESET : "";
	const char *c_ok = opts->color_mode ? ANSI_GREEN : "";
	const char *c_bad = (opts->color_mode && st.bad_shut > 0) ? ANSI_RED : "";
	char b1[64], b2[64];

	fmt_ts(first->btime, opts, b1, sizeof(b1));
	printf("System startups:      %zu  since  %s\n", count, b1);
	printf("System shutdowns:     %s%" PRId64 " ok%s  +  %s%" PRId64 " bad%s\n",
	       c_ok, st.ok_shut, cr, c_bad, st.bad_shut, cr);
	fmt_dur(life, opts, true, b1, sizeof(b1));
	printf("System life:          %s\n\n", b1);

	fmt_dur(st.total_up, opts, false, b1, sizeof(b1));
	printf("System uptime:        %.*f%%  =  %s\n", opts->decimals, up_pct, b1);
	fmt_dur(st.total_up / (int64_t)count, opts, false, b1, sizeof(b1));
	printf("Average uptime:       %s\n", b1);
	fmt_dur(st.max_up, opts, false, b1, sizeof(b1));
	fmt_ts(st.max_up_ts, opts, b2, sizeof(b2));
	printf("Longest uptime:       %s  from  %s\n\n", b1, b2);

	fmt_dur(st.total_down, opts, false, b1, sizeof(b1));
	printf("System downtime:      %.*f%%  =  %s\n", opts->decimals, down_pct, b1);
	fmt_dur(count > 1 ? st.total_down / (int64_t)(count - 1) : 0, opts, false, b1, sizeof(b1));
	printf("Average downtime:     %s\n", b1);
	fmt_dur(st.max_down, opts, false, b1, sizeof(b1));
	fmt_ts(st.max_down_ts, opts, b2, sizeof(b2));
	printf("Longest downtime:     %s  from  %s\n\n", b1, b2);

	fmt_dur(cur->uptime, opts, false, b1, sizeof(b1));
	fmt_ts(cur->btime, opts, b2, sizeof(b2));
	printf("Current uptime:       %s  since  %s\n", b1, b2);

	if (opts->power_mode) {
		double rn_pct = (life > 0) ? (100.0 * (double)st.total_rn / (double)life) : 100.0;
		double slp_pct = (life > 0) ? (100.0 * (double)st.total_slp / (double)life) : 0.0;

		fmt_dur(st.total_rn, opts, false, b1, sizeof(b1));
		printf("Total running:        %.*f%%  =  %s\n", opts->decimals, rn_pct, b1);
		fmt_dur(st.total_slp, opts, false, b1, sizeof(b1));
		printf("Total sleeping:       %.*f%%  =  %s\n", opts->decimals, slp_pct, b1);
	}
	if (opts->kernel_mode)
		printf("Current kernel:       %s\n", cur->kernel);

	if (opts->bootid_mode)
		printf("Current bootid:       %s\n", cur->bootid);
}

void display_table(const struct boot_record *recs, size_t count, const struct display_options *opts)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return;
	}

	const struct boot_record *first = nullptr;
	const struct boot_record *last = nullptr;

	find_chrono_bounds(recs, count, &first, &last);

	int w_no = digits_i64(last->startup < 0 ? 0 : last->startup);

	if (w_no < 3)
		w_no = 3; /* "No." */

	int w_btime = opts->seconds_mode ? 12 : 19;     /* "Startup Date" */
	int w_up = 6;                                   /* "Uptime" */
	int w_off = opts->seconds_mode ? 13 : 19;       /* "Shutdown Date" */
	int w_down = 8;                                 /* "Downtime" */
	int w_rn = 7;                                   /* "Running" */
	int w_slp = 8;                                  /* "Sleeping" */

	for (size_t i = 0; i < count; i++) {
		const struct boot_record *r = &recs[i];
		int l;

		if (opts->seconds_mode) {
			l = r->btime <= 0 ? 4 : digits_i64(r->btime);
			if (l > w_btime)
				w_btime = l;

			if (r->endst != -1) {
				l = r->offbtime <= 0 ? 4 : digits_i64(r->offbtime);
				if (l > w_off)
					w_off = l;
			}
		}

		l = dur_len(r->uptime, opts);
		if (l > w_up)
			w_up = l;

		if (r->startup != first->startup) {
			l = dur_len(r->downtime, opts);
			if (l > w_down)
				w_down = l;
		}

		if (opts->power_mode) {
			l = dur_len(r->rntime, opts);
			if (l > w_rn)
				w_rn = l;

			l = dur_len(r->slptime, opts);
			if (l > w_slp)
				w_slp = l;
		}
	}

	const char *cb = opts->color_mode ? ANSI_BOLD : "";
	const char *cr = opts->color_mode ? ANSI_RESET : "";

	printf("%s%*s  %-*s  %*s  %-*s  %-3s  %*s",
		   cb, w_no, "No.", w_btime, "Startup Date", w_up, "Uptime",
		   w_off, "Shutdown Date", "End", w_down, "Downtime");
	if (opts->power_mode)
		printf("  %*s  %*s", w_rn, "Running", w_slp, "Sleeping");
	if (opts->bootid_mode)
		printf("  %-36s", "Boot ID");
	if (opts->kernel_mode)
		printf("  %s", "Kernel");
	printf("%s\n", cr);

	struct formatted_row row;

	for (size_t i = 0; i < count; i++) {
		size_t idx = opts->reverse_mode ? (count - 1 - i) : i;
		const struct boot_record *r = &recs[idx];

		format_row(r, first->startup, opts, &row);

		const char *sc = opts->color_mode ? status_color(r->endst) : "";

		printf("%*s  %-*s  %*s  %-*s  %s%-3s%s  %*s",
			   w_no, row.no, w_btime, row.btime, w_up, row.uptime,
			   w_off, row.offbtime, sc, row.end, cr, w_down, row.downtime);

		if (opts->power_mode)
			printf("  %*s  %*s", w_rn, row.rntime, w_slp, row.slptime);

		if (opts->bootid_mode)
			printf("  %-36s", r->bootid);

		if (opts->kernel_mode)
			printf("  %s", r->kernel);

		printf("\n");
	}
}

void display_list(const struct boot_record *recs, size_t count, const struct display_options *opts)
{
	if (count == 0) {
		printf("No boot records found.\n");
		return;
	}

	const struct boot_record *first = nullptr;

	find_chrono_bounds(recs, count, &first, nullptr);

	const char *cb = opts->color_mode ? ANSI_BOLD : "";
	const char *cr = opts->color_mode ? ANSI_RESET : "";
	char b1[64], b2[64];

	for (size_t i = 0; i < count; i++) {
		size_t idx = opts->reverse_mode ? (count - 1 - i) : i;
		const struct boot_record *r = &recs[idx];
		const char *sc = opts->color_mode ? status_color(r->endst) : "";

		fmt_ts(r->btime, opts, b1, sizeof(b1));
		printf("%sStartup:%s   %" PRId64 "  at  %s\n", cb, cr, r->startup, b1);

		fmt_dur(r->uptime, opts, false, b1, sizeof(b1));
		printf("%sUptime:%s    %s\n", cb, cr, b1);

		if (opts->power_mode) {
			fmt_dur(r->rntime, opts, false, b1, sizeof(b1));
			fmt_dur(r->slptime, opts, false, b2, sizeof(b2));
			printf("%sPower:%s     %s running  +  %s sleeping\n", cb, cr, b1, b2);
		}

		if (r->endst == -1) {
			printf("%sShutdown:%s  %sRunning%s\n", cb, cr, sc, cr);
		} else {
			fmt_ts(r->offbtime, opts, b1, sizeof(b1));
			printf("%sShutdown:%s  %s%s%s  at  %s\n",
			       cb, cr, sc, r->endst == 1 ? "OK" : "BAD", cr, b1);
		}

		if (r->startup != first->startup) {
			fmt_dur(r->downtime, opts, false, b1, sizeof(b1));
			printf("%sDowntime:%s  %s\n", cb, cr, b1);
		}

		if (opts->bootid_mode)
			printf("%sBoot ID:%s   %s\n", cb, cr, r->bootid);

		if (opts->kernel_mode)
			printf("%sKernel:%s    %s\n", cb, cr, r->kernel);

		if (i + 1 < count)
			printf("\n");
	}
}

void display_csv(const struct boot_record *recs, size_t count, const struct display_options *opts)
{
	const struct boot_record *first = nullptr;

	if (count > 0)
		find_chrono_bounds(recs, count, &first, nullptr);

	char delim = opts->delimiter;
	bool has_extra = opts->power_mode || opts->bootid_mode || opts->kernel_mode;

	print_csv_field("No.", delim, false);
	print_csv_field("Startup Date", delim, false);
	print_csv_field("Uptime", delim, false);
	print_csv_field("Shutdown Date", delim, false);
	print_csv_field("End", delim, false);
	print_csv_field("Downtime", delim, !has_extra);

	if (opts->power_mode) {
		print_csv_field("Running", delim, false);
		print_csv_field("Sleeping", delim, !opts->bootid_mode && !opts->kernel_mode);
	}
	if (opts->bootid_mode)
		print_csv_field("Boot ID", delim, !opts->kernel_mode);

	if (opts->kernel_mode)
		print_csv_field("Kernel", delim, true);

	struct formatted_row row;

	for (size_t i = 0; i < count; i++) {
		size_t idx = opts->reverse_mode ? (count - 1 - i) : i;
		const struct boot_record *r = &recs[idx];

		format_row(r, first->startup, opts, &row);

		print_csv_field(row.no, delim, false);
		print_csv_field(row.btime, delim, false);
		print_csv_field(row.uptime, delim, false);
		print_csv_field(row.offbtime, delim, false);
		print_csv_field(row.end, delim, false);
		print_csv_field(row.downtime, delim, !has_extra);

		if (opts->power_mode) {
			print_csv_field(row.rntime, delim, false);
			print_csv_field(row.slptime, delim, !opts->bootid_mode && !opts->kernel_mode);
		}
		if (opts->bootid_mode)
			print_csv_field(r->bootid, delim, !opts->kernel_mode);

		if (opts->kernel_mode)
			print_csv_field(r->kernel, delim, true);
	}
}

static void print_json_dur(const char *key, int64_t sec, const struct display_options *opts,
			   const char *indent, bool comma)
{
	if (sec < 0)
		sec = 0;
	if (opts->seconds_mode) {
		printf("%s\"%s\": %" PRId64 "%s\n", indent, key, sec, comma ? "," : "");
	} else {
		char buf[64];

		fmt_dur(sec, opts, false, buf, sizeof(buf));
		printf("%s\"%s\": \"%s\"%s\n", indent, key, buf, comma ? "," : "");
	}
}

static void print_json_summary(const struct boot_record *recs, size_t count, int64_t first_startup, const struct display_options *opts)
{
	struct summary_stats st;

	calc_summary(recs, count, first_startup, &st);

	printf("  \"summary\": {\n");
	printf("    \"startups\": %zu,\n", count);
	printf("    \"ok_shutdowns\": %" PRId64 ",\n", st.ok_shut);
	printf("    \"bad_shutdowns\": %" PRId64 ",\n", st.bad_shut);
	printf("    \"uptime_pct\": %.*f,\n", opts->decimals, st.up_pct);
	printf("    \"downtime_pct\": %.*f,\n", opts->decimals, st.down_pct);
	print_json_dur("total_uptime", st.total_up, opts, "    ", true);
	print_json_dur("avg_uptime", count > 0 ? st.total_up / (int64_t)count : 0, opts, "    ", true);
	print_json_dur("max_uptime", st.max_up, opts, "    ", true);
	print_json_dur("total_downtime", st.total_down, opts, "    ", true);
	print_json_dur("avg_downtime", count > 1 ? st.total_down / (int64_t)(count - 1) : 0, opts, "    ", true);
	print_json_dur("max_downtime", st.max_down, opts, "    ", opts->power_mode);

	if (opts->power_mode) {
		printf("    \"running_pct\": %.*f,\n", opts->decimals, st.rn_pct);
		printf("    \"sleeping_pct\": %.*f,\n", opts->decimals, st.slp_pct);
		print_json_dur("total_running", st.total_rn, opts, "    ", true);
		print_json_dur("total_sleeping", st.total_slp, opts, "    ", false);
	}
	printf("  },\n");
}

static void print_json_record(const struct boot_record *r, int64_t first_startup, const struct display_options *opts)
{
	char ts_buf[64];
	const char *end_str = (r->endst == 1) ? "OK" : (r->endst == 0 ? "BAD" : "RUN");
	bool has_extra = opts->power_mode || opts->bootid_mode || opts->kernel_mode;

	printf("    {\n");
	printf("      \"no\": %" PRId64 ",\n", r->startup);

	if (opts->seconds_mode) {
		printf("      \"startup_date\": %" PRId64 ",\n", r->btime);
	} else {
		fmt_ts(r->btime, opts, ts_buf, sizeof(ts_buf));
		printf("      \"startup_date\": \"%s\",\n", ts_buf);
	}

	print_json_dur("uptime", r->uptime, opts, "      ", true);

	if (r->endst == -1) {
		printf("      \"shutdown_date\": null,\n");
	} else if (opts->seconds_mode) {
		printf("      \"shutdown_date\": %" PRId64 ",\n", r->offbtime);
	} else {
		fmt_ts(r->offbtime, opts, ts_buf, sizeof(ts_buf));
		printf("      \"shutdown_date\": \"%s\",\n", ts_buf);
	}

	printf("      \"end\": \"%s\",\n", end_str);

	if (r->startup == first_startup)
		printf("      \"downtime\": null%s\n", has_extra ? "," : "");
	else
		print_json_dur("downtime", r->downtime, opts, "      ", has_extra);

	if (opts->power_mode) {
		print_json_dur("running", r->rntime, opts, "      ", true);
		print_json_dur("sleeping", r->slptime, opts, "      ",
			       opts->bootid_mode || opts->kernel_mode);
	}
	if (opts->bootid_mode) {
		printf("      \"boot_id\": ");
		print_json_str(r->bootid);
		printf("%s\n", opts->kernel_mode ? "," : "");
	}
	if (opts->kernel_mode) {
		printf("      \"kernel\": ");
		print_json_str(r->kernel);
		printf("\n");
	}
	printf("    }");
}

void display_json(const struct boot_record *recs, size_t count, const struct display_options *opts)
{
	const struct boot_record *first = nullptr;

	if (count > 0)
		find_chrono_bounds(recs, count, &first, nullptr);

	int64_t first_startup = first ? first->startup : 1;

	printf("{\n");
	print_json_summary(recs, count, first_startup, opts);
	printf("  \"records\": [");
	for (size_t i = 0; i < count; i++) {
		size_t idx = opts->reverse_mode ? (count - 1 - i) : i;

		printf("%s\n", i > 0 ? "," : "");
		print_json_record(&recs[idx], first_startup, opts);
	}
	printf("%s]\n}\n", count > 0 ? "\n  " : "");
}
