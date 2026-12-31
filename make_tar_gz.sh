#!/bin/bash
set -euo pipefail

VERSION=$(grep -E '^pkgver=' arch/PKGBUILD | cut -d= -f2)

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

cd arch
updpkgsums
makepkg -si
