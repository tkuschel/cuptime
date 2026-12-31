// SPDX-License-Identifier: MIT
#include "cuptime.h"
#include <errno.h>
#include <getopt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

enum {
	OPT_SINCE = 1000,
	OPT_UNTIL,
	OPT_END,
	OPT_COLOR,
};

static void print_help(const char *prog)
{
	printf("Usage: %s [OPTIONS]\n\n", prog);
	printf("Fast, lightweight C system uptime tracker compatible with tuptime.\n\n");
	printf("Options:\n");
	printf("  -C, --compat             Output summary in 1:1 tuptime-compatible format\n");
	printf("  -t, --table              Print all boot records as a formatted table\n");
	printf("  -l, --list               Print all boot records as a chronological list\n");
	printf("  -c, --csv                Output all boot records as CSV (alias for --format csv)\n");
	printf("  -j, --json               Output summary and boot records as JSON (alias for --format json)\n");
	printf("  -1, --oneline            Output a compact single-line summary (alias for --format oneline)\n");
	printf("  -F, --format <fmt>       Output format: default, compat, table, list, csv, json, oneline\n");
	printf("  -D, --delimiter <char>   CSV field delimiter (default: ',', supports '\\t')\n");
	printf("  -o, --order <field>      Sort records by: startup (s), uptime (u), downtime (d), end (e)\n");
	printf("  -r, --reverse            Reverse output order (newest/lowest entries first)\n");
	printf("  -n, --limit <N>          Show only the last (or top N when sorted) boot records\n");
	printf("      --color[=WHEN]       Colorize output: auto (default), always (if WHEN omitted), never\n");
	printf("      --since <time>       Filter records starting at timestamp/date (e.g. 7d, 2w, 6M, 1y, 2026-12)\n");
	printf("      --until <time>       Filter records up to timestamp/date\n");
	printf("      --tsince <time>      Filter records starting at timestamp/date (e.g. -7d, 2026-12-01)\n");
	printf("      --tuntil <time>      Filter records up to timestamp/date\n");
	printf("      --end <status>       Filter by shutdown status: ok, bad, run\n");
	printf("  -e, --dec <N>            Decimal places for percentages (0-%d, default: %d, %d in compat)\n",
	   MAX_DECIMALS, DEFAULT_DECIMALS, COMPAT_DECIMALS);
	printf("  -s, --seconds            Display durations and timestamps as raw seconds\n");
	printf("  -p, --power              Include active (running) and sleeping breakdown\n");
	printf("  -k, --kernel             Include kernel information (sysname-release-machine)\n");
	printf("  -b, --bootid             Include kernel boot UUIDs\n");
	printf("  -f, --file <path>        Database file path (default: %s)\n", DEFAULT_DB);
	printf("  -x, --silent             Update database silently without output\n");
	printf("  -g, --graceful           Record a clean shutdown (endst = 1)\n");
	printf("  -v, --version            Show version information\n");
	printf("  -h, --help               Show help message\n");
}

static bool parse_format(const char *arg, enum output_format *out_fmt)
{
	if (strcasecmp(arg, "default") == 0)
		*out_fmt = FORMAT_DEFAULT;
	else if (strcasecmp(arg, "compat") == 0)
		*out_fmt = FORMAT_COMPAT;
	else if (strcasecmp(arg, "table") == 0)
		*out_fmt = FORMAT_TABLE;
	else if (strcasecmp(arg, "list") == 0)
		*out_fmt = FORMAT_LIST;
	else if (strcasecmp(arg, "csv") == 0)
		*out_fmt = FORMAT_CSV;
	else if (strcasecmp(arg, "json") == 0)
		*out_fmt = FORMAT_JSON;
	else if (strcasecmp(arg, "oneline") == 0)
		*out_fmt = FORMAT_ONELINE;
	else
		return false;

	return true;
}

static bool parse_sort_order(const char *arg, enum sort_order *out_order)
{
	if (strcasecmp(arg, "s") == 0 || strcasecmp(arg, "startup") == 0)
		*out_order = ORDER_STARTUP;
	else if (strcasecmp(arg, "u") == 0 || strcasecmp(arg, "uptime") == 0)
		*out_order = ORDER_UPTIME;
	else if (strcasecmp(arg, "d") == 0 || strcasecmp(arg, "downtime") == 0)
		*out_order = ORDER_DOWNTIME;
	else if (strcasecmp(arg, "e") == 0 || strcasecmp(arg, "end") == 0)
		*out_order = ORDER_END;
	else
		return false;

	return true;
}

