// SPDX-License-Identifier: MIT
#include "cuptime.h"
#include <errno.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_help(const char *prog)
{
	printf("Usage: %s [OPTIONS]\n\n"
		"Fast, lightweight C system uptime tracker compatible with tuptime.\n\n"
		"Options:\n"
		"  -C, --compat             Output summary in 1:1 tuptime-compatible format\n"
		"  -t, --table              Print all boot records as a formatted table\n"
		"  -l, --list               Print all boot records as a chronological list\n"
		"  -c, --csv                Output all boot records as CSV (alias for --format csv)\n"
		"  -F, --format <fmt>       Output format: default, compat, table, list, csv\n"
		"  -D, --delimiter <char>   CSV field delimiter (default: ',', supports '\\t')\n"
		"  -r, --reverse            Reverse output order (newest entries first)\n"
		"  -e, --dec <N>            Decimal places for percentages (0-%d, default: %d)\n"
		"  -s, --seconds            Display durations and timestamps as raw seconds\n"
		"  -p, --power              Include active (running) and sleeping breakdown\n"
		"  -k, --kernel             Include kernel information (sysname-release-machine)\n"
		"  -b, --bootid             Include kernel boot UUIDs\n"
		"  -f, --file <path>        Database file path (default: %s)\n"
		"  -x, --silent             Update database silently without output\n"
		"  -g, --graceful           Record a clean shutdown (endst = 1)\n"
		"  -v, --version            Show version information\n"
		"  -h, --help               Show help message\n",
		prog, MAX_DECIMALS, DEFAULT_DECIMALS, DEFAULT_DB);
}

static bool parse_format(const char *arg, OutputFormat *out_fmt)
{
	if (strcmp(arg, "default") == 0)
		*out_fmt = FORMAT_DEFAULT;
	else if (strcmp(arg, "compat") == 0)
		*out_fmt = FORMAT_COMPAT;
	else if (strcmp(arg, "table") == 0)
		*out_fmt = FORMAT_TABLE;
	else if (strcmp(arg, "list") == 0)
		*out_fmt = FORMAT_LIST;
	else if (strcmp(arg, "csv") == 0)
		*out_fmt = FORMAT_CSV;
	else
		return false;

	return true;
}

int main(int argc, char **argv)
{
	const char *db_path = DEFAULT_DB;
	bool silent_mode = false;
	bool graceful_mode = false;
	int format_count = 0;

	DisplayOptions opts = {
		.format = FORMAT_DEFAULT,
		.delimiter = ',',
		.decimals = DEFAULT_DECIMALS,
	};

	static const struct option long_opts[] = {
		{"compat",    no_argument,       nullptr, 'C'},
		{"table",     no_argument,       nullptr, 't'},
		{"list",      no_argument,       nullptr, 'l'},
		{"csv",       no_argument,       nullptr, 'c'},
		{"format",    required_argument, nullptr, 'F'},
		{"delimiter", required_argument, nullptr, 'D'},
		{"reverse",   no_argument,       nullptr, 'r'},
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

	int opt;

	while ((opt = getopt_long(argc, argv, "CtlrcF:D:e:spkbf:xgvh", long_opts, nullptr)) != -1) {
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
		case 'F':
			if (!parse_format(optarg, &opts.format)) {
				fprintf(stderr, "Invalid format: %s (expected default, compat, table, list, csv)\n",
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
		case 'r':
			opts.reverse_mode = true;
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
			printf("cuptime version %s\n", CUPTIME_VERSION);
			return 0;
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
		fprintf(stderr, "Options -C, -t, -l, -c, and -F/--format are mutually exclusive\n");
		return 1;
	}

	if (silent_mode || graceful_mode)
		return db_sync_and_load(db_path, true, graceful_mode, true, nullptr, nullptr) != 0;

	BootRecord *recs = nullptr;
	size_t count = 0;

	if (db_sync_and_load(db_path, false, false, opts.kernel_mode, &recs, &count) != 0)
		return 1;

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
	case FORMAT_DEFAULT:
	default:
		display_compact(recs, count, &opts);
		break;
	}

	free(recs);
	return 0;
}
