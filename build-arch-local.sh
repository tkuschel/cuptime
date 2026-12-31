#!/bin/bash
set -euo pipefail

VERSION=$(grep -E '^pkgver=' arch/PKGBUILD | cut -d= -f2)
ORIG_PKGREL=$(grep -E '^pkgrel=' arch/PKGBUILD | cut -d= -f2)

# Git-Suffix für lokale Dev-Builds erzeugen (z. B. 1.git.3.g103e602 oder 1.git.3.g103e602.dirty)
GIT_DESC=$(git describe --tags --long --dirty 2>/dev/null || true)
if [[ "$GIT_DESC" =~ ^v[^-]+-([0-9]+)-g([0-9a-f]+)(-dirty)?$ ]]; then
	COMMITS="${BASH_REMATCH[1]}"
	HASH="${BASH_REMATCH[2]}"
	DIRTY="${BASH_REMATCH[3]:+.dirty}"
	if [[ "$COMMITS" -gt 0 || -n "$DIRTY" ]]; then
		DEV_PKGREL="${ORIG_PKGREL}.git.${COMMITS}.g${HASH}${DIRTY}"
	else
		DEV_PKGREL="${ORIG_PKGREL}"
	fi
else
	DEV_PKGREL="${ORIG_PKGREL}.git"
fi

# Beim Beenden (auch bei Fehlern) arch/PKGBUILD wieder in den ursprünglichen Zustand zurücksetzen
cleanup() {
	sed -i -E "s/^pkgrel=.*/pkgrel=${ORIG_PKGREL}/" arch/PKGBUILD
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
    --exclude='./.git' \
    --exclude='./.gitea' \
    --exclude='./.github' \
    --exclude='./.vscode' \
    --transform "s,^\.,cuptime-${VERSION}," \
    -czf "arch/cuptime-${VERSION}.tar.gz" .

sed -i -E "s/^pkgrel=.*/pkgrel=${DEV_PKGREL}/" arch/PKGBUILD

(
	cd arch
	makepkg -si --skipchecksums
)