static bool parse_end_filter(const char *arg, enum end_filter *out_end)
{
	if (strcasecmp(arg, "ok") == 0)
		*out_end = END_FILTER_OK;
	else if (strcasecmp(arg, "bad") == 0)
		*out_end = END_FILTER_BAD;
	else if (strcasecmp(arg, "run") == 0)
		*out_end = END_FILTER_RUN;
	else
		return false;

	return true;
}

static bool parse_color_mode(const char *arg, enum color_mode *out_color)
{
	if (!arg || strcasecmp(arg, "auto") == 0)
		*out_color = COLOR_AUTO;
	else if (strcasecmp(arg, "always") == 0 || strcasecmp(arg, "yes") == 0)
		*out_color = COLOR_ALWAYS;
	else if (strcasecmp(arg, "never") == 0 || strcasecmp(arg, "no") == 0)
		*out_color = COLOR_NEVER;
	else
		return false;

	return true;
}

static bool resolve_color(enum color_mode mode, enum output_format fmt)
{
	if (fmt == FORMAT_CSV || fmt == FORMAT_JSON || mode == COLOR_NEVER)
		return false;
	if (mode == COLOR_ALWAYS)
		return true;

	const char *no_color = getenv("NO_COLOR");

	if (no_color && *no_color != '\0')
		return false;

	return isatty(STDOUT_FILENO) != 0;
}

static bool parse_time_arg(const char *arg, int64_t now, int64_t *out_ts)
{
	if (!arg || *arg == '\0')
		return false;

	/* 1. Relative offset: 7d, 2w, 6M, 1y, 24h, 30m, 60s (optional leading '-') */
	const char *rel = (arg[0] == '-') ? (arg + 1) : arg;
	char *endptr = nullptr;

	errno = 0;
	long long val = strtoll(rel, &endptr, 10);

	if (errno != ERANGE && endptr > rel && val >= 0) {
		if (*endptr == '\0' && arg[0] != '-') {
			if (endptr - rel > 1 && rel[0] == '0')
				return false;
			if (endptr - rel != 4) {
				*out_ts = (int64_t)val;
				return true;
			}
		} else if (endptr[0] != '\0' && endptr[1] == '\0') {
			int64_t mult = 1;

			switch (endptr[0]) {
			case 's':
				break;
			case 'm':
				mult = 60;
				break;
			case 'h':
				mult = 3600;
				break;
			case 'd':
				mult = 86400;
				break;
			case 'w':
				mult = 7 * 86400;
				break;
			case 'M':
				mult = 30 * 86400;
				break;
			case 'y':
				mult = 365 * 86400;
				break;
			default:
				return false;
			}
			*out_ts = now - (int64_t)val * mult;
			return true;
		}
	}

	/* 2. ISO date/datetime: YYYY, YYYY-MM, YYYY-MM-DD[ HH:MM:SS] or YYYY-MM-DD[THH:MM:SS] */
	int yr = 0, mon = 1, day = 1, hr = 0, min = 0, sec = 0;
	char sep = 0;
	int n = sscanf(arg, "%d-%d-%d%c%d:%d:%d", &yr, &mon, &day, &sep, &hr, &min, &sec);

	if (n == 4 || (n >= 5 && sep != ' ' && sep != 'T') ||
	    (n != 1 && n != 2 && n != 3 && n != 6 && n != 7))
		return false;

	if (mon < 1 || mon > 12 || day < 1 || day > 31 || hr < 0 || hr > 23 || min < 0 || min > 59 || sec < 0 || sec > 60)
		return false;

	struct tm tm_val = {
		.tm_year = yr - 1900,
		.tm_mon = mon - 1,
		.tm_mday = day,
		.tm_hour = hr,
		.tm_min = min,
		.tm_sec = sec,
		.tm_isdst = -1,
	};

	time_t t = mktime(&tm_val);

	if (t == (time_t)-1)
		return false;

	*out_ts = (int64_t)t;
	return true;
}

