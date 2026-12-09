#!/bin/bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: $0 <version>   (e.g. $0 1.2.1)"
    exit 1
fi

VERSION="$1"
TAG="v${VERSION}"

# 1. Sicherstellen, dass keine uncommitteten Änderungen herumliegen
if [[ -n "$(git status --porcelain)" ]]; then
    echo "Error: Working tree is not clean. Commit or stash your changes first."
    exit 1
fi

echo "==> Bumping version to ${VERSION}..."

# 2. Versionsnummern in allen relevanten Dateien aktualisieren
sed -i -E "s/^static constexpr char CUPTIME_VERSION\[\] = \".*\";/static constexpr char CUPTIME_VERSION[] = \"${VERSION}\";/" cuptime.h
sed -i -E "s/^pkgver=.*/pkgver=${VERSION}/" arch/PKGBUILD
sed -i -E "s/^pkgrel=.*/pkgrel=1/" arch/PKGBUILD
sed -i -E "s/cuptime-[0-9]+\.[0-9]+\.[0-9]+\.tar\.gz/cuptime-${VERSION}.tar.gz/g" make_tar_gz.sh .github/workflows/build.yml

# 3. Sauberes Quellcode-Tarball bauen (mit passendem Ordnernamen cuptime-VERSION)
make clean
rm -rf arch/src arch/pkg arch/*.tar.* arch/*.pkg.tar.*
tar --exclude='./arch/src' \
    --exclude='./arch/pkg' \
    --exclude='./arch/*.tar.*' \
    --exclude='./.git' \
    --transform "s,^\.,cuptime-${VERSION}," \
    -czf "arch/cuptime-${VERSION}.tar.gz" .

# 4. SHA256-Prüfsumme & .SRCINFO im arch/-Ordner aktualisieren
(
    cd arch
        SUM=$(sha256sum "cuptime-${VERSION}.tar.gz" | awk '{print $1}')
        sed -i -E "s/^sha256sums=\(.*\)/sha256sums=('${SUM}')/" PKGBUILD
    makepkg --printsrcinfo > .SRCINFO
)

# 5. Git-Commit und annotierten Tag erstellen
git add cuptime.h arch/PKGBUILD arch/.SRCINFO make_tar_gz.sh .github/workflows/build.yml
git commit -m "Release ${TAG}"
git tag -a "${TAG}" -m "Release ${TAG}"

echo ""
echo "Done! Release ${TAG} is ready."
echo "Next steps:"
echo "  1. Build & install local pkg:  cd arch && makepkg -si"
echo "  2. Push to GitHub:             git push origin main --tags"
