#!/bin/bash
set -e

make clean
rm -rf arch/src arch/pkg arch/cuptime-*.tar.gz arch/*.pkg.tar.*

tar --exclude='./arch/src' \
    --exclude='./arch/pkg' \
    --exclude='./arch/*.tar.*' \
    --exclude='./.git' \
    --transform 's,^\.,cuptime,' \
    -czf arch/cuptime-1.2.1.tar.gz .

cd arch
makepkg -si