static void filter_records(struct boot_record **recs_ptr, size_t *count_ptr,
			   int64_t since, int64_t until, enum end_filter end_flt)
{
	struct boot_record *recs = *recs_ptr;
	size_t count = *count_ptr;

	if (count == 0)
		return;

	size_t out_n = 0;

	for (size_t i = 0; i < count; i++) {
		struct boot_record r = recs[i];
		int64_t orig_up = r.uptime > 0 ? r.uptime : 0;
		int64_t end_ts = (r.endst == -1) ? (r.btime + orig_up) : r.offbtime;

		if (end_ts < r.btime)
			end_ts = r.btime;

		/* Time window check */
		if (since >= 0 && end_ts < since)
			continue;
		if (until >= 0 && r.btime > until)
			continue;

		/* Clamp boot interval to [since, until] */
		int64_t eff_start = (since >= 0 && r.btime < since) ? since : r.btime;
		int64_t eff_end = (until >= 0 && end_ts > until) ? until : end_ts;
		int64_t eff_up = eff_end - eff_start;

		if (eff_up < 0)
			eff_up = 0;

		if (eff_up != orig_up) {
			r.btime = eff_start;
			if (r.endst != -1)
				r.offbtime = eff_end;
			if (orig_up > 0) {
				r.rntime = (int64_t)((double)r.rntime * (double)eff_up / (double)orig_up);
				r.slptime = eff_up - r.rntime;
				if (r.slptime < 0)
					r.slptime = 0;
			} else {
				r.rntime = eff_up;
				r.slptime = 0;
			}
			r.uptime = eff_up;
		}

		if (out_n == 0) {
			r.downtime = 0;
		} else {
			int64_t prev_end = (recs[out_n - 1].endst == -1)
				? (recs[out_n - 1].btime + recs[out_n - 1].uptime)
				: recs[out_n - 1].offbtime;
			int64_t dt = r.btime - prev_end;

			r.downtime = dt > 0 ? dt : 0;
		}

		recs[out_n++] = r;
	}

	/* Apply shutdown status filter (--end) */
	if (end_flt != END_FILTER_ALL) {
		size_t kept = 0;

		for (size_t i = 0; i < out_n; i++) {
			bool match = (end_flt == END_FILTER_OK && recs[i].endst == 1) ||
				     (end_flt == END_FILTER_BAD && recs[i].endst == 0) ||
				     (end_flt == END_FILTER_RUN && recs[i].endst == -1);
			if (match)
				recs[kept++] = recs[i];
		}
		out_n = kept;
	}

	*count_ptr = out_n;
}

static int cmp_startup(const void *a, const void *b)
{
	const struct boot_record *ra = a;
	const struct boot_record *rb = b;

	return (ra->startup > rb->startup) - (ra->startup < rb->startup);
}

static int cmp_uptime(const void *a, const void *b)
{
	const struct boot_record *ra = a;
	const struct boot_record *rb = b;

	if (ra->uptime != rb->uptime)
		return (rb->uptime > ra->uptime) - (rb->uptime < ra->uptime);

	return cmp_startup(a, b);
}

static int cmp_downtime(const void *a, const void *b)
{
	const struct boot_record *ra = a;
	const struct boot_record *rb = b;

	if (ra->downtime != rb->downtime)
		return (rb->downtime > ra->downtime) - (rb->downtime < ra->downtime);

	return cmp_startup(a, b);
}

static int end_status_rank(int endst)
{
	if (endst == -1)
		return 0; /* RUN */
	if (endst == 0)
		return 1; /* BAD */
	return 2; /* OK */
}

static int cmp_end(const void *a, const void *b)
{
	const struct boot_record *ra = a;
	const struct boot_record *rb = b;
	int rank_a = end_status_rank(ra->endst);
	int rank_b = end_status_rank(rb->endst);

	if (rank_a != rank_b)
		return (rank_a > rank_b) - (rank_a < rank_b);

	return cmp_startup(a, b);
}

static void reverse_records(struct boot_record *recs, size_t count)
{
	for (size_t i = 0; i < count / 2; i++) {
		struct boot_record tmp = recs[i];

		recs[i] = recs[count - 1 - i];
		recs[count - 1 - i] = tmp;
	}
}

static void sort_records(struct boot_record *recs, size_t count, enum sort_order order, bool reverse)
{
	if (count < 2)
		return;

	switch (order) {
	case ORDER_UPTIME:
		qsort(recs, count, sizeof(*recs), cmp_uptime);
		break;
	case ORDER_DOWNTIME:
		qsort(recs, count, sizeof(*recs), cmp_downtime);
		break;
	case ORDER_END:
		qsort(recs, count, sizeof(*recs), cmp_end);
		break;
	case ORDER_STARTUP:
	default:
		qsort(recs, count, sizeof(*recs), cmp_startup);
		break;
	}

	if (reverse)
		reverse_records(recs, count);
}

static void limit_records(struct boot_record *recs, size_t *count_ptr, size_t limit, bool from_front)
{
	size_t count = *count_ptr;

	if (limit >= count)
		return;

	if (!from_front)
		memmove(recs, recs + (count - limit), limit * sizeof(*recs));
	*count_ptr = limit;
}

