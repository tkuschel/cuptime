# cuptime

[![Build & Test](https://github.com/tkuschel/cuptime/actions/workflows/build-and-test.yml/badge.svg?branch=master)](https://github.com/tkuschel/cuptime/actions/workflows/build-and-test.yml)
[![GitHub Release](https://img.shields.io/github/v/release/tkuschel/cuptime)](https://github.com/tkuschel/cuptime/releases/latest)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A fast, lightweight, zero-dependency* C replacement for [tuptime](https://github.com/rfmoz/tuptime) that tracks historical and statistical system uptime, shutdowns, and downtime on Linux.

*\*Only links against standard `libc` and `libsqlite3`.*

---

## Performance Benchmark

Written in pure C23 without a Python interpreter overhead, `cuptime` executes **up to 53x faster** and uses **80% less memory** than `tuptime` (measured with [`hyperfine`](https://github.com/sharkdp/hyperfine) on Arch Linux, AMD Ryzen AI 9 HX 370, 611 boot records):

| Benchmark Scenario | `tuptime` (Python) | `cuptime` (C23) | Improvement |
| :--- | :---: | :---: | :---: |
| **Warm Cache — Summary** (`tuptime` vs. `cuptime -C`) | `56.4 ms` / `20.3 MiB` | **`1.1 ms` / `4.1 MiB`** | **53.0x faster** (`-80%` RAM) |
| **Warm Cache — Table** (`tuptime -t` vs. `cuptime -t`) | `54.0 ms` / `20.3 MiB` | **`1.2 ms` / `3.9 MiB`** | **44.3x faster** (`-81%` RAM) |
| **Cold Cache — Summary** (`drop_caches`, `-C`) | `111.4 ms` / `19.8 MiB` | **`8.9 ms` / `4.0 MiB`** | **12.6x faster** (`-80%` RAM) |

<details>
<summary>Detailed <code>hyperfine</code> statistics (mean ± σ, min … max)</summary>

* **Warm Cache (`tuptime` vs. `cuptime -C`):** `56.4 ms ± 6.5 ms` (`47.2` … `68.3 ms`) vs. **`1.1 ms ± 0.2 ms`** (`0.8` … `3.0 ms`)
* **Warm Cache (`tuptime -t` vs. `cuptime -t`):** `54.0 ms ± 10.2 ms` (`37.9` … `75.8 ms`) vs. **`1.2 ms ± 0.2 ms`** (`0.8` … `2.7 ms`)
* **Cold Cache (`tuptime` vs. `cuptime -C`):** `111.4 ms ± 12.4 ms` (`101.3` … `150.1 ms`) vs. **`8.9 ms ± 0.2 ms`** (`8.5` … `9.4 ms`)

</details>

---

## Features

- **100% SQLite Schema Compatible:** Uses the exact same database schema (`tuptime` table) as `tuptime` — migrate your existing history with a simple file copy.
- **Compact Default Output:** Clean, concise summary designed for quick terminal checks or shell prompts.
- **1:1 `tuptime` Compatibility Mode (`-C`):** Reproduces the exact output layout, rounding, and calculations of `tuptime`.
- **Suspend & Sleep Tracking:** Distinguishes active running time (`CLOCK_MONOTONIC`) from total boot time (`CLOCK_BOOTTIME`) to calculate sleep duration.
- **Crash Detection:** Automatically flags ungraceful shutdowns (power loss, kernel panic) as `BAD` on the next boot while preserving last-known timestamps for accurate downtime calculation.
- **Unprivileged Live Reads:** Any user can run `cuptime` read-only without `sudo`; live session metrics are calculated on the fly from kernel clocks.

---

## Usage Examples

### Compact Default View
```text
$ cuptime
Startups:  542 (527 ok, 14 bad) since 2025-11-17 16:43:21
Current:   2h 56m 45s (2h 56m 45s run, 0s sleep) since 2026-12-08 20:38:16
Uptime:    35.79% (138d 05h 47m 24s) | avg 6h 07m 17s | max 2d 14h 48m 06s
Downtime:  64.21% (248d 01h 04m 16s) | avg 11h 00m 14s | max 35d 16h 22m 48s
```

### Table View (`-t`)
```text
$ cuptime -t
No.  Startup Date              Uptime  Shutdown Date        End     Downtime
  1  2025-11-17 16:43:21  12h 00m 10s  2025-11-18 04:43:31  OK             -
  2  2025-11-18 19:12:04   3h 15m 08s  2025-11-18 22:27:12  OK   14h 28m 33s
...
542  2026-12-08 20:38:16   2h 56m 45s  Running              RUN      21m 09s
```

### `tuptime` Compatibility Mode (`-C`) & Custom Precision (`-e`)
```bash
# Exact tuptime-compatible summary, equals tuptime version 5.2.7
cuptime -C

# High-precision percentages (up to 12 decimal places)
cuptime -e 12

# Table view with power (running/sleeping) and kernel info
cuptime -t -p -k
```

### CSV Export (`-c`, `--format csv`)
```text
$ cuptime --format csv -D ';' -p
No.;Startup Date;Uptime;Shutdown Date;End;Downtime;Running;Sleeping
1;2025-11-17 16:43:21;12h 00m 10s;2025-11-18 04:43:31;OK;-;12h 00m 10s;0s
2;2025-11-18 19:12:04;3h 15m 08s;2025-11-18 22:27:12;OK;14h 28m 33s;3h 15m 08s;0s
...
542;2026-12-08 20:38:16;2h 56m 45s;Running;RUN;21m 09s;2h 56m 45s;0s
```

### JSON Export (`-j`, `--format json`)
```bash
# Export summary and boot history as JSON (with raw seconds for jq)
cuptime -j -s -p -k | jq '.summary, .records[-1]'
```

### Time & Status Filtering (`--since`, `--until`, `--end`)
```bash
# Summary for the last 7 days
cuptime --since 7d

# Table view for a specific date range (newest entries first)
cuptime -t -r --since "2026-12-01 08:30:00" --until 2026-12-15

# List only ungraceful shutdowns (crashes / power losses)
cuptime -t --end bad
```

### CLI Options

| Flag | Long Option | Description |
| :--- | :--- | :--- |
| `-C` | `--compat` | Output summary in 1:1 `tuptime`-compatible format |
| `-t` | `--table` | Print all boot records as a formatted table |
| `-l` | `--list` | Print all boot records as a detailed chronological list |
| `-c` | `--csv` | Output all boot records as CSV (alias for `--format csv`) |
| `-j` | `--json` | Output summary and boot records as JSON (alias for `--format json`) |
| `-1` | `--oneline` | Output a compact single-line summary (alias for `--format oneline`) |
| `-F <fmt>` | `--format <fmt>` | Output format: `default`, `compat`, `table`, `list`, `csv`, `json`, `oneline` |
| `-D <char>` | `--delimiter <char>` | CSV field delimiter (default: `,`, supports `\t`) |
| `-o` | `--order <field>` | Sort boot records by `startup` (`s`, default), `uptime` (`u`), `downtime` (`d`), or `end` (`e`) |
| `-r` | `--reverse` | Reverse output order (newest entries first) |
| `-n <N>` | `--limit <N>` | Show only the last `N` boot records (alias: `--last`) |
| | `--color[=WHEN]` | Colorize terminal output: `auto` (default), `always`, or `never` (alias: `--colour`; respects `NO_COLOR`) |
| | `--since <time>` | Filter records starting at Unix timestamp, ISO date (`YYYY`, `YYYY-MM`, `YYYY-MM-DD`), or relative offset (`7d`, `2w`, `6M`, `1y`, `24h`) (alias: `--tsince`) |
| | `--until <time>` | Filter records up to Unix timestamp, ISO date, or relative offset (alias: `--tuntil`) |
| | `--end <status>` | Filter by shutdown status: `ok`, `bad`, or `run` |
| `-e <N>` | `--dec <N>` | Set decimal precision for percentages (`0`–`12`, default: `3`, `2` in compat mode) |
| `-s` | `--seconds` | Display all durations and timestamps as raw Unix seconds |
| `-p` | `--power` | Include active (`running`) and `sleeping` time breakdown |
| `-k` | `--kernel` | Include kernel information (`sysname-release-machine`) |
| `-b` | `--bootid` | Include kernel boot UUIDs |
| `-f <path>` | `--file <path>` | Specify custom SQLite database path (default: `/var/lib/cuptime/cuptime.db`) |
| `-x` | `--silent` | Update database silently without output (used by `systemd` timer) |
| `-g` | `--graceful` | Record a clean shutdown (`endst = 1`) and exit |
| `-v` | `--version` | Show version information |
| `-h` | `--help` | Show help message |

---

## Building & Installation

### Dependencies
- C23-capable compiler (`gcc >= 14` or `clang >= 18`)
- `make`
- `sqlite` (`libsqlite3` headers and library)

### Debian / Raspberry Pi OS (`.deb`)
Prebuilt `.deb` packages for `amd64` and `arm64` (Raspberry Pi) are attached to every [GitHub Release](https://github.com/tkuschel/cuptime/releases).

Download and install the latest release directly via `curl` and `apt` (automatically detects `amd64` or `arm64`):
```bash
ARCH=$(dpkg --print-architecture) && \
TAG=$(curl -fsSLI -o /dev/null -w '%{url_effective}' https://github.com/tkuschel/cuptime/releases/latest | awk -F/ '{print $NF}') && \
curl -fL "https://github.com/tkuschel/cuptime/releases/download/${TAG}/cuptime_${TAG#v}_${ARCH}.deb" -o "/tmp/cuptime_${TAG#v}_${ARCH}.deb" && \
sudo apt install -y "/tmp/cuptime_${TAG#v}_${ARCH}.deb" && \
rm -f "/tmp/cuptime_${TAG#v}_${ARCH}.deb"
```

Alternatively, download the package manually from the release page and install it via `apt`:
```bash
sudo apt install ./cuptime_*_amd64.deb   # or arm64 for Raspberry Pi
```
The package automatically creates the `cuptime` system user, sets up `/var/lib/cuptime`, and installs, enables, and starts the `systemd` units.

To check the status or manually manage the `systemd` units:
```bash
systemctl status cuptime.timer
sudo systemctl enable --now cuptime.service cuptime.timer
```

To build the `.deb` package locally from source:
```bash
sudo apt install build-essential debhelper libsqlite3-dev
dpkg-buildpackage -us -uc -b
sudo apt install ../cuptime_*.deb
```

### Arch Linux (`PKGBUILD`)
An Arch Linux `PKGBUILD` along with `sysusers.d` and `tmpfiles.d` configurations is included in `arch/`:
```bash
./build-arch-local.sh
```
This builds the package, creates the `cuptime` system user, sets up `/var/lib/cuptime`, and installs the `systemd` service and timer.

Enable and start the `systemd` units:
```bash
sudo systemctl enable --now cuptime.service cuptime.timer
```

### NixOS (flake)
Add the flake as an input and import its module:
```nix
{
  inputs.cuptime.url = "github:tkuschel/cuptime";

  outputs = { nixpkgs, cuptime, ... }: {
    nixosConfigurations.myhost = nixpkgs.lib.nixosSystem {
      modules = [
        ./configuration.nix
        cuptime.nixosModules.default
        { services.cuptime.enable = true; }
      ];
    };
  };
}
```
This installs `cuptime`, creates the `cuptime` system user, and enables the `systemd` units. The database is stored in `/var/lib/cuptime`.

The database is synced every 5 minutes. To change that, set a [calendar event](https://www.freedesktop.org/software/systemd/man/latest/systemd.time.html#Calendar%20Events), and optionally how much it may be delayed:
```nix
{
  services.cuptime.timer.onCalendar = "hourly";
  services.cuptime.timer.accuracySec = "1min";
}
```

To only run `cuptime` without installing it, use `nix run github:tkuschel/cuptime`.

### Build from Source
```bash
make
sudo make PREFIX=/usr install
```

`make install` also installs shell completions for **Bash**, **Zsh**, and **Fish**.

> **Note for Zsh / Oh My Zsh users:** If tab completion does not trigger immediately after installation, clear your Zsh completion cache once and reload the shell:
> ```bash
> find ~ ~/.cache/oh-my-zsh -maxdepth 1 -name '*zcompdump*' -delete 2>/dev/null; exec zsh
> ```

Create the dedicated `cuptime` system user, prepare `/var/lib/cuptime`, and enable the `systemd` units:
```bash
sudo useradd -r -s /usr/bin/nologin -d /var/lib/cuptime -m cuptime
sudo chmod 755 /var/lib/cuptime
sudo systemctl enable --now cuptime.service cuptime.timer
```

---

## Migrating from `tuptime`

To keep all your historical boot records when switching from `tuptime` to `cuptime`:

```bash
# 1. Stop and disable the old tuptime units
sudo systemctl disable --now tuptime-sync.timer tuptime.service

# 2. Copy your existing database
sudo mkdir -p /var/lib/cuptime
sudo cp -p /var/lib/tuptime/tuptime.db /var/lib/cuptime/cuptime.db
sudo chown -R cuptime:cuptime /var/lib/cuptime
sudo chmod 755 /var/lib/cuptime
sudo chmod 644 /var/lib/cuptime/cuptime.db

# 3. Enable and start cuptime
sudo systemctl enable --now cuptime.service cuptime.timer
```

---

## License

This project is licensed under the [MIT License](LICENSE).
