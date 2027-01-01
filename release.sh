#!/bin/bash
# SPDX-License-Identifier: MIT
set -euo pipefail

RELEASE_BRANCH="master"
DRY_RUN=false
VERSION=""

for arg in "$@"; do
	case "$arg" in
		--dry-run)
			DRY_RUN=true
			;;
		-h|--help)
			echo "Usage: $0 [--dry-run] <version>   (e.g. $0 1.6.1)"
			exit 0
			;;
		-*)
			echo "Error: Unknown option '$arg'"
			echo "Usage: $0 [--dry-run] <version>   (e.g. $0 1.6.1)"
			exit 1
			;;
		*)
			if [[ -n "$VERSION" ]]; then
				echo "Error: Multiple versions specified."
				exit 1
			fi
			VERSION="$arg"
			;;
	esac
done

if [[ -z "$VERSION" ]]; then
	echo "Usage: $0 [--dry-run] <version>   (e.g. $0 1.6.1)"
	exit 1
fi

TAG="v${VERSION}"
CURRENT_BRANCH=$(git rev-parse --abbrev-ref HEAD)

if [[ "$DRY_RUN" == true ]]; then
	echo "============================================================"
	echo " DRY-RUN MODE: No files, git tags, or GitHub releases will"
	echo "               be modified or pushed! (Branch: ${CURRENT_BRANCH})"
	echo "============================================================"
fi

# 0. Check if gh is installed and authenticated (skipped in dry-run)
if [[ "$DRY_RUN" == false ]]; then
	if ! command -v gh >/dev/null 2>&1; then
		echo "Error: 'gh' (GitHub CLI) is not installed."
		read -r -p "Do you want to install it now (sudo pacman -S github-cli)? [y/N] " answer
		if [[ "$answer" =~ ^[yY]$ ]]; then
			sudo pacman -S --needed github-cli
		else
			echo "Aborted. Please install 'github-cli' manually to continue."
			exit 1
		fi
	fi

	if ! gh auth status >/dev/null 2>&1; then
		echo "Error: You are not logged in to GitHub."
		read -r -p "Do you want to log in now (gh auth login)? [y/N] " login_answer
		if [[ "$login_answer" =~ ^[yY]$ ]]; then
			gh auth login
		else
			echo "Aborted. Authentication required."
			exit 1
		fi
	fi

	# 1. Ensure we are on ${RELEASE_BRANCH} i.e. master, working tree is clean, and tag does not exist yet
	if [[ "$CURRENT_BRANCH" != "${RELEASE_BRANCH}" ]]; then
		echo "Error: Releases must be run from '${RELEASE_BRANCH}' (currently on '${CURRENT_BRANCH}')."
		exit 1
	fi

	if [[ -n "$(git status --porcelain)" ]]; then
		echo "Error: Working tree is not clean. Commit or stash your changes first."
		exit 1
	fi

	if git rev-parse -q --verify "refs/tags/${TAG}" >/dev/null; then
		echo "Error: Tag '${TAG}' already exists. Please choose a new version."
		exit 1
	fi
fi

echo "==> Bumping version to ${VERSION}..."
MAN_DATE=$(LC_ALL=C date +"%B %Y")
DEB_DATE=$(LC_ALL=C date -R)

if [[ "$DRY_RUN" == true ]]; then
	echo "[dry-run] Would update cuptime.h -> CUPTIME_VERSION = \"${VERSION}\""
	echo "[dry-run] Would update cuptime.1 -> \"${MAN_DATE}\" \"cuptime ${VERSION}\""
	echo "[dry-run] Would update arch/PKGBUILD -> pkgver=${VERSION}, pkgrel=1"
	echo "[dry-run] Would prepend version ${VERSION} (${DEB_DATE}) to debian/changelog"