int main(int argc, char **argv)
{
	const char *db_path = DEFAULT_DB;
	int64_t now = (int64_t)time(nullptr);
	int64_t since = -1;
	int64_t until = -1;
	enum end_filter end_flt = END_FILTER_ALL;
	enum color_mode color_opt = COLOR_AUTO;
	enum sort_order order = ORDER_STARTUP;
	int format_count = 0;
	size_t limit_n = 0;
	bool has_limit = false;
	bool has_decimals = false;
	bool silent_mode = false;
	bool graceful_mode = false;

	struct display_options opts = {
		.format = FORMAT_DEFAULT,
		.decimals = DEFAULT_DECIMALS,
		.delimiter = ',',
	};

	static const struct option long_opts[] = {
		{"compat",    no_argument,       nullptr, 'C'},
		{"table",     no_argument,       nullptr, 't'},
		{"list",      no_argument,       nullptr, 'l'},
		{"csv",       no_argument,       nullptr, 'c'},
		{"json",      no_argument,       nullptr, 'j'},
		{"oneline",   no_argument,       nullptr, '1'},
		{"format",    required_argument, nullptr, 'F'},
		{"delimiter", required_argument, nullptr, 'D'},
		{"order",     required_argument, nullptr, 'o'},
		{"reverse",   no_argument,       nullptr, 'r'},
		{"limit",     required_argument, nullptr, 'n'},
		{"last",      required_argument, nullptr, 'n'},
		{"color",     optional_argument, nullptr, OPT_COLOR},
		{"colour",    optional_argument, nullptr, OPT_COLOR},
		{"since",     required_argument, nullptr, OPT_SINCE},
		{"until",     required_argument, nullptr, OPT_UNTIL},
		{"tsince",    required_argument, nullptr, OPT_SINCE},
		{"tuntil",    required_argument, nullptr, OPT_UNTIL},
		{"end",       required_argument, nullptr, OPT_END},
		{"dec",       required_argument, nullptr, 'e'},
		{"seconds",   no_argument,       nullptr, 's'},
		{"power",     no_argument,       nullptr, 'p'},
		{"kernel",    no_argument,       nullptr, 'k'},
		{"bootid",    no_argument,       nullptr, 'b'},
		{"file",      required_argument, nullptr, 'f'},
		{"silent",    no_argument,       nullptr, 'x'},
		{"graceful",  no_argument,       nullptr, 'g'},
		{"version",   no_argument,       nullptr, 'v'},
		{"help",      no_argument,       nullptr, 'h'},
		{nullptr,     0,                 nullptr, 0}
	};

	int opt, version_count = 0;

	while ((opt = getopt_long(argc, argv, "Ctlcj1F:D:o:rn:e:spkbf:xgvh", long_opts, nullptr)) != -1) {
		switch (opt) {
		case 'C':
			opts.format = FORMAT_COMPAT;
			format_count++;
			break;
		case 't':
			opts.format = FORMAT_TABLE;
			format_count++;
			break;
		case 'l':
			opts.format = FORMAT_LIST;
			format_count++;
			break;
		case 'c':
			opts.format = FORMAT_CSV;
			format_count++;
			break;
		case 'j':
			opts.format = FORMAT_JSON;
			format_count++;
			break;
		case '1':
			opts.format = FORMAT_ONELINE;
			format_count++;
			break;
		case 'F':
			if (!parse_format(optarg, &opts.format)) {
				fprintf(stderr, "Invalid format: %s (expected default, compat, table, list, csv, json, oneline)\n",
					optarg);
				return 1;
			}
			format_count++;
			break;
		case 'D':
			if (strcmp(optarg, "\\t") == 0 || strcmp(optarg, "tab") == 0) {
				opts.delimiter = '\t';
			} else if (strlen(optarg) == 1 && optarg[0] != '\n' && optarg[0] != '\r' && optarg[0] != '"') {
				opts.delimiter = optarg[0];
			} else {
				fprintf(stderr, "Invalid delimiter: %s (expected a single character or '\\t')\n",
					optarg);
				return 1;
			}
			break;
		case 'o':
			if (!parse_sort_order(optarg, &order)) {
				fprintf(stderr, "Invalid order: %s (expected startup/s, uptime/u, downtime/d, end/e)\n",
					optarg);
				return 1;
			}
			break;
		case 'r':
			opts.reverse_mode = true;
			break;
		case 'n': {
			char *endptr = nullptr;

			errno = 0;
			unsigned long long val = strtoull(optarg, &endptr, 10);

			if (errno == ERANGE || *optarg == '\0' || *endptr != '\0' ||
				   optarg[0] == '-' || val == 0 || val > SIZE_MAX) {
				fprintf(stderr, "Invalid limit value: %s (expected positive integer)\n", optarg);
				return 1;
			}
			limit_n = (size_t)val;
			has_limit = true;
			break;
		}
		case OPT_COLOR:
			if (optarg) {
				if (!parse_color_mode(optarg, &color_opt)) {
					fprintf(stderr, "Invalid --color value: %s (expected auto, always, never)\n", optarg);
					return 1;
				}
			} else if (optind < argc && argv[optind][0] != '-' && parse_color_mode(argv[optind], &color_opt)) {
				optind++;
			} else {
				color_opt = COLOR_ALWAYS;
			}
			break;
		case OPT_SINCE:
			if (!parse_time_arg(optarg, now, &since)) {
				fprintf(stderr, "Invalid --since value: %s\n", optarg);
				return 1;
			}
			break;
		case OPT_UNTIL:
			if (!parse_time_arg(optarg, now, &until)) {
				fprintf(stderr, "Invalid --until value: %s\n", optarg);
				return 1;
			}
			break;
		case OPT_END:
			if (!parse_end_filter(optarg, &end_flt)) {
				fprintf(stderr, "Invalid --end status: %s (expected ok, bad, run)\n",
					optarg);
				return 1;
			}
			break;
		case 'e': {
			char *endptr = nullptr;

			errno = 0;
			long val = strtol(optarg, &endptr, 10);

			if (errno == ERANGE || *optarg == '\0' || *endptr != '\0' || val < 0 || val > MAX_DECIMALS) {
				fprintf(stderr, "Invalid decimal value: %s (expected 0-%d)\n",
					optarg, MAX_DECIMALS);
				return 1;
			}
			opts.decimals = (int)val;
			has_decimals = true;
			break;
		}
		case 's':
			opts.seconds_mode = true;
			break;
		case 'p':
			opts.power_mode = true;
			break;
		case 'k':
			opts.kernel_mode = true;
			break;
		case 'b':
			opts.bootid_mode = true;
			break;
		case 'f':
			db_path = optarg;
			break;
		case 'x':
			silent_mode = true;
			break;
		case 'g':
			graceful_mode = true;
			break;
		case 'v':
			version_count++;
			break;
		case 'h':
			print_help(argv[0]);
			return 0;
		default:
			return 1;
		}
	}

	if (optind < argc) {
		fprintf(stderr, "Unexpected argument: %s\n", argv[optind]);
		return 1;
	}

	if (format_count > 1) {
		fprintf(stderr, "Options -C, -t, -l, -c, -j, -1, and -F/--format are mutually exclusive\n");
		return 1;
	}

	if (!has_decimals && opts.format == FORMAT_COMPAT)
		opts.decimals = COMPAT_DECIMALS;

	if (since >= 0 && until >= 0 && since > until) {
		fprintf(stderr, "--since cannot be later than --until\n");
		return 1;
	}

	if (silent_mode || graceful_mode)
		return db_sync_and_load(db_path, true, graceful_mode, true, nullptr, nullptr) != 0;

	if (version_count > 0) {
		if (version_count > 1 && CUPTIME_BUILD[0] != '\0' && strcmp(CUPTIME_VERSION, CUPTIME_BUILD) != 0)
			printf("cuptime version %s (%s)\n", CUPTIME_VERSION, CUPTIME_BUILD);
		else
			printf("cuptime version %s\n", CUPTIME_VERSION);
		return 0;
	}

	struct boot_record *recs = nullptr;
	size_t count = 0;

	if (db_sync_and_load(db_path, false, false, opts.kernel_mode, &recs, &count) != 0)
		return 1;

	if (since >= 0 || until >= 0 || end_flt != END_FILTER_ALL)
		filter_records(&recs, &count, since, until, end_flt);

	if (order != ORDER_STARTUP) {
		sort_records(recs, count, order, opts.reverse_mode);
		opts.reverse_mode = false;
		if (has_limit)
			limit_records(recs, &count, limit_n, true);
	} else if (has_limit) {
		limit_records(recs, &count, limit_n, false);
	}

	opts.color_mode = resolve_color(color_opt, opts.format);

	switch (opts.format) {
	case FORMAT_TABLE:
		display_table(recs, count, &opts);
		break;
	case FORMAT_LIST:
		display_list(recs, count, &opts);
		break;
	case FORMAT_COMPAT:
		display_compat(recs, count, &opts);
		break;
	case FORMAT_CSV:
		display_csv(recs, count, &opts);
		break;
	case FORMAT_JSON:
		display_json(recs, count, &opts);
		break;
	case FORMAT_ONELINE:
		display_oneline(recs, count, &opts);
		break;
	case FORMAT_DEFAULT:
	default:
		display_compact(recs, count, &opts);
		break;
	}
	free(recs);
	return 0;
}
