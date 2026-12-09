#!/bin/bash
set -euo pipefail

VERSION="1.2.3"

make clean
rm -rf arch/src arch/pkg arch/cuptime-*.tar.gz arch/*.pkg.tar.*

tar --exclude='./arch/src' \
    --exclude='./arch/pkg' \
    --exclude='./arch/*.tar.*' \
    --exclude='./.git' \
    --transform "s,^\.,cuptime-${VERSION}," \
    -czf "arch/cuptime-${VERSION}.tar.gz" .

cd arch
updpkgsums
makepkg -si
