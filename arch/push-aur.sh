#!/bin/bash
set -euo pipefail

AUR_DIR="${HOME}/aur/cuptime"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# 1. AUR-Repository klonen, falls noch nicht vorhanden
if [[ ! -d "${AUR_DIR}/.git" ]]; then
    echo "==> Klone AUR-Repository nach ${AUR_DIR}..."
    mkdir -p "$(dirname "${AUR_DIR}")"
    git clone ssh://aur@aur.archlinux.org/cuptime.git "${AUR_DIR}"
fi

# 2. .SRCINFO frisch aus aktuellem PKGBUILD erzeugen & pruefen
cd "${SCRIPT_DIR}"
echo "==> Generiere .SRCINFO und pruefe PKGBUILD..."
makepkg --printsrcinfo > .SRCINFO
namcap PKGBUILD

# 3. Nur die 3 erlaubten AUR-Dateien ins lokale AUR-Repo kopieren
cp -f PKGBUILD .SRCINFO cuptime.install "${AUR_DIR}/"

# 4. Aenderungen pruefen, committen & ins AUR pushen
cd "${AUR_DIR}"
git add PKGBUILD .SRCINFO cuptime.install
if git diff --cached --quiet; then
    echo "==> Keine Aenderungen fuer das AUR vorhanden."
    exit 0
fi

PKGVER=$(grep -E '^pkgver=' PKGBUILD | cut -d= -f2)
PKGREL=$(grep -E '^pkgrel=' PKGBUILD | cut -d= -f2)

echo "==> Pushe cuptime ${PKGVER}-${PKGREL} ins AUR..."
git commit -m "Update to ${PKGVER}-${PKGREL}"
git push -u origin master
echo "==> Fertig! AUR wurde aktualisiert."
