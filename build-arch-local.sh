#!/bin/bash
# SPDX-License-Identifier: MIT
set -euo pipefail

ORIG_PKGVER=$(grep -E '^pkgver=' arch/PKGBUILD | cut -d= -f2)

# Generate Git version:
# - Clean at tag:   1.6.0
# - Clean past tag: 1.6.0.r3.g94566b5
# - Uncommitted:    1.6.0.r3.g94566b5.dirty.202612311205
GIT_DESC=$(git describe --tags --long --dirty --match 'v*' 2>/dev/null || true)
if [[ "$GIT_DESC" =~ ^v([^-]+)-([0-9]+)-g([0-9a-f]+)(-dirty)?$ ]]; then
	BASE_VER="${BASH_REMATCH[1]}"
	COMMITS="${BASH_REMATCH[2]}"
	HASH="${BASH_REMATCH[3]}"
	IS_DIRTY="${BASH_REMATCH[4]}"

	# Also mark as dirty if there are untracked files
	if [[ -z "$IS_DIRTY" && -n "$(git status --porcelain 2>/dev/null)" ]]; then
		IS_DIRTY="-dirty"
	fi

	if [[ "$COMMITS" -eq 0 && -z "$IS_DIRTY" ]]; then
		DEV_PKGVER="${BASE_VER}"
	else
		DEV_PKGVER="${BASE_VER}.r${COMMITS}.g${HASH}"
		if [[ -n "$IS_DIRTY" ]]; then
			DEV_PKGVER="${DEV_PKGVER}.dirty.$(date +%Y%m%d%H%M)"
		fi
	fi
else
	DEV_PKGVER="${ORIG_PKGVER}.r$(git rev-list --count HEAD 2>/dev/null || echo 0).g$(git rev-parse --short HEAD 2>/dev/null || echo unknown)"
fi

# Restore arch/PKGBUILD to its original state on exit (even on errors)
cleanup() {
	sed -i -E "s/^pkgver=.*/pkgver=${ORIG_PKGVER}/" arch/PKGBUILD
}
trap cleanup EXIT

make clean
rm -rf arch/src arch/pkg arch/*.tar.* arch/*.pkg.tar.*

tar --exclude='./arch/src' \
	--exclude='./arch/pkg' \
	--exclude='./arch/*.tar.*' \
	--exclude='./debian' \
	--exclude='./dist' \
	--exclude='./*.deb' \
	--exclude='./nix' \
	--exclude='./flake.nix' \
	--exclude='./flake.lock' \
	--exclude='./.git' \
	--exclude='./.gitea' \
	--exclude='./.github' \
	--exclude='./.vscode' \
	--transform "s,^\.,cuptime-${DEV_PKGVER}," \
	-czf "arch/cuptime-${DEV_PKGVER}.tar.gz" .

sed -i -E "s/^pkgver=.*/pkgver=${DEV_PKGVER}/" arch/PKGBUILD

(
	cd arch
	BUILD_INFO="${DEV_PKGVER}" makepkg -si --skipchecksums
)
