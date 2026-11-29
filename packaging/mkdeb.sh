#!/bin/bash
# packaging/mkdeb.sh [version] — builds packaging/out/legate520_<ver>_amd64.deb
# from debian/, the same packaging the Launchpad PPA uses.
# (Debian package names must be lowercase, hence "legate520".)
#
# Usage: ./packaging/mkdeb.sh [0.2.1]
#   Default version: the top entry of debian/changelog. Another version
#   (e.g. 0.0.0~test) is added as a temporary changelog entry in the copy.
#
# The tree is copied first (tracked and untracked files, minus .gitignore and
# .git/info/exclude), so uncommitted changes are built but build/ and local
# notes are not. The build tree stays at packaging/out/build for test tools.
#
# Requires: debhelper dpkg-dev plus the Build-Depends in debian/control
#           (meson ninja-build g++ pkgconf libgtk-4-dev libadwaita-1-dev
#           libglib2.0-dev gettext libxml2-utils systemd-dev
#           desktop-file-utils appstream).
set -euo pipefail
cd "$(dirname "$0")/.."

PKG="$(dpkg-parsechangelog -S Source)"
CL_VERSION="$(dpkg-parsechangelog -S Version)"
VERSION="${1:-$CL_VERSION}"
OUT="packaging/out"
SRC="$OUT/src/${PKG}-${VERSION}"

echo "==> Version: $VERSION"
rm -rf "$OUT"
mkdir -p "$SRC"

echo "==> Copying the source tree"
git ls-files -z --cached --others --exclude-standard \
    | while IFS= read -r -d '' f; do [ -e "$f" ] && printf '%s\0' "$f"; done \
    | tar --null -T - -c | tar -x -C "$SRC"

if [ "$VERSION" != "$CL_VERSION" ]; then
    echo "==> Temporary changelog entry for $VERSION"
    { printf '%s (%s) UNRELEASED; urgency=medium\n\n' "$PKG" "$VERSION"
      printf '  * Local build.\n\n'
      printf ' -- %s  %s\n\n' "$(dpkg-parsechangelog -S Maintainer)" "$(date -R)"
      cat "$SRC/debian/changelog"; } > "$SRC/debian/changelog.new"
    mv "$SRC/debian/changelog.new" "$SRC/debian/changelog"
fi

echo "==> dpkg-buildpackage (configure, build, tests, package)"
(cd "$SRC" && dpkg-buildpackage -b -us -uc)

mv "$OUT/src/${PKG}_${VERSION}_amd64.deb" "$OUT/"
ln -s "src/${PKG}-${VERSION}/obj-$(dpkg-architecture -qDEB_HOST_GNU_TYPE)" "$OUT/build"
echo "==> OK: $OUT/${PKG}_${VERSION}_amd64.deb"
ls -l "$OUT"/*.deb
