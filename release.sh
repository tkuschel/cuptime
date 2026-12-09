#!/bin/bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
	echo "Usage: $0 <version>   (e.g. $0 1.2.3)"
	exit 1
fi

# 0. Check if gh is installed and authenticated
if ! command -v gh >/dev/null 2>&1; then
	echo "Error: 'gh' (GitHub CLI) is not installed."
	read -p "Do you want to install it now (sudo pacman -S github-cli)? [y/N] " answer
	if [[ "$answer" =~ ^[yY]$ ]]; then
		sudo pacman -S --needed github-cli
	else
		echo "Aborted. Please install 'github-cli' manually to continue."
		exit 1
	fi
fi

if ! gh auth status >/dev/null 2>&1; then
	echo "Error: You are not logged in to GitHub."
	read -p "Do you want to log in now (gh auth login)? [y/N] " login_answer
	if [[ "$login_answer" =~ ^[yY]$ ]]; then
		gh auth login
	else
		echo "Aborted. Authentication required."
		exit 1
	fi
fi

VERSION="$1"
TAG="v${VERSION}"

# 1. Ensure there are no uncommitted changes in the working tree
if [[ -n "$(git status --porcelain)" ]]; then
	echo "Error: Working tree is not clean. Commit or stash your changes first."
	exit 1
fi

echo "==> Bumping version to ${VERSION}..."

# 2. Update version numbers across all relevant project files
MAN_DATE=$(LC_ALL=C date +"%B %Y")
sed -i -E "s/^static constexpr char CUPTIME_VERSION\[\] = \".*\";/static constexpr char CUPTIME_VERSION[] = \"${VERSION}\";/" cuptime.h
sed -i -E "s/^(\.TH CUPTIME 1 \")[^\"]*(\" \"cuptime )[^\"]*(\".*)/\1${MAN_DATE}\2${VERSION}\3/" cuptime.1
sed -i -E "s/^pkgver=.*/pkgver=${VERSION}/" arch/PKGBUILD
sed -i -E "s/^pkgrel=.*/pkgrel=1/" arch/PKGBUILD
sed -i -E "s/^VERSION=\".*\"/VERSION=\"${VERSION}\"/" make_tar_gz.sh
# sed -i -E "s/cuptime-[0-9]+\.[0-9]+\.[0-9]+\.tar\.gz/cuptime-${VERSION}.tar.gz/g" make_tar_gz.sh .github/workflows/build.yml

# 3. Build a clean source tarball (with root directory cuptime-VERSION)
make clean
rm -rf arch/src arch/pkg arch/*.tar.* arch/*.pkg.tar.*
tar --exclude='./arch/src' \
	--exclude='./arch/pkg' \
	--exclude='./arch/*.tar.*' \
	--exclude='./.git' \
	--transform "s,^\.,cuptime-${VERSION}," \
	-czf "arch/cuptime-${VERSION}.tar.gz" .

# 4. Update SHA256 checksum & .SRCINFO inside the arch/ directory
(
	cd arch
	SUM=$(sha256sum "cuptime-${VERSION}.tar.gz" | awk '{print $1}')
	sed -i -E "s/^sha256sums=\(.*\)/sha256sums=('${SUM}')/" PKGBUILD
	makepkg --printsrcinfo > .SRCINFO
)

# 5. Create Git commit and annotated tag
git add cuptime.h cuptime.1 arch/PKGBUILD arch/.SRCINFO make_tar_gz.sh
git commit -m "Release ${TAG}"
git tag -a "${TAG}" -m "Release ${TAG}"

# 6. Push to GitHub and upload release tarball asset
echo "==> Pushing to GitHub and creating release ${TAG}..."
git push origin main --tags

gh release create "${TAG}" "arch/cuptime-${VERSION}.tar.gz" \
	--title "Release ${TAG}" \
	--generate-notes
echo "Release ${TAG} uploaded to GitHub!"