else
	# 2. Update version numbers across all relevant project files
	sed -i -E "s/^static constexpr char CUPTIME_VERSION\[\] = \".*\";/static constexpr char CUPTIME_VERSION[] = \"${VERSION}\";/" cuptime.h
	sed -i -E "s/^(\.TH CUPTIME 1 \")[^\"]*(\" \"cuptime )[^\"]*(\".*)/\1${MAN_DATE}\2${VERSION}\3/" cuptime.1
	sed -i -E "s/^pkgver=.*/pkgver=${VERSION}/" arch/PKGBUILD
	sed -i -E "s/^pkgrel=.*/pkgrel=1/" arch/PKGBUILD

	{
		echo "cuptime (${VERSION}) unstable; urgency=medium"
		echo ""
		echo "  * Release ${VERSION}."
		echo ""
		echo " -- Thomas Kuschel <oe1tkt@gmail.com>  ${DEB_DATE}"
		echo ""
		cat debian/changelog
	} > debian/changelog.tmp && mv debian/changelog.tmp debian/changelog
fi

# 3. Build a clean source tarball (with root directory cuptime-VERSION)
echo "==> Building source tarball arch/cuptime-${VERSION}.tar.gz..."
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
	--transform "s,^\.,cuptime-${VERSION}," \
	-czf "arch/cuptime-${VERSION}.tar.gz" .

SUM=$(sha256sum "arch/cuptime-${VERSION}.tar.gz" | awk '{print $1}')
echo "==> Calculated SHA256: ${SUM}"

# 4. Update SHA256 checksum & .SRCINFO inside the arch/ directory
if [[ "$DRY_RUN" == true ]]; then
	echo "[dry-run] Would write sha256sums=('${SUM}') into arch/PKGBUILD"
	echo "[dry-run] Would regenerate arch/.SRCINFO via makepkg --printsrcinfo"
	echo "[dry-run] Cleaning up temporary tarball arch/cuptime-${VERSION}.tar.gz..."
	rm -f "arch/cuptime-${VERSION}.tar.gz"
else
	(
		cd arch
		sed -i -E "s/^sha256sums=\(.*\)/sha256sums=('${SUM}')/" PKGBUILD
		makepkg --printsrcinfo > .SRCINFO
	)
fi

# 5. Create Git commit and annotated tag
if [[ "$DRY_RUN" == true ]]; then
	echo "[dry-run] Would run: git add cuptime.h cuptime.1 arch/PKGBUILD arch/.SRCINFO debian/changelog"
	echo "[dry-run] Would run: git commit -m \"Release ${TAG}\""
	echo "[dry-run] Would run: git tag -a \"${TAG}\" -m \"Release ${TAG}\""
else
	git add cuptime.h cuptime.1 arch/PKGBUILD arch/.SRCINFO debian/changelog
	git commit -m "Release ${TAG}"
	git tag -a "${TAG}" -m "Release ${TAG}"
fi

# 6. Push ${RELEASE_BRANCH} (i.e. master) and tag, create GitHub Release, then clean up temporary tarball
if [[ "$DRY_RUN" == true ]]; then
	echo "[dry-run] Would run: git push origin ${RELEASE_BRANCH}"
	echo "[dry-run] Would run: git push origin \"${TAG}\""
	echo "[dry-run] Would run: gh release create \"${TAG}\" \"arch/cuptime-${VERSION}.tar.gz\" --target ${RELEASE_BRANCH} --title \"Release ${TAG}\" --generate-notes"
	echo "==> Dry-run completed successfully. Nothing was changed."
else
	echo "==> Pushing ${RELEASE_BRANCH} and tag ${TAG} to GitHub..."
	git push origin "${RELEASE_BRANCH}"
	git push origin "${TAG}"

	gh release create "${TAG}" "arch/cuptime-${VERSION}.tar.gz" \
		--target "${RELEASE_BRANCH}" \
		--title "Release ${TAG}" \
		--generate-notes

	rm -f "arch/cuptime-${VERSION}.tar.gz"
	echo "Release ${TAG} uploaded to GitHub!"
fi
