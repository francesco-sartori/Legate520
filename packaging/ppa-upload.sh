#!/bin/bash
# packaging/ppa-upload.sh — build signed source packages and upload them to a
# Launchpad PPA, one per Ubuntu release.
#
# Usage: ./packaging/ppa-upload.sh [-n] [-r REV] [-k KEYID] PPA [SERIES...]
#   PPA      e.g. ppa:<launchpad-user>/legate520
#   SERIES   Ubuntu codenames (default: noble resolute stonking)
#   -n       build and sign only, do not upload (dry run)
#   -r REV   PPA revision for this version (default 1); raise it to re-upload
#            the same upstream version with packaging-only changes
#   -k KEYID GPG key to sign with (default: the key matching the Maintainer)
#
# Each upload gets the version <upstream>~<ubuntu-release>.<rev>, e.g.
# 0.2.1~24.04.1 for noble, so a newer Ubuntu release always sorts higher and
# the next upstream version (0.2.2…) replaces all of them.
#
# The source is exported with `git archive HEAD`: only tracked, committed
# files are uploaded (never build/, packaging/out/ or local notes). The tree
# must be clean and the version in debian/changelog must match meson.build.
#
# Requires: devscripts (dpkg-parsechangelog, debsign), dput or dput-ng,
#           distro-info, a GPG key registered on Launchpad.
set -euo pipefail
cd "$(dirname "$0")/.."

DRY=0
REV=1
KEY=""
while getopts "nr:k:" opt; do
    case "$opt" in
        n) DRY=1 ;;
        r) REV="$OPTARG" ;;
        k) KEY="$OPTARG" ;;
        *) sed -n '2,20p' "$0"; exit 2 ;;
    esac
done
shift $((OPTIND - 1))
[ $# -ge 1 ] || { sed -n '2,20p' "$0"; exit 2; }
PPA="$1"; shift
SERIES=("$@")
[ ${#SERIES[@]} -gt 0 ] || SERIES=(noble resolute stonking)

if [ -n "$(git status --porcelain)" ]; then
    echo "error: the working tree has uncommitted changes; commit them first" >&2
    exit 1
fi

PKG="$(dpkg-parsechangelog -S Source)"
VERSION="$(dpkg-parsechangelog -S Version)"
MESON_VERSION="$(sed -n "s/^ *version *: *'\([^']*\)'.*/\1/p" meson.build | head -1)"
if [ "$VERSION" != "$MESON_VERSION" ]; then
    echo "error: debian/changelog has $VERSION but meson.build has $MESON_VERSION" >&2
    exit 1
fi
MAINT="$(dpkg-parsechangelog -S Maintainer)"

OUT="packaging/out/ppa"
rm -rf "$OUT"
mkdir -p "$OUT"

CHANGES=()
for s in "${SERIES[@]}"; do
    REL="$(ubuntu-distro-info --series="$s" -r | cut -d' ' -f1)"
    V="${VERSION}~${REL}.${REV}"
    DIR="$OUT/${PKG}-${V}"
    echo "==> $s ($REL): $PKG $V"
    mkdir -p "$DIR"
    git archive HEAD | tar -x -C "$DIR"

    { printf '%s (%s) %s; urgency=medium\n\n' "$PKG" "$V" "$s"
      printf '  * Build %s for Ubuntu %s (%s).\n\n' "$VERSION" "$REL" "$s"
      printf ' -- %s  %s\n\n' "$MAINT" "$(date -R)"
      cat "$DIR/debian/changelog"; } > "$DIR/debian/changelog.new"
    mv "$DIR/debian/changelog.new" "$DIR/debian/changelog"

    # -S source only, -d skip the local build-dependency check (Launchpad
    # checks them for the target release), -nc no clean (fresh export).
    SIGN=()
    [ -n "$KEY" ] && SIGN=(--sign-key="$KEY")
    (cd "$DIR" && dpkg-buildpackage -S -d -nc "${SIGN[@]}")
    CHANGES+=("$OUT/${PKG}_${V}_source.changes")
done

echo "==> Source packages:"
ls -1 "${CHANGES[@]}"
if [ "$DRY" = 1 ]; then
    echo "==> Dry run: not uploading. To upload: dput $PPA ${CHANGES[*]}"
    exit 0
fi
for c in "${CHANGES[@]}"; do
    dput "$PPA" "$c"
done
echo "==> Uploaded. Launchpad emails you when each build is accepted and built."
